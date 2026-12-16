/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Local cache of the Immich library metadata. Written by the immich.Images
 * Buteo sync plugin, read by the Gallery extension.
 *
 * Location: ~/.local/share/system/privileged/Images/immich.db
 * (msyncd and the sandboxed Gallery both have the Privileged permission).
 */

#ifndef IMMICH_DATABASE_H
#define IMMICH_DATABASE_H

#include <QHash>
#include <QList>
#include <QSqlDatabase>
#include <QString>
#include <QStringList>
#include <QVector>

namespace Immich {

struct AlbumInfo
{
    QString id;
    QString name;
    QString thumbnailAssetId;
    int assetCount = 0;
    qint64 updatedAt = 0;   // msecs since epoch
    bool shared = false;

    bool operator==(const AlbumInfo &o) const
    {
        return id == o.id && name == o.name && thumbnailAssetId == o.thumbnailAssetId
                && assetCount == o.assetCount && updatedAt == o.updatedAt && shared == o.shared;
    }
};

struct AssetInfo
{
    QString id;
    bool isImage = true;
    qint64 createdAt = 0;   // msecs since epoch (fileCreatedAt)
    double ratio = 1.0;     // width / height
    qint64 durationMs = 0;
    QString livePhotoVideoId;
    bool inTimeline = false;

    bool operator==(const AssetInfo &o) const
    {
        return id == o.id && isImage == o.isImage && createdAt == o.createdAt && ratio == o.ratio
                && durationMs == o.durationMs && livePhotoVideoId == o.livePhotoVideoId
                && inTimeline == o.inTimeline;
    }
};

// D-Bus signal sent on the session bus after the database changed.
extern const QString ChangeSignalPath;       // "/app/immich/sailfish/gallery"
extern const QString ChangeSignalInterface;  // "app.immich.sailfish.gallery"
extern const QString ChangeSignalName;       // "dataChanged"

class Database
{
public:
    Database();
    ~Database();

    bool open(bool readOnly = false, QString *error = nullptr);
    bool isOpen() const;
    void close();

    // Replaces everything stored for the account in a single transaction.
    bool replaceAccount(int accountId,
                        const QVector<AlbumInfo> &albums,
                        const QHash<QString, AssetInfo> &assets,
                        const QHash<QString, QStringList> &albumAssets,
                        QString *error = nullptr);
    bool removeAccount(int accountId, QString *error = nullptr);

    QList<int> accountIds();
    QVector<AlbumInfo> albums(int accountId);
    // albumId empty: the main timeline (library)
    QVector<AssetInfo> assets(int accountId, const QString &albumId = QString());
    int assetCount(int accountId, const QString &albumId = QString());
    QString latestAssetId(int accountId, const QString &albumId = QString());

    static QString dataDirectory();                 // .../system/privileged/Images
    static QString databasePath();                  // .../immich.db
    static QString imageCacheDirectory(int accountId);  // .../immich/<accountId>
    static void removeImageCache(int accountId);
    static void notifyChanged();

private:
    bool exec(const QString &statement, QString *error);
    bool createSchema(QString *error);

    QString m_connectionName;
    QSqlDatabase m_db;
};

}

#endif // IMMICH_DATABASE_H
