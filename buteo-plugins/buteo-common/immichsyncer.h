/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Base classes shared by the Immich Buteo plugins:
 *   ImmichSyncer      - signs in to the account, then runs beginSync()
 *   ImmichClientPlugin - Buteo::ClientPlugin glue around an ImmichSyncer
 */

#ifndef IMMICH_SYNCER_H
#define IMMICH_SYNCER_H

#include "immichapi.h"

#include <ClientPlugin.h>
#include <SyncCommonDefs.h>
#include <SyncProfile.h>
#include <SyncResults.h>

#include <QLoggingCategory>
#include <QNetworkAccessManager>
#include <QObject>
#include <QVariantMap>

Q_DECLARE_LOGGING_CATEGORY(lcImmich)

namespace Immich { class SignIn; }

class ImmichSyncer : public QObject
{
    Q_OBJECT

public:
    ImmichSyncer(const QString &serviceName, QObject *parent = nullptr);
    ~ImmichSyncer();

    void startSync(int accountId);
    virtual void abortSync();
    virtual void purgeAccount(int accountId) = 0;

    int accountId() const { return m_accountId; }

Q_SIGNALS:
    void syncSucceeded(const QString &message);
    void syncFailed(const QString &message, int minorCode);

protected:
    virtual void beginSync() = 0;
    virtual void cleanUp() {}

    // Helpers for subclasses
    QNetworkReply *get(const QString &path, const QUrlQuery &query = QUrlQuery());
    QNetworkReply *postJson(const QString &path, const QByteArray &json);
    void finishWithReplyError(QNetworkReply *reply, const QByteArray &body, const QString &context);
    void finishWithError(const QString &message, int minorCode = Buteo::SyncResults::INTERNAL_ERROR);
    void finishWithSuccess(const QString &message = QString());

    QString m_serviceName;
    int m_accountId = 0;
    Immich::Auth m_auth;
    QVariantMap m_serviceSettings;
    QNetworkAccessManager m_qnam;
    bool m_aborted = false;
    bool m_finished = false;

private:
    Immich::SignIn *m_signIn = nullptr;
};

class ImmichClientPlugin : public Buteo::ClientPlugin
{
    Q_OBJECT

public:
    ImmichClientPlugin(const QString &pluginName,
                       const Buteo::SyncProfile &profile,
                       Buteo::PluginCbInterface *cbInterface);
    ~ImmichClientPlugin();

    bool init() override;
    bool uninit() override;
    bool startSync() override;
    void abortSync(Sync::SyncStatus status = Sync::SYNC_ABORTED) override;
    Buteo::SyncResults getSyncResults() const override;
    bool cleanUp() override;

public Q_SLOTS:
    void connectivityStateChanged(Sync::ConnectivityType type, bool state) override;

protected:
    virtual ImmichSyncer *createSyncer() = 0;

private:
    void syncFinished(int minorErrorCode, const QString &message);
    void ensureSyncer();

    ImmichSyncer *m_syncer = nullptr;
    Buteo::SyncResults m_results;
    int m_accountId = 0;
    bool m_done = false;
};

#endif // IMMICH_SYNCER_H
