/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include <QQmlExtensionPlugin>
#include <QtQml>

#include "immichlogin.h"
#include "immichuploadfoldermodel.h"
#include "immichtranslator.h"

class ImmichAccountsPlugin : public QQmlExtensionPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "Immich.Accounts")

public:
    void initializeEngine(QQmlEngine *engine, const char *uri) override
    {
        Q_UNUSED(uri)
        Immich::AppTranslator::installCatalog(engine, QStringLiteral("sailfish-account-immich"));
    }

    void registerTypes(const char *uri) override
    {
        Q_ASSERT(QLatin1String(uri) == QLatin1String("Immich.Accounts"));
        qmlRegisterType<ImmichLogin>(uri, 1, 0, "ImmichLogin");
        qmlRegisterType<ImmichUploadFolderModel>(uri, 1, 0, "ImmichUploadFolderModel");
    }
};

#include "plugin.moc"
