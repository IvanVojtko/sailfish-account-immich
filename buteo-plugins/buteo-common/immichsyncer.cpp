/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "immichsyncer.h"
#include "immichsignin.h"

#include <ProfileEngineDefs.h>

#include <QJsonDocument>
#include <QNetworkReply>
#include <QDateTime>

Q_LOGGING_CATEGORY(lcImmich, "buteo.plugin.immich", QtWarningMsg)

// ---------------------------------------------------------------- ImmichSyncer

ImmichSyncer::ImmichSyncer(const QString &serviceName, QObject *parent)
    : QObject(parent)
    , m_serviceName(serviceName)
{
}

ImmichSyncer::~ImmichSyncer()
{
}

void ImmichSyncer::startSync(int accountId)
{
    m_accountId = accountId;
    m_aborted = false;
    m_finished = false;

    if (!m_signIn) {
        m_signIn = new Immich::SignIn(this);
        connect(m_signIn, &Immich::SignIn::ready, this,
                [this](int, const Immich::Auth &auth, const QVariantMap &settings) {
            if (m_aborted || m_finished) {
                return;
            }
            m_auth = auth;
            m_serviceSettings = settings;
            qCDebug(lcImmich) << "Signed in, starting" << m_serviceName << "sync for account" << m_accountId;
            beginSync();
        });
        connect(m_signIn, &Immich::SignIn::failed, this, [this](int, const QString &error) {
            finishWithError(QStringLiteral("Sign in failed: %1").arg(error),
                            Buteo::SyncResults::AUTHENTICATION_FAILURE);
        });
    }
    m_signIn->start(accountId, m_serviceName);
}

void ImmichSyncer::abortSync()
{
    m_aborted = true;
}

QNetworkReply *ImmichSyncer::get(const QString &path, const QUrlQuery &query)
{
    QNetworkReply *reply = m_qnam.get(Immich::createRequest(m_auth, path, query));
    Immich::prepareReply(reply, m_auth.ignoreSslErrors);
    return reply;
}

QNetworkReply *ImmichSyncer::postJson(const QString &path, const QByteArray &json)
{
    QNetworkRequest request = Immich::createRequest(m_auth, path);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/json"));
    QNetworkReply *reply = m_qnam.post(request, json);
    Immich::prepareReply(reply, m_auth.ignoreSslErrors);
    return reply;
}

void ImmichSyncer::finishWithReplyError(QNetworkReply *reply, const QByteArray &body, const QString &context)
{
    const int status = Immich::httpStatus(reply);
    int minorCode = Buteo::SyncResults::CONNECTION_ERROR;
    if (status == 401) {
        // Session revoked or API key deleted: show "sign in again" in Settings.
        if (m_signIn) {
            m_signIn->setCredentialsNeedUpdate(m_accountId, m_serviceName);
        }
        minorCode = Buteo::SyncResults::AUTHENTICATION_FAILURE;
    } else if (status >= 400 && status < 500) {
        minorCode = Buteo::SyncResults::INTERNAL_ERROR;
    }
    if (status >= 500 || QJsonDocument::fromJson(body).isNull()) {
        // Gateway errors come from a proxy, not Immich: say which one.
        qCWarning(lcImmich) << "HTTP" << status << reply->url().path()
                            << "server:" << reply->rawHeader("server")
                            << "body:" << body.left(300);
    }
    finishWithError(QStringLiteral("%1: %2").arg(context, Immich::errorMessage(reply, body)), minorCode);
}

void ImmichSyncer::finishWithError(const QString &message, int minorCode)
{
    if (m_finished) {
        return;
    }
    m_finished = true;
    qCWarning(lcImmich) << m_serviceName << "sync for account" << m_accountId << "failed:" << message;
    cleanUp();
    emit syncFailed(message, minorCode);
}

void ImmichSyncer::finishWithSuccess(const QString &message)
{
    if (m_finished) {
        return;
    }
    m_finished = true;
    qCDebug(lcImmich) << m_serviceName << "sync for account" << m_accountId << "finished:" << message;
    cleanUp();
    emit syncSucceeded(message);
}

// ---------------------------------------------------------------- ImmichClientPlugin

ImmichClientPlugin::ImmichClientPlugin(const QString &pluginName,
                                       const Buteo::SyncProfile &profile,
                                       Buteo::PluginCbInterface *cbInterface)
    : Buteo::ClientPlugin(pluginName, profile, cbInterface)
{
}

ImmichClientPlugin::~ImmichClientPlugin()
{
}

void ImmichClientPlugin::ensureSyncer()
{
    if (m_syncer) {
        return;
    }
    m_syncer = createSyncer();
    connect(m_syncer, &ImmichSyncer::syncSucceeded, this, [this](const QString &message) {
        syncFinished(Buteo::SyncResults::NO_ERROR, message);
    });
    connect(m_syncer, &ImmichSyncer::syncFailed, this, [this](const QString &message, int minorCode) {
        syncFinished(minorCode, message);
    });
}

bool ImmichClientPlugin::init()
{
    m_accountId = iProfile.key(Buteo::KEY_ACCOUNT_ID).toInt();
    if (m_accountId == 0) {
        qCCritical(lcImmich) << getProfileName() << "does not specify" << Buteo::KEY_ACCOUNT_ID;
        return false;
    }
    ensureSyncer();
    return true;
}

bool ImmichClientPlugin::uninit()
{
    delete m_syncer;
    m_syncer = nullptr;
    return true;
}

bool ImmichClientPlugin::startSync()
{
    if (m_accountId == 0 || !m_syncer) {
        return false;
    }
    m_done = false;
    m_syncer->startSync(m_accountId);
    return true;
}

void ImmichClientPlugin::abortSync(Sync::SyncStatus)
{
    if (m_syncer) {
        m_syncer->abortSync();
    }
    syncFinished(Buteo::SyncResults::ABORTED, QStringLiteral("Sync aborted"));
}

void ImmichClientPlugin::connectivityStateChanged(Sync::ConnectivityType type, bool state)
{
    if (type == Sync::CONNECTIVITY_INTERNET && !state && m_syncer && !m_done) {
        qCDebug(lcImmich) << "Lost connectivity, aborting" << getProfileName();
        m_syncer->abortSync();
        syncFinished(Buteo::SyncResults::CONNECTION_ERROR, QStringLiteral("Connection lost"));
    }
}

void ImmichClientPlugin::syncFinished(int minorErrorCode, const QString &message)
{
    if (m_done) {
        return;
    }
    m_done = true;
    if (minorErrorCode == Buteo::SyncResults::NO_ERROR) {
        m_results = Buteo::SyncResults(QDateTime::currentDateTimeUtc(),
                                       Buteo::SyncResults::SYNC_RESULT_SUCCESS,
                                       Buteo::SyncResults::NO_ERROR);
        emit success(getProfileName(), message);
    } else {
        m_results = Buteo::SyncResults(iProfile.lastSuccessfulSyncTime(),
                                       Buteo::SyncResults::SYNC_RESULT_FAILED,
                                       Buteo::SyncResults::MinorCode(minorErrorCode));
        emit error(getProfileName(), message, Buteo::SyncResults::MinorCode(minorErrorCode));
    }
}

Buteo::SyncResults ImmichClientPlugin::getSyncResults() const
{
    return m_results;
}

bool ImmichClientPlugin::cleanUp()
{
    // Called after the account has been deleted.
    m_accountId = iProfile.key(Buteo::KEY_ACCOUNT_ID).toInt();
    if (m_accountId == 0) {
        return false;
    }
    ensureSyncer();
    m_syncer->purgeAccount(m_accountId);
    delete m_syncer;
    m_syncer = nullptr;
    return true;
}
