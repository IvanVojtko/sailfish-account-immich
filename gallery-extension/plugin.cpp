/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QtQml>

#include "immichgallerycache.h"
#include "immichmodels.h"
#include "immichtranslator.h"

static QObject *cacheProvider(QQmlEngine *, QJSEngine *)
{
    ImmichGalleryCache *cache = ImmichGalleryCache::instance();
    QQmlEngine::setObjectOwnership(cache, QQmlEngine::CppOwnership);
    return cache;
}

class ImmichGalleryPlugin : public QQmlExtensionPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "Immich.Gallery")

public:
    void initializeEngine(QQmlEngine *engine, const char *uri) override
    {
        Q_UNUSED(uri)
        Immich::AppTranslator::installCatalog(engine, QStringLiteral("gallery-extension-immich"));
    }

    void registerTypes(const char *uri) override
    {
        Q_ASSERT(QLatin1String(uri) == QLatin1String("Immich.Gallery"));
        qmlRegisterSingletonType<ImmichGalleryCache>(uri, 1, 0, "ImmichCache", cacheProvider);
        qmlRegisterType<ImmichAccountModel>(uri, 1, 0, "ImmichAccountModel");
        qmlRegisterType<ImmichAlbumModel>(uri, 1, 0, "ImmichAlbumModel");
        qmlRegisterType<ImmichAssetModel>(uri, 1, 0, "ImmichAssetModel");
        qmlRegisterType<ImmichImageDownloader>(uri, 1, 0, "ImmichImageDownloader");
    }
};

#include "plugin.moc"
