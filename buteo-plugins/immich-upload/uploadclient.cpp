/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "immichsyncer.h"
#include "uploadsyncer.h"

#include <SyncPluginLoader.h>

class ImmichUploadClient : public ImmichClientPlugin
{
    Q_OBJECT

public:
    ImmichUploadClient(const QString &pluginName, const Buteo::SyncProfile &profile,
                       Buteo::PluginCbInterface *cbInterface)
        : ImmichClientPlugin(pluginName, profile, cbInterface)
    {
    }

protected:
    ImmichSyncer *createSyncer() override
    {
        return new UploadSyncer(this);
    }
};

class ImmichUploadClientLoader : public Buteo::SyncPluginLoader
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "app.immich.sailfish.sync.ImmichUploadClientLoader")
    Q_INTERFACES(Buteo::SyncPluginLoader)

public:
    Buteo::ClientPlugin *createClientPlugin(const QString &pluginName,
                                            const Buteo::SyncProfile &profile,
                                            Buteo::PluginCbInterface *cbInterface) override
    {
        return new ImmichUploadClient(pluginName, profile, cbInterface);
    }
};

#include "uploadclient.moc"
