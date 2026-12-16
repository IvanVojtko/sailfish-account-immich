/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "imagessyncer.h"

#include <algorithm>

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrlQuery>

namespace {

const int MaxParallelRequests = 4;

qint64 parseDate(const QJsonValue &value)
{
    const QString text = value.toString();
    if (text.isEmpty()) {
        return 0;
    }
    QDateTime dateTime = QDateTime::fromString(text, Qt::ISODate);
    if (!dateTime.isValid()) {
        // Qt 5.6 does not accept every ISO 8601 variant; drop fractions.
        QString trimmed = text;
        const int dot = trimmed.indexOf(QLatin1Char('.'));
        if (dot > 0) {
            int end = dot + 1;
            while (end < trimmed.size() && trimmed.at(end).isDigit()) {
                ++end;
            }
            trimmed.remove(dot, end - dot);
        }
        dateTime = QDateTime::fromString(trimmed, Qt::ISODate);
    }
    return dateTime.isValid() ? dateTime.toMSecsSinceEpoch() : 0;
}

// "0:01:02.345000" -> 62345
qint64 parseDuration(const QJsonValue &value)
{
    if (value.isDouble()) {
        return qint64(value.toDouble());
    }
    const QStringList parts = value.toString().split(QLatin1Char(':'));
    if (parts.size() != 3) {
        return 0;
    }
    const double seconds = parts.at(0).toDouble() * 3600.0
            + parts.at(1).toDouble() * 60.0
            + parts.at(2).toDouble();
    return qint64(seconds * 1000.0);
}

QJsonValue at(const QJsonObject &columns, const QString &key, int index)
{
    const QJsonArray array = columns.value(key).toArray();
    return index < array.size() ? array.at(index) : QJsonValue();
}

}

ImagesSyncer::ImagesSyncer(QObject *parent)
    : ImmichSyncer(QStringLiteral("immich-images"), parent)
{
}

void ImagesSyncer::cleanUp()
{
    for (QNetworkReply *reply : m_running) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    m_running.clear();
    m_queue.clear();
    m_albums.clear();
    m_assets.clear();
    m_albumAssets.clear();
    m_albumIds.clear();
    m_pendingAlbumLists = 0;
}

void ImagesSyncer::abortSync()
{
    ImmichSyncer::abortSync();
    finishWithError(QStringLiteral("Aborted"), Buteo::SyncResults::ABORTED);
}

void ImagesSyncer::purgeAccount(int accountId)
{
    Immich::Database db;
    QString error;
    if (db.open(false, &error)) {
        if (!db.removeAccount(accountId, &error)) {
            qCWarning(lcImmich) << "Failed to purge account" << accountId << error;
        }
    }
    Immich::Database::removeImageCache(accountId);
    Immich::Database::notifyChanged();
}

void ImagesSyncer::beginSync()
{
    cleanUp();
    // Plain GET /albums lists owned albums only; albums shared with the user
    // need shared=true.
    m_pendingAlbumLists = 2;
    requestAlbums(false);
    requestAlbums(true);
}

void ImagesSyncer::requestAlbums(bool shared)
{
    QUrlQuery query;
    if (shared) {
        query.addQueryItem(QStringLiteral("shared"), QStringLiteral("true"));
    }
    QNetworkReply *reply = get(QStringLiteral("/albums"), query);
    m_running.append(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        m_running.removeAll(reply);
        reply->deleteLater();
        handleAlbums(reply);
    });
}

void ImagesSyncer::handleAlbums(QNetworkReply *reply)
{
    const QByteArray body = reply->readAll();
    if (m_aborted || m_finished) {
        return;
    }
    if (reply->error() != QNetworkReply::NoError) {
        finishWithReplyError(reply, body, QStringLiteral("Listing albums failed"));
        return;
    }

    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isArray()) {
        // Not an Immich answer (captive portal, proxy page...): never treat
        // it as "no albums", that would wipe the local library.
        finishWithError(QStringLiteral("Unexpected response when listing albums"),
                        Buteo::SyncResults::INTERNAL_ERROR);
        return;
    }

    const QString userId = m_serviceSettings.value(Immich::UserIdKey).toString();
    for (const QJsonValue &value : doc.array()) {
        const QJsonObject obj = value.toObject();
        Immich::AlbumInfo album;
        album.id = obj.value(QStringLiteral("id")).toString();
        if (album.id.isEmpty() || m_albumIds.contains(album.id)) {
            continue;
        }
        m_albumIds.insert(album.id);
        album.name = obj.value(QStringLiteral("albumName")).toString();
        album.assetCount = obj.value(QStringLiteral("assetCount")).toInt();
        album.thumbnailAssetId = obj.value(QStringLiteral("albumThumbnailAssetId")).toString();
        album.updatedAt = parseDate(obj.value(QStringLiteral("updatedAt")));
        const QString ownerId = obj.value(QStringLiteral("ownerId")).toString();
        album.shared = obj.value(QStringLiteral("shared")).toBool()
                || (!userId.isEmpty() && !ownerId.isEmpty() && ownerId != userId);
        m_albums.append(album);
        m_albumAssets.insert(album.id, QStringList());
    }

    if (--m_pendingAlbumLists == 0) {
        albumListsDone();
    }
}

void ImagesSyncer::albumListsDone()
{
    // Most recently changed albums first.
    std::sort(m_albums.begin(), m_albums.end(), [](const Immich::AlbumInfo &a, const Immich::AlbumInfo &b) {
        return a.updatedAt > b.updatedAt;
    });

    m_queue.append(Job { Job::Buckets, QString(), QString() });
    for (const Immich::AlbumInfo &album : m_albums) {
        if (album.assetCount > 0) {
            m_queue.append(Job { Job::Buckets, album.id, QString() });
        }
    }
    dispatch();
}

void ImagesSyncer::dispatch()
{
    if (m_aborted || m_finished) {
        return;
    }
    while (m_running.size() < MaxParallelRequests && !m_queue.isEmpty()) {
        runJob(m_queue.takeFirst());
    }
    if (m_running.isEmpty() && m_queue.isEmpty()) {
        writeDatabase();
    }
}

void ImagesSyncer::runJob(const Job &job)
{
    QUrlQuery query;
    if (job.albumId.isEmpty()) {
        query.addQueryItem(QStringLiteral("visibility"), QStringLiteral("timeline"));
    } else {
        query.addQueryItem(QStringLiteral("albumId"), job.albumId);
    }
    QString path;
    if (job.type == Job::Buckets) {
        path = QStringLiteral("/timeline/buckets");
    } else {
        path = QStringLiteral("/timeline/bucket");
        query.addQueryItem(QStringLiteral("timeBucket"), job.timeBucket);
    }

    QNetworkReply *reply = get(path, query);
    m_running.append(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, job]() {
        m_running.removeAll(reply);
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        if (m_aborted || m_finished) {
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            if (!job.albumId.isEmpty() && Immich::httpStatus(reply) == 404) {
                // Album deleted while syncing.
                m_albumAssets.remove(job.albumId);
                dispatch();
                return;
            }
            finishWithReplyError(reply, body, QStringLiteral("Listing %1 failed").arg(job.albumId.isEmpty()
                                                                                     ? QStringLiteral("timeline")
                                                                                     : job.albumId));
            return;
        }
        const bool ok = job.type == Job::Buckets ? handleBuckets(job, body) : handleBucket(job, body);
        if (!ok) {
            finishWithError(QStringLiteral("Unexpected response from %1").arg(reply->url().path()),
                            Buteo::SyncResults::INTERNAL_ERROR);
            return;
        }
        dispatch();
    });
}

bool ImagesSyncer::handleBuckets(const Job &job, const QByteArray &body)
{
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (!doc.isArray()) {
        return false;
    }
    const QJsonArray buckets = doc.array();
    for (const QJsonValue &value : buckets) {
        const QJsonObject bucket = value.toObject();
        const QString timeBucket = bucket.value(QStringLiteral("timeBucket")).toString();
        if (!timeBucket.isEmpty() && bucket.value(QStringLiteral("count")).toInt() > 0) {
            m_queue.append(Job { Job::Bucket, job.albumId, timeBucket });
        }
    }
    return true;
}

void ImagesSyncer::addAsset(const Immich::AssetInfo &asset, const QString &albumId)
{
    auto it = m_assets.find(asset.id);
    if (it == m_assets.end()) {
        it = m_assets.insert(asset.id, asset);
    }
    if (albumId.isEmpty()) {
        it->inTimeline = true;
    } else {
        m_albumAssets[albumId].append(asset.id);
    }
}

bool ImagesSyncer::handleBucket(const Job &job, const QByteArray &body)
{
    const QJsonDocument doc = QJsonDocument::fromJson(body);

    if (doc.isObject()) {
        // Immich >= 1.133: columnar response, one array per property.
        const QJsonObject columns = doc.object();
        const QJsonArray ids = columns.value(QStringLiteral("id")).toArray();
        for (int i = 0; i < ids.size(); ++i) {
            if (at(columns, QStringLiteral("isTrashed"), i).toBool()) {
                continue;
            }
            Immich::AssetInfo asset;
            asset.id = ids.at(i).toString();
            if (asset.id.isEmpty()) {
                continue;
            }
            asset.isImage = at(columns, QStringLiteral("isImage"), i).toBool(true);
            asset.createdAt = parseDate(at(columns, QStringLiteral("fileCreatedAt"), i));
            const QJsonValue ratio = at(columns, QStringLiteral("ratio"), i);
            asset.ratio = ratio.isDouble() && ratio.toDouble() > 0 ? ratio.toDouble() : 1.0;
            asset.durationMs = parseDuration(at(columns, QStringLiteral("duration"), i));
            asset.livePhotoVideoId = at(columns, QStringLiteral("livePhotoVideoId"), i).toString();
            addAsset(asset, job.albumId);
        }
    } else if (doc.isArray()) {
        // Older servers: array of AssetResponseDto.
        for (const QJsonValue &value : doc.array()) {
            const QJsonObject obj = value.toObject();
            if (obj.value(QStringLiteral("isTrashed")).toBool()) {
                continue;
            }
            Immich::AssetInfo asset;
            asset.id = obj.value(QStringLiteral("id")).toString();
            if (asset.id.isEmpty()) {
                continue;
            }
            asset.isImage = obj.value(QStringLiteral("type")).toString() != QLatin1String("VIDEO");
            asset.createdAt = parseDate(obj.value(QStringLiteral("fileCreatedAt")));
            asset.durationMs = parseDuration(obj.value(QStringLiteral("duration")));
            asset.livePhotoVideoId = obj.value(QStringLiteral("livePhotoVideoId")).toString();
            addAsset(asset, job.albumId);
        }
    } else {
        return false;
    }
    return true;
}

void ImagesSyncer::writeDatabase()
{
    // Album asset counts from what was actually listed (excludes trashed).
    for (Immich::AlbumInfo &album : m_albums) {
        album.assetCount = m_albumAssets.value(album.id).size();
    }

    Immich::Database db;
    QString error;
    if (!db.open(false, &error) || !db.replaceAccount(m_accountId, m_albums, m_assets, m_albumAssets, &error)) {
        finishWithError(QStringLiteral("Database update failed: %1").arg(error),
                        Buteo::SyncResults::DATABASE_FAILURE);
        return;
    }
    db.close();
    Immich::Database::notifyChanged();

    finishWithSuccess(QStringLiteral("%1 albums, %2 assets").arg(m_albums.size()).arg(m_assets.size()));
}
