/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "immichsyncer.h"
#include "imagessyncer.h"

#include <SyncPluginLoader.h>

class ImmichImagesClient : public ImmichClientPlugin
{
    Q_OBJECT

public:
    ImmichImagesClient(const QString &pluginName, const Buteo::SyncProfile &profile,
                       Buteo::PluginCbInterface *cbInterface)
        : ImmichClientPlugin(pluginName, profile, cbInterface)
    {
    }

protected:
    ImmichSyncer *createSyncer() override
    {
        return new ImagesSyncer(this);
    }
};

class ImmichImagesClientLoader : public Buteo::SyncPluginLoader
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "app.immich.sailfish.sync.ImmichImagesClientLoader")
    Q_INTERFACES(Buteo::SyncPluginLoader)

public:
    Buteo::ClientPlugin *createClientPlugin(const QString &pluginName,
                                            const Buteo::SyncProfile &profile,
                                            Buteo::PluginCbInterface *cbInterface) override
    {
        return new ImmichImagesClient(pluginName, profile, cbInterface);
    }
};

#include "imagesclient.moc"
