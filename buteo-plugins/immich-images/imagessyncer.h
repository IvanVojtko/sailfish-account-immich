/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef IMMICH_IMAGES_SYNCER_H
#define IMMICH_IMAGES_SYNCER_H

#include "immichsyncer.h"
#include "immichdatabase.h"

#include <QHash>
#include <QSet>
#include <QList>
#include <QStringList>
#include <QVector>

class QNetworkReply;

/*
    Mirrors the account's Immich library metadata into the local database:
      GET /albums
      GET /timeline/buckets[?albumId=]  for the main timeline and every album
      GET /timeline/bucket?timeBucket=  for every bucket
    and then replaces the account's rows in one transaction.
*/
class ImagesSyncer : public ImmichSyncer
{
    Q_OBJECT

public:
    explicit ImagesSyncer(QObject *parent = nullptr);

    void abortSync() override;
    void purgeAccount(int accountId) override;

protected:
    void beginSync() override;
    void cleanUp() override;

private:
    struct Job {
        enum Type { Buckets, Bucket } type;
        QString albumId;   // empty: main timeline
        QString timeBucket;
    };

    void requestAlbums(bool shared);
    void handleAlbums(QNetworkReply *reply);
    void albumListsDone();
    void dispatch();
    void runJob(const Job &job);
    bool handleBuckets(const Job &job, const QByteArray &body);
    bool handleBucket(const Job &job, const QByteArray &body);
    void addAsset(const Immich::AssetInfo &asset, const QString &albumId);
    void writeDatabase();

    QVector<Immich::AlbumInfo> m_albums;
    QHash<QString, Immich::AssetInfo> m_assets;
    QHash<QString, QStringList> m_albumAssets;
    QList<Job> m_queue;
    QList<QNetworkReply *> m_running;
    QSet<QString> m_albumIds;
    int m_pendingAlbumLists = 0;
};

#endif // IMMICH_IMAGES_SYNCER_H
