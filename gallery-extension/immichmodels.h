/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef IMMICH_MODELS_H
#define IMMICH_MODELS_H

#include "immichdatabase.h"

#include <QAbstractListModel>
#include <QQmlParserStatus>
#include <QUrl>
#include <QVector>

namespace Accounts { class Manager; }

// Immich accounts with the "immich-images" service enabled.
class ImmichAccountModel : public QAbstractListModel, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int totalCount READ totalCount NOTIFY totalCountChanged)
    Q_PROPERTY(int firstAccountId READ firstAccountId NOTIFY countChanged)

public:
    enum Roles { AccountIdRole = Qt::UserRole + 1, DisplayNameRole, CountRole };

    explicit ImmichAccountModel(QObject *parent = nullptr);
    ~ImmichAccountModel();

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void classBegin() override {}
    void componentComplete() override;

    int totalCount() const { return m_totalCount; }
    int firstAccountId() const;
    Q_INVOKABLE QVariantMap at(int row) const;

public Q_SLOTS:
    void reload();

Q_SIGNALS:
    void countChanged();
    void totalCountChanged();

private:
    struct Row { int accountId; QString displayName; int count; };
    QVector<Row> m_rows;
    int m_totalCount = 0;
    Accounts::Manager *m_manager = nullptr;
};

// Albums of one account. Row 0 is the whole library ("All photos").
class ImmichAlbumModel : public QAbstractListModel, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(int accountId READ accountId WRITE setAccountId NOTIFY accountIdChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        AccountIdRole = Qt::UserRole + 1,
        AlbumIdRole,
        NameRole,
        CountRole,
        ThumbnailAssetIdRole,
        IsLibraryRole,
        SharedRole
    };

    explicit ImmichAlbumModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void classBegin() override {}
    void componentComplete() override;

    int accountId() const { return m_accountId; }
    void setAccountId(int accountId);
    Q_INVOKABLE QVariantMap at(int row) const;

public Q_SLOTS:
    void reload();

Q_SIGNALS:
    void accountIdChanged();
    void countChanged();

private:
    int m_accountId = 0;
    bool m_complete = false;
    QVector<Immich::AlbumInfo> m_rows;
};

// Assets of the library or an album, newest first.
class ImmichAssetModel : public QAbstractListModel, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(int accountId READ accountId WRITE setAccountId NOTIFY accountIdChanged)
    Q_PROPERTY(QString albumId READ albumId WRITE setAlbumId NOTIFY albumIdChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        AccountIdRole = Qt::UserRole + 1,
        AssetIdRole,
        IsImageRole,
        MimeTypeRole,
        CreatedRole,
        DurationRole,
        RatioRole
    };

    explicit ImmichAssetModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    void classBegin() override {}
    void componentComplete() override;

    int accountId() const { return m_accountId; }
    void setAccountId(int accountId);
    QString albumId() const { return m_albumId; }
    void setAlbumId(const QString &albumId);
    Q_INVOKABLE QVariantMap get(int row) const;

public Q_SLOTS:
    void reload();

Q_SIGNALS:
    void accountIdChanged();
    void albumIdChanged();
    void countChanged();

private:
    int m_accountId = 0;
    QString m_albumId;
    bool m_complete = false;
    QVector<Immich::AssetInfo> m_rows;
};

// Gives QML a local file for a thumbnail or preview, downloading it if needed.
class ImmichImageDownloader : public QObject, public QQmlParserStatus
{
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    Q_PROPERTY(int accountId READ accountId WRITE setAccountId NOTIFY accountIdChanged)
    Q_PROPERTY(QString assetId READ assetId WRITE setAssetId NOTIFY assetIdChanged)
    Q_PROPERTY(bool preview READ preview WRITE setPreview NOTIFY previewChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(Status status READ status NOTIFY statusChanged)
    Q_PROPERTY(QUrl imagePath READ imagePath NOTIFY statusChanged)

public:
    enum Status { Null, Downloading, Ready, Error };
    Q_ENUM(Status)

    explicit ImmichImageDownloader(QObject *parent = nullptr);
    ~ImmichImageDownloader();

    void classBegin() override {}
    void componentComplete() override;

    int accountId() const { return m_accountId; }
    void setAccountId(int accountId);
    QString assetId() const { return m_assetId; }
    void setAssetId(const QString &assetId);
    bool preview() const { return m_preview; }
    void setPreview(bool preview);
    bool active() const { return m_active; }
    void setActive(bool active);
    Status status() const { return m_status; }
    QUrl imagePath() const { return m_imagePath; }

Q_SIGNALS:
    void accountIdChanged();
    void assetIdChanged();
    void previewChanged();
    void activeChanged();
    void statusChanged();

private:
    void update();
    void cancelPending();
    void setStatus(Status status, const QString &path = QString());
    int size() const;

    int m_accountId = 0;
    QString m_assetId;
    bool m_preview = false;
    bool m_active = true;
    bool m_complete = false;
    bool m_requested = false;
    Status m_status = Null;
    QUrl m_imagePath;
};

#endif // IMMICH_MODELS_H
