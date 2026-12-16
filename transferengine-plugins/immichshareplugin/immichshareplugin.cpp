/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Lists the Immich accounts in the Share menu.
 */

#include "immichapi.h"

#include <sharingmethodinfo.h>
#include <sharingplugininfo.h>
#include <sharingplugininterface.h>

#include <Accounts/Account>
#include <Accounts/Manager>
#include <Accounts/Provider>
#include <Accounts/Service>

#include <QObject>
#include <QTimer>

class ImmichPluginInfo : public SharingPluginInfo
{
    Q_OBJECT

public:
    QList<SharingMethodInfo> info() const override
    {
        return m_info;
    }

    void query() override
    {
        m_info.clear();
        Accounts::Manager manager;
        const Accounts::Service sharingService = manager.service(Immich::SharingServiceName);
        if (sharingService.isValid()) {
            for (Accounts::AccountId id : manager.accountList()) {
                Accounts::Account *account = manager.account(id);
                if (!account || account->providerName() != Immich::ProviderName) {
                    continue;
                }
                account->selectService(Accounts::Service());
                if (!account->isEnabled()
                        || account->value(QStringLiteral("CredentialsNeedUpdate")).toBool()) {
                    continue;
                }
                account->selectService(sharingService);
                const bool enabled = account->isEnabled()
                        && !account->value(QStringLiteral("CredentialsNeedUpdate")).toBool();
                account->selectService(Accounts::Service());
                if (!enabled) {
                    continue;
                }

                SharingMethodInfo info;
                info.setDisplayName(manager.provider(account->providerName()).displayName());
                info.setSubtitle(account->displayName());
                info.setAccountId(id);
                info.setMethodId(QStringLiteral("Immich"));
                info.setMethodIcon(QStringLiteral("image://theme/graphic-m-service-immich"));
                info.setShareUIPath(QStringLiteral("/usr/share/nemo-transferengine/plugins/sharing/ImmichShareFile.qml"));
                info.setCapabilities(QStringList() << QStringLiteral("image/*") << QStringLiteral("video/*"));
                info.setSupportsMultipleFiles(false);
                m_info.append(info);
            }
        }
        // Emit asynchronously, callers connect after query().
        QTimer::singleShot(0, this, &SharingPluginInfo::infoReady);
    }

private:
    QList<SharingMethodInfo> m_info;
};

class Q_DECL_EXPORT ImmichSharePlugin : public QObject, public SharingPluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "app.immich.sailfish.share.plugin")
    Q_INTERFACES(SharingPluginInterface)

public:
    SharingPluginInfo *infoObject() override
    {
        return new ImmichPluginInfo;
    }

    QString pluginId() const override
    {
        return QStringLiteral("Immich");
    }
};

#include "immichshareplugin.moc"
