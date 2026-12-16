/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "immichgallerycache.h"
#include "immichsignin.h"

#include <QDateTime>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkReply>
#include <QUrlQuery>
#include <QDebug>

namespace {

const int MaxParallelDownloads = 4;
const int MaxPendingRequests = 300;
const qint64 SignInRetryMs = 60 * 1000;
// Buteo::Sync::SyncStatus values that end a sync.
const int SyncError = 3;
const int SyncDone = 4;

QString sizeName(int size)
{
    return size == ImmichGalleryCache::Preview ? QStringLiteral("preview") : QStringLiteral("thumbnail");
}

}

QString ImmichGalleryCache::Request::key() const
{
    return QStringLiteral("%1/%2/%3").arg(accountId).arg(size).arg(assetId);
}

ImmichGalleryCache *ImmichGalleryCache::instance()
{
    static ImmichGalleryCache *cache = new ImmichGalleryCache;
    return cache;
}

ImmichGalleryCache::ImmichGalleryCache(QObject *parent)
    : QObject(parent)
    , m_signIn(new Immich::SignIn(this))
{
    m_changeTimer.setSingleShot(true);
    m_changeTimer.setInterval(500);
    connect(&m_changeTimer, &QTimer::timeout, this, &ImmichGalleryCache::dataChanged);

    QDBusConnection::sessionBus().connect(QString(), Immich::ChangeSignalPath, Immich::ChangeSignalInterface,
                                          Immich::ChangeSignalName, this, SLOT(onDatabaseChanged()));
    // Gallery is sandboxed and only receives broadcasts from msyncd, so the
    // signal above may never arrive: also reload when an images sync ends.
    QDBusConnection::sessionBus().connect(QStringLiteral("com.meego.msyncd"), QStringLiteral("/synchronizer"),
                                          QStringLiteral("com.meego.msyncd"), QStringLiteral("syncStatus"),
                                          this, SLOT(onSyncStatus(QString,int,QString,int)));

    connect(m_signIn, &Immich::SignIn::ready, this,
            [this](int accountId, const Immich::Auth &auth, const QVariantMap &) {
        m_signingIn.remove(accountId);
        m_signInFailed.remove(accountId);
        m_auth.insert(accountId, auth);
        emit credentialsChanged(accountId);
        processQueue();
    });
    connect(m_signIn, &Immich::SignIn::failed, this, [this](int accountId, const QString &error) {
        qWarning() << "Immich gallery: cannot get credentials for account" << accountId << error;
        m_signingIn.remove(accountId);
        m_signInFailed.insert(accountId, QDateTime::currentMSecsSinceEpoch());
        // Deferred: this may be emitted from within processQueue().
        QTimer::singleShot(0, this, [this, accountId]() { failAccountRequests(accountId); });
    });
}

ImmichGalleryCache::~ImmichGalleryCache()
{
}

Immich::Database *ImmichGalleryCache::database()
{
    if (!m_db) {
        m_db.reset(new Immich::Database);
        QString error;
        if (!m_db->open(true, &error)) {
            qWarning() << "Immich gallery: cannot open database:" << error;
        }
    }
    return m_db.data();
}

void ImmichGalleryCache::onDatabaseChanged()
{
    m_changeTimer.start();
}

void ImmichGalleryCache::onSyncStatus(const QString &profileId, int status, const QString &, int)
{
    if ((status == SyncDone || status == SyncError) && profileId.startsWith(QLatin1String("immich.Images"))) {
        m_changeTimer.start();
    }
}

QString ImmichGalleryCache::cachedImagePath(int accountId, const QString &assetId, int size) const
{
    if (accountId <= 0 || assetId.isEmpty()) {
        return QString();
    }
    const QString path = Immich::Database::imageCacheDirectory(accountId)
            + QLatin1Char('/') + sizeName(size) + QLatin1Char('/') + assetId;
    return QFile::exists(path) ? path : QString();
}

void ImmichGalleryCache::requestImage(int accountId, const QString &assetId, int size)
{
    if (accountId <= 0 || assetId.isEmpty()) {
        return;
    }
    const Request request { accountId, assetId, size };
    const QString key = request.key();
    if (m_inFlight.contains(key)) {
        return;
    }
    for (int i = 0; i < m_pending.size(); ++i) {
        if (m_pending.at(i).key() == key) {
            m_pending.move(i, m_pending.size() - 1);   // bump priority
            processQueue();
            return;
        }
    }
    m_pending.append(request);
    while (m_pending.size() > MaxPendingRequests) {
        // Oldest requests are for items scrolled out of view long ago.
        const Request dropped = m_pending.takeFirst();
        emit imageFailed(dropped.accountId, dropped.assetId, dropped.size);
    }
    processQueue();
}

void ImmichGalleryCache::cancelImage(int accountId, const QString &assetId, int size)
{
    const QString key = Request { accountId, assetId, size }.key();
    for (int i = 0; i < m_pending.size(); ++i) {
        if (m_pending.at(i).key() == key) {
            m_pending.removeAt(i);
            return;
        }
    }
}

void ImmichGalleryCache::ensureSignedIn(int accountId)
{
    if (m_auth.contains(accountId) || m_signingIn.contains(accountId)) {
        return;
    }
    m_signingIn.insert(accountId);
    // Started asynchronously so that a synchronous failure cannot modify
    // m_pending while processQueue() iterates it.
    QTimer::singleShot(0, this, [this, accountId]() {
        m_signIn->start(accountId, Immich::ImagesServiceName);
    });
}

void ImmichGalleryCache::failAccountRequests(int accountId)
{
    for (int i = m_pending.size() - 1; i >= 0; --i) {
        if (m_pending.at(i).accountId == accountId) {
            const Request request = m_pending.takeAt(i);
            emit imageFailed(request.accountId, request.assetId, request.size);
        }
    }
}

void ImmichGalleryCache::processQueue()
{
    for (int i = m_pending.size() - 1; i >= 0 && m_inFlight.size() < MaxParallelDownloads; --i) {
        const Request request = m_pending.at(i);
        if (!m_auth.contains(request.accountId)) {
            const qint64 failedAt = m_signInFailed.value(request.accountId, -1);
            if (failedAt >= 0 && QDateTime::currentMSecsSinceEpoch() - failedAt > SignInRetryMs) {
                m_signInFailed.remove(request.accountId);   // try again
            }
            if (m_signInFailed.contains(request.accountId)) {
                m_pending.removeAt(i);
                emit imageFailed(request.accountId, request.assetId, request.size);
            } else {
                ensureSignedIn(request.accountId);
            }
            continue;
        }
        m_pending.removeAt(i);
        startDownload(request);
    }
}

void ImmichGalleryCache::startDownload(const Request &request)
{
    const Immich::Auth auth = m_auth.value(request.accountId);
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("size"), sizeName(request.size));
    QNetworkRequest networkRequest = Immich::createRequest(
                auth, QStringLiteral("/assets/%1/thumbnail").arg(request.assetId), query);
    networkRequest.setRawHeader("Accept", "image/*");

    QNetworkReply *reply = m_qnam.get(networkRequest);
    Immich::prepareReply(reply, auth.ignoreSslErrors);
    m_inFlight.insert(request.key());
    connect(reply, &QNetworkReply::finished, this, [this, request, reply]() {
        finishRequest(request, reply);
    });
}

void ImmichGalleryCache::finishRequest(const Request &request, QNetworkReply *reply)
{
    reply->deleteLater();
    m_inFlight.remove(request.key());

    const QByteArray data = reply->readAll();
    const int status = Immich::httpStatus(reply);
    if (reply->error() != QNetworkReply::NoError || data.isEmpty()) {
        qWarning() << "Immich gallery: download failed for" << request.assetId << status << reply->errorString();
        if (status == 401) {
            // Token revoked: drop it so the next request signs in again, and
            // flag the account so Settings asks the user to sign in.
            m_auth.remove(request.accountId);
            m_signIn->setCredentialsNeedUpdate(request.accountId, Immich::ImagesServiceName);
        }
        emit imageFailed(request.accountId, request.assetId, request.size);
        processQueue();
        return;
    }

    const QString dirPath = Immich::Database::imageCacheDirectory(request.accountId)
            + QLatin1Char('/') + sizeName(request.size);
    QDir().mkpath(dirPath);
    const QString path = dirPath + QLatin1Char('/') + request.assetId;
    const QString tempPath = path + QStringLiteral(".part");
    QFile file(tempPath);
    bool ok = file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
    file.close();
    if (ok) {
        QFile::remove(path);
        ok = QFile::rename(tempPath, path);
    }
    if (!ok) {
        QFile::remove(tempPath);
        qWarning() << "Immich gallery: cannot write" << path;
        emit imageFailed(request.accountId, request.assetId, request.size);
    } else {
        emit imageReady(request.accountId, request.assetId, request.size, path);
    }
    processQueue();
}

QString ImmichGalleryCache::videoUrl(int accountId, const QString &assetId)
{
    if (!m_auth.contains(accountId)) {
        ensureSignedIn(accountId);
        return QString();
    }
    const Immich::Auth auth = m_auth.value(accountId);
    QUrl url = Immich::apiEndpoint(auth.apiUrl, QStringLiteral("/assets/%1/video/playback").arg(assetId));
    const QString name = auth.type == Immich::ApiKey ? QStringLiteral("apiKey") : QStringLiteral("sessionKey");
    // Percent-encode everything ('+' would otherwise be read as a space).
    url.setQuery(name + QLatin1Char('=') + QString::fromLatin1(QUrl::toPercentEncoding(auth.secret)));
    return url.toString(QUrl::FullyEncoded);
}

void ImmichGalleryCache::triggerSync(int accountId)
{
    // Buteo names per-account profiles "<template>-<accountId>".
    QDBusMessage message = QDBusMessage::createMethodCall(QStringLiteral("com.meego.msyncd"),
                                                          QStringLiteral("/synchronizer"),
                                                          QStringLiteral("com.meego.msyncd"),
                                                          QStringLiteral("startSync"));
    message.setArguments(QVariantList() << QStringLiteral("immich.Images-%1").arg(accountId));
    QDBusConnection::sessionBus().asyncCall(message);
}
