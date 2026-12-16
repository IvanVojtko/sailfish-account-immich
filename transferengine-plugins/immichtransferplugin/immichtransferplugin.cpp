/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Uploads a shared file to Immich and optionally adds it to an album.
 */

#include "immichapi.h"
#include "immichsignin.h"
#include "immichupload.h"

#include <mediaitem.h>
#include <mediatransferinterface.h>
#include <transferplugininterface.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QStandardPaths>
#include <QUrl>
#include <QDebug>

class ImmichUploader : public MediaTransferInterface
{
    Q_OBJECT

public:
    ImmichUploader(QNetworkAccessManager *qnam, QObject *parent)
        : MediaTransferInterface(parent)
        , m_qnam(qnam)
    {
    }

    ~ImmichUploader()
    {
        removeTemporaryFile();
    }

    QString displayName() const override { return QStringLiteral("Immich"); }
    QUrl serviceIcon() const override { return QUrl(QStringLiteral("image://theme/graphic-s-service-immich")); }
    bool cancelEnabled() const override { return true; }
    bool restartEnabled() const override { return true; }

public Q_SLOTS:
    void start() override
    {
        if (!mediaItem()) {
            qWarning() << "Immich share: no media item";
            setStatus(MediaTransferInterface::TransferInterrupted);
            return;
        }
        m_canceled = false;
        m_accountId = mediaItem()->value(MediaItem::AccountId).toInt();

        if (!m_signIn) {
            m_signIn = new Immich::SignIn(this);
            connect(m_signIn, &Immich::SignIn::ready, this,
                    [this](int, const Immich::Auth &auth, const QVariantMap &) {
                if (!m_canceled) {
                    upload(auth);
                }
            });
            connect(m_signIn, &Immich::SignIn::failed, this, [this](int, const QString &error) {
                qWarning() << "Immich share: sign in failed:" << error;
                fail();
            });
        }
        setStatus(MediaTransferInterface::TransferStarted);
        m_signIn->start(m_accountId, Immich::SharingServiceName);
    }

    void cancel() override
    {
        m_canceled = true;
        if (m_upload) {
            m_upload->cancel();
        } else {
            if (m_adder) {
                m_adder->disconnect(this);
                m_adder->deleteLater();
                m_adder = nullptr;
            }
            setStatus(MediaTransferInterface::TransferCanceled);
            removeTemporaryFile();
        }
    }

private:
    QString localFile()
    {
        QString path = mediaItem()->value(MediaItem::Url).toUrl().toLocalFile();
        if (!path.isEmpty()) {
            return path;
        }
        // Content shared as data (no file): write it to a temporary file.
        const QByteArray content = mediaItem()->value(MediaItem::ContentData).toByteArray();
        if (content.isEmpty()) {
            return QString();
        }
        const QString dirPath = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                + QStringLiteral("/system/privileged/Sharing/tmp");
        QDir().mkpath(dirPath);
        // Never trust the name as a path component.
        QString name = QFileInfo(mediaItem()->value(MediaItem::ResourceName).toString()).fileName();
        if (name.isEmpty() || name.startsWith(QLatin1Char('.'))) {
            name = QStringLiteral("immich-share");
        }
        m_tempFile = dirPath + QLatin1Char('/') + name;
        QFile file(m_tempFile);
        if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size()) {
            removeTemporaryFile();
            return QString();
        }
        return m_tempFile;
    }

    void removeTemporaryFile()
    {
        if (!m_tempFile.isEmpty()) {
            QFile::remove(m_tempFile);
            m_tempFile.clear();
        }
    }

    void upload(const Immich::Auth &auth)
    {
        const QString path = localFile();
        if (path.isEmpty()) {
            qWarning() << "Immich share: nothing to upload";
            fail();
            return;
        }
        m_auth = auth;

        const QString deviceId = Immich::accountGlobalValue(m_accountId, Immich::DeviceIdKey).toString();
        m_upload = new Immich::AssetUpload(m_qnam, auth, this);
        connect(m_upload, &Immich::AssetUpload::progress, this, [this](qreal fraction) {
            setProgress(fraction);
        });
        connect(m_upload, &Immich::AssetUpload::finished, this, [this](const QString &assetId, bool) {
            m_upload->deleteLater();
            m_upload = nullptr;
            addToAlbum(assetId);
        });
        connect(m_upload, &Immich::AssetUpload::failed, this, [this](const QString &error, int status) {
            qWarning() << "Immich share: upload failed:" << status << error;
            if (status == 401) {
                m_signIn->setCredentialsNeedUpdate(m_accountId, Immich::SharingServiceName);
            }
            m_upload->deleteLater();
            m_upload = nullptr;
            fail();
        });
        connect(m_upload, &Immich::AssetUpload::canceled, this, [this]() {
            m_upload->deleteLater();
            m_upload = nullptr;
            removeTemporaryFile();
            setStatus(MediaTransferInterface::TransferCanceled);
        });
        m_upload->start(path, deviceId);
    }

    void addToAlbum(const QString &assetId)
    {
        const QString albumName = mediaItem()->value(MediaItem::UserData).toMap()
                .value(QStringLiteral("remoteDirName")).toString().trimmed();
        if (albumName.isEmpty()) {
            succeed();
            return;
        }
        m_adder = new Immich::AlbumAdder(m_qnam, m_auth, this);
        connect(m_adder, &Immich::AlbumAdder::finished, this, [this]() {
            m_adder->deleteLater();
            m_adder = nullptr;
            succeed();
        });
        connect(m_adder, &Immich::AlbumAdder::failed, this, [this](const QString &error, int status) {
            // The file is on the server; only the album step failed.
            qWarning() << "Immich share: adding to album failed:" << status << error;
            m_adder->deleteLater();
            m_adder = nullptr;
            succeed();
        });
        m_adder->start(albumName, QStringList() << assetId);
    }

    void succeed()
    {
        removeTemporaryFile();
        setProgress(1.0);
        setStatus(MediaTransferInterface::TransferFinished);
    }

    void fail()
    {
        removeTemporaryFile();
        setStatus(MediaTransferInterface::TransferInterrupted);
    }

    QNetworkAccessManager *m_qnam;
    Immich::SignIn *m_signIn = nullptr;
    Immich::AssetUpload *m_upload = nullptr;
    Immich::AlbumAdder *m_adder = nullptr;
    Immich::Auth m_auth;
    QString m_tempFile;
    int m_accountId = 0;
    bool m_canceled = false;
};

class Q_DECL_EXPORT ImmichTransferPlugin : public QObject, public TransferPluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "app.immich.sailfish.transfer.plugin")
    Q_INTERFACES(TransferPluginInterface)

public:
    ImmichTransferPlugin()
        : m_qnam(new QNetworkAccessManager(this))
    {
    }

    MediaTransferInterface *transferObject() override
    {
        return new ImmichUploader(m_qnam, this);
    }

    QString pluginId() const override
    {
        return QStringLiteral("Immich");
    }

private:
    QNetworkAccessManager *m_qnam;
};

#include "immichtransferplugin.moc"
