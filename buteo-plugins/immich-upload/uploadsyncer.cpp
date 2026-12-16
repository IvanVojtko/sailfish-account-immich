/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "uploadsyncer.h"
#include "immichdatabase.h"
#include "immichfolders.h"
#include "immichsignin.h"
#include "immichupload.h"

#include <algorithm>

#include <QAtomicInt>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSqlError>
#include <QSet>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QTimer>

namespace {

const int BulkCheckBatchSize = 50;
// Files modified more recently than this may still be written by the camera.
const qint64 SettleTimeMs = 30 * 1000;

QAtomicInt stateConnectionCounter;

// Gateway hiccups and dropped connections (e.g. a proxy reusing a connection
// the server has just closed) are retried a few times before the sync gives
// up until its next scheduled run.
const int RetryDelaysMs[] = { 5000, 15000, 30000 };
const int MaxRetries = sizeof(RetryDelaysMs) / sizeof(RetryDelaysMs[0]);

bool isTransientStatus(int status)
{
    return status == 0         // no HTTP response: connection reset, timeout...
            || status == 408 || status == 429
            || status == 502 || status == 503 || status == 504;
}

}

// ---------------------------------------------------------------- UploadState

UploadState::UploadState()
    : m_connectionName(QStringLiteral("immich-upload-state-%1").arg(stateConnectionCounter.fetchAndAddOrdered(1)))
{
}

UploadState::~UploadState()
{
    close();
}

QString UploadState::path(int accountId)
{
    return Immich::Database::dataDirectory() + QStringLiteral("/immich-upload-%1.db").arg(accountId);
}

bool UploadState::open(int accountId, QString *error)
{
    close();
    QDir().mkpath(Immich::Database::dataDirectory());
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    m_db.setDatabaseName(path(accountId));
    if (!m_db.open()) {
        *error = m_db.lastError().text();
        close();
        return false;
    }
    QSqlQuery query(m_db);
    const QStringList statements = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS uploads ("
                       " path TEXT PRIMARY KEY, size INTEGER, mtime INTEGER, checksum TEXT,"
                       " asset_id TEXT, status TEXT, updated_at INTEGER)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT)")
    };
    for (const QString &statement : statements) {
        if (!query.exec(statement)) {
            *error = query.lastError().text();
            close();
            return false;
        }
    }
    return true;
}

void UploadState::close()
{
    if (m_db.isValid()) {
        m_db.close();
        m_db = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

QHash<QString, UploadState::Entry> UploadState::entries()
{
    QHash<QString, Entry> result;
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    if (query.exec(QStringLiteral("SELECT path, size, mtime, status FROM uploads"))) {
        while (query.next()) {
            Entry entry;
            entry.size = query.value(1).toLongLong();
            entry.mtime = query.value(2).toLongLong();
            entry.status = query.value(3).toString();
            result.insert(query.value(0).toString(), entry);
        }
    }
    return result;
}

bool UploadState::record(const QString &path, qint64 size, qint64 mtime, const QString &checksum,
                         const QString &assetId, const QString &status)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO uploads (path, size, mtime, checksum, asset_id, status, updated_at)"
                                 " VALUES (?, ?, ?, ?, ?, ?, ?)"));
    query.addBindValue(path);
    query.addBindValue(size);
    query.addBindValue(mtime);
    query.addBindValue(checksum);
    query.addBindValue(assetId);
    query.addBindValue(status);
    query.addBindValue(QDateTime::currentMSecsSinceEpoch());
    if (!query.exec()) {
        qCWarning(lcImmich) << "Failed to record upload state:" << query.lastError().text();
        return false;
    }
    return true;
}

qint64 UploadState::cutoff()
{
    QSqlQuery query(m_db);
    if (query.exec(QStringLiteral("SELECT value FROM meta WHERE key = 'cutoff'")) && query.next()) {
        return query.value(0).toLongLong();
    }
    return -1;
}

bool UploadState::setCutoff(qint64 msecs)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO meta (key, value) VALUES ('cutoff', ?)"));
    query.addBindValue(QString::number(msecs));
    return query.exec();
}

// ---------------------------------------------------------------- UploadSyncer

UploadSyncer::UploadSyncer(QObject *parent)
    : ImmichSyncer(QStringLiteral("immich-upload"), parent)
{
}

UploadSyncer::~UploadSyncer()
{
    cleanUp();
}

void UploadSyncer::cleanUp()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply.clear();
    }
    if (m_upload) {
        m_upload->disconnect(this);
        m_upload->deleteLater();
        m_upload = nullptr;
    }
    m_candidates.clear();
    m_toUpload.clear();
    m_state.close();
}

void UploadSyncer::abortSync()
{
    ImmichSyncer::abortSync();
    finishWithError(QStringLiteral("Aborted"), Buteo::SyncResults::ABORTED);
}

void UploadSyncer::purgeAccount(int accountId)
{
    m_state.close();
    QFile::remove(UploadState::path(accountId));
}

bool UploadSyncer::onAllowedNetwork() const
{
    if (!Immich::settingBool(m_serviceSettings, QStringLiteral("upload_wifi_only"), true)) {
        return true;
    }

    // Ask ConnMan for the service carrying the default route: services are
    // ordered, so the first "ready"/"online" one is in use.
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("net.connman"), QStringLiteral("/"),
                                                       QStringLiteral("net.connman.Manager"),
                                                       QStringLiteral("GetServices"));
    const QDBusMessage reply = QDBusConnection::systemBus().call(call, QDBus::Block, 5000);
    if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty()) {
        qCWarning(lcImmich) << "Cannot query ConnMan services:" << reply.errorMessage();
        return false;
    }

    const QDBusArgument arg = reply.arguments().first().value<QDBusArgument>();
    arg.beginArray();
    while (!arg.atEnd()) {
        QDBusObjectPath path;
        QVariantMap properties;
        arg.beginStructure();
        arg >> path >> properties;
        arg.endStructure();
        const QString state = properties.value(QStringLiteral("State")).toString();
        if (state == QLatin1String("online") || state == QLatin1String("ready")) {
            const QString type = properties.value(QStringLiteral("Type")).toString();
            if (type == QLatin1String("vpn")) {
                continue;   // look at the connection the VPN runs over
            }
            qCDebug(lcImmich) << "Default connection type:" << type;
            return type == QLatin1String("wifi") || type == QLatin1String("ethernet");
        }
    }
    arg.endArray();
    return false;
}

bool UploadSyncer::retryLater(const QString &what, int status, const QByteArray &body,
                              const std::function<void()> &retry)
{
    if (!isTransientStatus(status) || m_retries >= MaxRetries) {
        return false;
    }
    const int delay = RetryDelaysMs[m_retries++];
    qCWarning(lcImmich) << what << "failed with HTTP" << status << body.left(200)
                        << "- retry" << m_retries << "of" << MaxRetries << "in" << delay / 1000 << "s";
    QTimer::singleShot(delay, this, [this, retry]() {
        if (!m_aborted && !m_finished) {
            retry();
        }
    });
    return true;
}

void UploadSyncer::beginSync()
{
    m_retries = 0;
    m_uploaded = 0;
    m_duplicates = 0;
    m_failed = 0;

    if (!onAllowedNetwork()) {
        finishWithSuccess(QStringLiteral("Waiting for Wi-Fi"));
        return;
    }

    QString error;
    if (!m_state.open(m_accountId, &error)) {
        finishWithError(QStringLiteral("Cannot open upload state: %1").arg(error),
                        Buteo::SyncResults::DATABASE_FAILURE);
        return;
    }

    m_deviceId = Immich::accountGlobalValue(m_accountId, Immich::DeviceIdKey).toString();
    if (m_deviceId.isEmpty()) {
        m_deviceId = QStringLiteral("sailfishos-%1").arg(m_accountId);
    }
    m_includeVideos = Immich::settingBool(m_serviceSettings, QStringLiteral("upload_videos"), true);

    collectCandidates();
    qCDebug(lcImmich) << m_candidates.size() << "files to check for account" << m_accountId;
    checkNextBatch();
}

void UploadSyncer::collectCandidates()
{
    m_candidates.clear();
    m_toUpload.clear();

    const bool uploadExisting = Immich::settingBool(m_serviceSettings, QStringLiteral("upload_existing"), false);
    qint64 cutoff = -1;
    if (!uploadExisting) {
        cutoff = m_state.cutoff();
        if (cutoff < 0) {
            // First run: only files created from now on are uploaded.
            cutoff = QDateTime::currentMSecsSinceEpoch();
            m_state.setCutoff(cutoff);
        }
    }

    const QHash<QString, UploadState::Entry> known = m_state.entries();
    const qint64 settled = QDateTime::currentMSecsSinceEpoch() - SettleTimeMs;

    // Selected folders only, without their subfolders; excluded locations
    // (hidden folders, private app data such as the Nextcloud gallery cache,
    // Android app data) are skipped even if selected.
    QSet<QString> scannedFolders;
    for (const QString &selected : Immich::uploadFolders(m_serviceSettings)) {
        const QString folder = Immich::canonicalFolder(selected);
        if (folder.isEmpty() || scannedFolders.contains(folder)) {
            continue;
        }
        scannedFolders.insert(folder);
        if (Immich::isExcludedFolder(folder)) {
            qCWarning(lcImmich) << "Not uploading from excluded folder" << folder;
            continue;
        }
        for (const QString &filePath : Immich::mediaFilesInFolder(folder, m_includeVideos)) {
            const QFileInfo info(filePath);
            const qint64 mtime = info.lastModified().toMSecsSinceEpoch();
            if (mtime > settled || (cutoff >= 0 && mtime < cutoff)) {
                continue;
            }
            const auto entry = known.constFind(filePath);
            if (entry != known.constEnd() && entry->size == info.size() && entry->mtime == mtime) {
                continue;   // uploaded, duplicate or permanently rejected
            }
            Candidate candidate;
            candidate.path = filePath;
            candidate.size = info.size();
            candidate.mtime = mtime;
            m_candidates.append(candidate);
        }
    }

    std::sort(m_candidates.begin(), m_candidates.end(), [](const Candidate &a, const Candidate &b) {
        return a.mtime < b.mtime;
    });
}

void UploadSyncer::checkNextBatch()
{
    if (m_aborted || m_finished) {
        return;
    }
    if (!m_toUpload.isEmpty()) {
        uploadNext();
        return;
    }
    if (m_candidates.isEmpty()) {
        const QString message = QStringLiteral("%1 uploaded, %2 already on server, %3 failed")
                .arg(m_uploaded).arg(m_duplicates).arg(m_failed);
        if (m_failed > 0 && m_uploaded == 0 && m_duplicates == 0) {
            finishWithError(message, Buteo::SyncResults::ITEM_FAILURES);
        } else {
            finishWithSuccess(message);
        }
        return;
    }

    QList<Candidate> batch;
    while (!m_candidates.isEmpty() && batch.size() < BulkCheckBatchSize) {
        Candidate candidate = m_candidates.takeFirst();
        candidate.checksum = Immich::fileChecksum(candidate.path);
        if (candidate.checksum.isEmpty()) {
            qCWarning(lcImmich) << "Cannot read" << candidate.path;
            continue;
        }
        batch.append(candidate);
    }
    if (batch.isEmpty()) {
        checkNextBatch();
        return;
    }
    sendBulkCheck(batch);
}

void UploadSyncer::sendBulkCheck(const QList<Candidate> &batch)
{
    // Results refer to assets by their index in the batch.
    QJsonArray assets;
    for (int i = 0; i < batch.size(); ++i) {
        QJsonObject asset;
        asset.insert(QStringLiteral("id"), QString::number(i));
        asset.insert(QStringLiteral("checksum"), batch.at(i).checksum);
        assets.append(asset);
    }
    QJsonObject body;
    body.insert(QStringLiteral("assets"), assets);
    QNetworkReply *reply = postJson(QStringLiteral("/assets/bulk-upload-check"),
                                    QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_reply = reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply, batch]() {
        reply->deleteLater();
        m_reply.clear();
        handleBulkCheck(reply, batch);
    });
}

void UploadSyncer::handleBulkCheck(QNetworkReply *reply, const QList<Candidate> &batch)
{
    const QByteArray body = reply->readAll();
    if (m_aborted || m_finished) {
        return;
    }
    if (reply->error() != QNetworkReply::NoError) {
        if (retryLater(QStringLiteral("Duplicate check"), Immich::httpStatus(reply), body,
                       [this, batch]() { sendBulkCheck(batch); })) {
            return;
        }
        finishWithReplyError(reply, body, QStringLiteral("Duplicate check failed"));
        return;
    }
    m_retries = 0;

    QHash<int, QJsonObject> results;
    const QJsonArray array = QJsonDocument::fromJson(body).object().value(QStringLiteral("results")).toArray();
    for (const QJsonValue &value : array) {
        const QJsonObject result = value.toObject();
        results.insert(result.value(QStringLiteral("id")).toString().toInt(), result);
    }

    for (int i = 0; i < batch.size(); ++i) {
        const Candidate &candidate = batch.at(i);
        const QJsonObject result = results.value(i);
        const QString action = result.value(QStringLiteral("action")).toString();
        if (action == QLatin1String("reject")) {
            const QString reason = result.value(QStringLiteral("reason")).toString();
            const QString assetId = result.value(QStringLiteral("assetId")).toString();
            if (reason == QLatin1String("duplicate")) {
                ++m_duplicates;
                m_state.record(candidate.path, candidate.size, candidate.mtime, candidate.checksum,
                               assetId, QStringLiteral("duplicate"));
            } else {
                ++m_failed;
                qCWarning(lcImmich) << "Server rejected" << candidate.path << reason;
                m_state.record(candidate.path, candidate.size, candidate.mtime, candidate.checksum,
                               QString(), QStringLiteral("rejected"));
            }
        } else {
            m_toUpload.append(candidate);
        }
    }
    checkNextBatch();
}

void UploadSyncer::uploadNext()
{
    if (m_aborted || m_finished) {
        return;
    }
    if (m_toUpload.isEmpty()) {
        checkNextBatch();
        return;
    }

    // The network may have changed since the sync started.
    if (!onAllowedNetwork()) {
        finishWithSuccess(QStringLiteral("%1 uploaded, stopped: waiting for Wi-Fi").arg(m_uploaded));
        return;
    }

    const Candidate candidate = m_toUpload.takeFirst();
    if (m_upload) {
        m_upload->deleteLater();
    }
    m_upload = new Immich::AssetUpload(&m_qnam, m_auth, this);
    connect(m_upload, &Immich::AssetUpload::finished, this,
            [this, candidate](const QString &assetId, bool duplicate) {
        m_retries = 0;
        if (duplicate) {
            ++m_duplicates;
        } else {
            ++m_uploaded;
        }
        m_state.record(candidate.path, candidate.size, candidate.mtime, candidate.checksum,
                       assetId, duplicate ? QStringLiteral("duplicate") : QStringLiteral("uploaded"));
        uploadNext();
    });
    connect(m_upload, &Immich::AssetUpload::failed, this,
            [this, candidate](const QString &error, int status, bool immichError) {
        if (status == Immich::AssetUpload::LocalFileError) {
            // Deleted or unreadable meanwhile: skip it, the next scan decides.
            ++m_failed;
            qCWarning(lcImmich) << error;
            uploadNext();
            return;
        }
        if (retryLater(QStringLiteral("Uploading %1").arg(candidate.path), status, error.toUtf8(),
                       [this, candidate]() {
                           m_toUpload.prepend(candidate);
                           uploadNext();
                       })) {
            return;
        }
        // Only a validation error from Immich itself (JSON body) means this
        // file will never be accepted; everything else (proxy limits, rate
        // limiting, gateway pages, network...) is retried on the next sync.
        const bool permanent = immichError && (status == 400 || status == 415 || status == 422);
        if (!permanent) {
            if (status == 401) {
                Immich::SignIn signIn;
                signIn.setCredentialsNeedUpdate(m_accountId, m_serviceName);
            }
            finishWithError(QStringLiteral("Uploading %1 failed: %2 %3").arg(candidate.path).arg(status).arg(error),
                            status == 401 ? Buteo::SyncResults::AUTHENTICATION_FAILURE
                                          : Buteo::SyncResults::CONNECTION_ERROR);
            return;
        }
        ++m_failed;
        qCWarning(lcImmich) << "Upload of" << candidate.path << "rejected:" << status << error;
        m_state.record(candidate.path, candidate.size, candidate.mtime, candidate.checksum,
                       QString(), QStringLiteral("rejected"));
        uploadNext();
    });
    qCDebug(lcImmich) << "Uploading" << candidate.path;
    m_upload->start(candidate.path, m_deviceId, candidate.checksum);
}
