/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "immichmodels.h"
#include "immichgallerycache.h"
#include "immichapi.h"

#include <Accounts/Account>
#include <Accounts/Manager>
#include <Accounts/Service>

#include <QDateTime>

#include <algorithm>
#include <QDebug>

// ---------------------------------------------------------------- ImmichAccountModel

ImmichAccountModel::ImmichAccountModel(QObject *parent)
    : QAbstractListModel(parent)
    , m_manager(new Accounts::Manager(QStringLiteral("sync"), this))   // typed: emits enabledEvent
{
    connect(m_manager, &Accounts::Manager::accountCreated, this, &ImmichAccountModel::reload);
    connect(m_manager, &Accounts::Manager::accountRemoved, this, &ImmichAccountModel::reload);
    connect(m_manager, &Accounts::Manager::enabledEvent, this, &ImmichAccountModel::reload);
    connect(ImmichGalleryCache::instance(), &ImmichGalleryCache::dataChanged, this, &ImmichAccountModel::reload);
}

ImmichAccountModel::~ImmichAccountModel()
{
}

void ImmichAccountModel::componentComplete()
{
    reload();
}

void ImmichAccountModel::reload()
{
    QVector<Row> rows;
    int total = 0;
    Immich::Database *db = ImmichGalleryCache::instance()->database();
    const Accounts::Service imagesService = m_manager->service(Immich::ImagesServiceName);

    for (Accounts::AccountId id : m_manager->accountList()) {
        Accounts::Account *account = m_manager->account(id);
        if (!account || account->providerName() != Immich::ProviderName) {
            continue;
        }
        account->selectService(Accounts::Service());
        bool enabled = account->isEnabled();
        if (enabled && imagesService.isValid()) {
            account->selectService(imagesService);
            enabled = account->isEnabled();
            account->selectService(Accounts::Service());
        }
        if (!enabled) {
            continue;
        }
        Row row;
        row.accountId = int(id);
        row.displayName = account->displayName();
        row.count = db->assetCount(row.accountId);
        total += row.count;
        rows.append(row);
    }

    const bool same = rows.size() == m_rows.size() && std::equal(rows.begin(), rows.end(), m_rows.begin(),
            [](const Row &a, const Row &b) {
        return a.accountId == b.accountId && a.displayName == b.displayName && a.count == b.count;
    });
    if (same) {
        return;
    }
    const bool countChange = rows.size() != m_rows.size();
    beginResetModel();
    m_rows = rows;
    endResetModel();
    if (countChange) {
        emit countChanged();
    }
    if (total != m_totalCount) {
        m_totalCount = total;
        emit totalCountChanged();
    }
}

int ImmichAccountModel::firstAccountId() const
{
    return m_rows.isEmpty() ? 0 : m_rows.first().accountId;
}

int ImmichAccountModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant ImmichAccountModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) {
        return QVariant();
    }
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case AccountIdRole: return row.accountId;
    case DisplayNameRole: return row.displayName;
    case CountRole: return row.count;
    }
    return QVariant();
}

QHash<int, QByteArray> ImmichAccountModel::roleNames() const
{
    return {
        { AccountIdRole, "accountId" },
        { DisplayNameRole, "displayName" },
        { CountRole, "count" }
    };
}

QVariantMap ImmichAccountModel::at(int row) const
{
    QVariantMap map;
    if (row >= 0 && row < m_rows.size()) {
        map.insert(QStringLiteral("accountId"), m_rows.at(row).accountId);
        map.insert(QStringLiteral("displayName"), m_rows.at(row).displayName);
        map.insert(QStringLiteral("count"), m_rows.at(row).count);
    }
    return map;
}

// ---------------------------------------------------------------- ImmichAlbumModel

ImmichAlbumModel::ImmichAlbumModel(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(ImmichGalleryCache::instance(), &ImmichGalleryCache::dataChanged, this, &ImmichAlbumModel::reload);
}

void ImmichAlbumModel::componentComplete()
{
    m_complete = true;
    reload();
}

void ImmichAlbumModel::setAccountId(int accountId)
{
    if (m_accountId != accountId) {
        m_accountId = accountId;
        emit accountIdChanged();
        reload();
    }
}

void ImmichAlbumModel::reload()
{
    if (!m_complete) {
        return;
    }
    QVector<Immich::AlbumInfo> rows;
    if (m_accountId > 0) {
        Immich::Database *db = ImmichGalleryCache::instance()->database();
        Immich::AlbumInfo library;
        library.assetCount = db->assetCount(m_accountId);
        library.thumbnailAssetId = db->latestAssetId(m_accountId);
        if (library.assetCount > 0) {
            rows.append(library);
        }
        for (const Immich::AlbumInfo &album : db->albums(m_accountId)) {
            if (album.assetCount > 0) {
                rows.append(album);
            }
        }
    }

    if (rows == m_rows) {
        return;   // keep views (scroll position, current item) untouched
    }
    const bool countChange = rows.size() != m_rows.size();
    beginResetModel();
    m_rows = rows;
    endResetModel();
    if (countChange) {
        emit countChanged();
    }
}

int ImmichAlbumModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant ImmichAlbumModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) {
        return QVariant();
    }
    const Immich::AlbumInfo &album = m_rows.at(index.row());
    switch (role) {
    case AccountIdRole: return m_accountId;
    case AlbumIdRole: return album.id;
    case NameRole: return album.name;
    case CountRole: return album.assetCount;
    case ThumbnailAssetIdRole: return album.thumbnailAssetId;
    case IsLibraryRole: return album.id.isEmpty();
    case SharedRole: return album.shared;
    }
    return QVariant();
}

QHash<int, QByteArray> ImmichAlbumModel::roleNames() const
{
    return {
        { AccountIdRole, "accountId" },
        { AlbumIdRole, "albumId" },
        { NameRole, "name" },
        { CountRole, "count" },
        { ThumbnailAssetIdRole, "thumbnailAssetId" },
        { IsLibraryRole, "isLibrary" },
        { SharedRole, "shared" }
    };
}

QVariantMap ImmichAlbumModel::at(int row) const
{
    QVariantMap map;
    const QHash<int, QByteArray> roles = roleNames();
    for (auto it = roles.constBegin(); it != roles.constEnd(); ++it) {
        map.insert(QString::fromLatin1(it.value()), data(index(row, 0), it.key()));
    }
    return map;
}

// ---------------------------------------------------------------- ImmichAssetModel

ImmichAssetModel::ImmichAssetModel(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(ImmichGalleryCache::instance(), &ImmichGalleryCache::dataChanged, this, &ImmichAssetModel::reload);
}

void ImmichAssetModel::componentComplete()
{
    m_complete = true;
    reload();
}

void ImmichAssetModel::setAccountId(int accountId)
{
    if (m_accountId != accountId) {
        m_accountId = accountId;
        emit accountIdChanged();
        reload();
    }
}

void ImmichAssetModel::setAlbumId(const QString &albumId)
{
    if (m_albumId != albumId) {
        m_albumId = albumId;
        emit albumIdChanged();
        reload();
    }
}

void ImmichAssetModel::reload()
{
    if (!m_complete) {
        return;
    }
    QVector<Immich::AssetInfo> rows;
    if (m_accountId > 0) {
        rows = ImmichGalleryCache::instance()->database()->assets(m_accountId, m_albumId);
    }
    if (rows == m_rows) {
        return;   // keep views (scroll position, current item) untouched
    }
    const bool countChange = rows.size() != m_rows.size();
    beginResetModel();
    m_rows = rows;
    endResetModel();
    if (countChange) {
        emit countChanged();
    }
}

int ImmichAssetModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant ImmichAssetModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) {
        return QVariant();
    }
    const Immich::AssetInfo &asset = m_rows.at(index.row());
    switch (role) {
    case AccountIdRole: return m_accountId;
    case AssetIdRole: return asset.id;
    case IsImageRole: return asset.isImage;
    case MimeTypeRole: return asset.isImage ? QStringLiteral("image/jpeg") : QStringLiteral("video/mp4");
    case CreatedRole: return QDateTime::fromMSecsSinceEpoch(asset.createdAt);
    case DurationRole: return int(asset.durationMs / 1000);
    case RatioRole: return asset.ratio;
    }
    return QVariant();
}

QHash<int, QByteArray> ImmichAssetModel::roleNames() const
{
    return {
        { AccountIdRole, "accountId" },
        { AssetIdRole, "assetId" },
        { IsImageRole, "isImage" },
        { MimeTypeRole, "mimeType" },
        { CreatedRole, "created" },
        { DurationRole, "duration" },
        { RatioRole, "ratio" }
    };
}

QVariantMap ImmichAssetModel::get(int row) const
{
    QVariantMap map;
    const QHash<int, QByteArray> roles = roleNames();
    for (auto it = roles.constBegin(); it != roles.constEnd(); ++it) {
        map.insert(QString::fromLatin1(it.value()), data(index(row, 0), it.key()));
    }
    return map;
}

// ---------------------------------------------------------------- ImmichImageDownloader

ImmichImageDownloader::ImmichImageDownloader(QObject *parent)
    : QObject(parent)
{
    ImmichGalleryCache *cache = ImmichGalleryCache::instance();
    connect(cache, &ImmichGalleryCache::imageReady, this,
            [this](int accountId, const QString &assetId, int size, const QString &path) {
        if (accountId == m_accountId && assetId == m_assetId && size == this->size()) {
            m_requested = false;
            setStatus(Ready, path);
        }
    });
    connect(cache, &ImmichGalleryCache::imageFailed, this,
            [this](int accountId, const QString &assetId, int size) {
        if (m_requested && accountId == m_accountId && assetId == m_assetId && size == this->size()) {
            m_requested = false;
            setStatus(Error);
        }
    });
}

ImmichImageDownloader::~ImmichImageDownloader()
{
    cancelPending();
}

int ImmichImageDownloader::size() const
{
    return m_preview ? ImmichGalleryCache::Preview : ImmichGalleryCache::Thumbnail;
}

void ImmichImageDownloader::componentComplete()
{
    m_complete = true;
    update();
}

void ImmichImageDownloader::setAccountId(int accountId)
{
    if (m_accountId != accountId) {
        cancelPending();
        m_accountId = accountId;
        emit accountIdChanged();
        update();
    }
}

void ImmichImageDownloader::setAssetId(const QString &assetId)
{
    if (m_assetId != assetId) {
        cancelPending();
        m_assetId = assetId;
        emit assetIdChanged();
        update();
    }
}

void ImmichImageDownloader::setPreview(bool preview)
{
    if (m_preview != preview) {
        cancelPending();
        m_preview = preview;
        emit previewChanged();
        update();
    }
}

void ImmichImageDownloader::setActive(bool active)
{
    if (m_active != active) {
        m_active = active;
        emit activeChanged();
        if (!active) {
            cancelPending();
            if (m_status == Downloading) {
                setStatus(Null);
            }
        }
        update();
    }
}

void ImmichImageDownloader::cancelPending()
{
    if (m_requested) {
        ImmichGalleryCache::instance()->cancelImage(m_accountId, m_assetId, size());
        m_requested = false;
    }
}

void ImmichImageDownloader::update()
{
    if (!m_complete) {
        return;
    }
    if (m_accountId <= 0 || m_assetId.isEmpty()) {
        setStatus(Null);
        return;
    }
    ImmichGalleryCache *cache = ImmichGalleryCache::instance();
    const QString path = cache->cachedImagePath(m_accountId, m_assetId, size());
    if (!path.isEmpty()) {
        setStatus(Ready, path);
        return;
    }
    if (!m_active) {
        setStatus(Null);
        return;
    }
    m_requested = true;
    setStatus(Downloading);
    cache->requestImage(m_accountId, m_assetId, size());
}

void ImmichImageDownloader::setStatus(Status status, const QString &path)
{
    const QUrl url = path.isEmpty() ? QUrl() : QUrl::fromLocalFile(path);
    if (m_status != status || m_imagePath != url) {
        m_status = status;
        m_imagePath = url;
        emit statusChanged();
    }
}
