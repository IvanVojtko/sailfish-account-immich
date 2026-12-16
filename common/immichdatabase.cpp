/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "immichdatabase.h"

#include <QAtomicInt>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QVariant>
#include <QDebug>

namespace Immich {

const QString ChangeSignalPath = QStringLiteral("/app/immich/sailfish/gallery");
const QString ChangeSignalInterface = QStringLiteral("app.immich.sailfish.gallery");
const QString ChangeSignalName = QStringLiteral("dataChanged");

namespace {
const int SchemaVersion = 1;
QAtomicInt connectionCounter;
}

Database::Database()
    : m_connectionName(QStringLiteral("immich-db-%1").arg(connectionCounter.fetchAndAddOrdered(1)))
{
}

Database::~Database()
{
    close();
}

QString Database::dataDirectory()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
            + QStringLiteral("/system/privileged/Images");
}

QString Database::databasePath()
{
    return dataDirectory() + QStringLiteral("/immich.db");
}

QString Database::imageCacheDirectory(int accountId)
{
    return dataDirectory() + QStringLiteral("/immich/") + QString::number(accountId);
}

void Database::removeImageCache(int accountId)
{
    QDir dir(imageCacheDirectory(accountId));
    if (dir.exists() && !dir.removeRecursively()) {
        qWarning() << "Immich: failed to remove image cache" << dir.path();
    }
}

void Database::notifyChanged()
{
    QDBusMessage message = QDBusMessage::createSignal(ChangeSignalPath, ChangeSignalInterface, ChangeSignalName);
    QDBusConnection::sessionBus().send(message);
}

bool Database::isOpen() const
{
    return m_db.isValid() && m_db.isOpen();
}

void Database::close()
{
    if (m_db.isValid()) {
        m_db.close();
        m_db = QSqlDatabase();
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool Database::exec(const QString &statement, QString *error)
{
    QSqlQuery query(m_db);
    if (!query.exec(statement)) {
        const QString message = query.lastError().text();
        qWarning() << "Immich: SQL failed:" << statement << message;
        if (error) {
            *error = message;
        }
        return false;
    }
    return true;
}

bool Database::open(bool readOnly, QString *error)
{
    if (isOpen()) {
        return true;
    }
    if (!QDir().mkpath(dataDirectory())) {
        if (error) {
            *error = QStringLiteral("Cannot create %1").arg(dataDirectory());
        }
        return false;
    }

    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    m_db.setDatabaseName(databasePath());
    m_db.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=10000"));
    if (!m_db.open()) {
        if (error) {
            *error = m_db.lastError().text();
        }
        qWarning() << "Immich: cannot open database" << databasePath() << m_db.lastError().text();
        close();
        return false;
    }

    exec(QStringLiteral("PRAGMA journal_mode = WAL"), nullptr);
    exec(QStringLiteral("PRAGMA foreign_keys = OFF"), nullptr);
    // Readers create the schema too, so a Gallery started before the first
    // sync sees empty tables instead of errors.
    Q_UNUSED(readOnly)
    return createSchema(error);
}

bool Database::createSchema(QString *error)
{
    QSqlQuery versionQuery(m_db);
    int version = 0;
    if (versionQuery.exec(QStringLiteral("PRAGMA user_version")) && versionQuery.next()) {
        version = versionQuery.value(0).toInt();
    }
    if (version == SchemaVersion) {
        return true;
    }
    if (version > SchemaVersion) {
        qWarning() << "Immich: database schema" << version << "is newer than supported" << SchemaVersion;
        return true;
    }

    const QStringList statements = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS albums ("
                       " account_id INTEGER NOT NULL,"
                       " album_id TEXT NOT NULL,"
                       " name TEXT,"
                       " asset_count INTEGER,"
                       " thumbnail_asset_id TEXT,"
                       " updated_at INTEGER,"
                       " shared INTEGER,"
                       " position INTEGER,"
                       " PRIMARY KEY (account_id, album_id))"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS assets ("
                       " account_id INTEGER NOT NULL,"
                       " asset_id TEXT NOT NULL,"
                       " is_image INTEGER,"
                       " created_at INTEGER,"
                       " ratio REAL,"
                       " duration_ms INTEGER,"
                       " live_video_id TEXT,"
                       " in_timeline INTEGER,"
                       " PRIMARY KEY (account_id, asset_id))"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS assets_timeline ON assets (account_id, in_timeline, created_at)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS album_assets ("
                       " account_id INTEGER NOT NULL,"
                       " album_id TEXT NOT NULL,"
                       " asset_id TEXT NOT NULL,"
                       " PRIMARY KEY (account_id, album_id, asset_id))"),
        QStringLiteral("PRAGMA user_version = %1").arg(SchemaVersion)
    };

    if (!m_db.transaction()) {
        if (error) {
            *error = m_db.lastError().text();
        }
        return false;
    }
    for (const QString &statement : statements) {
        if (!exec(statement, error)) {
            m_db.rollback();
            return false;
        }
    }
    return m_db.commit();
}

bool Database::replaceAccount(int accountId,
                              const QVector<AlbumInfo> &albums,
                              const QHash<QString, AssetInfo> &assets,
                              const QHash<QString, QStringList> &albumAssets,
                              QString *error)
{
    if (!isOpen() && !open(false, error)) {
        return false;
    }
    if (!m_db.transaction()) {
        if (error) {
            *error = m_db.lastError().text();
        }
        return false;
    }

    auto fail = [this, error](QSqlQuery &query) {
        if (error) {
            *error = query.lastError().text();
        }
        qWarning() << "Immich: database update failed:" << query.lastError().text();
        m_db.rollback();
        return false;
    };

    {
        QSqlQuery query(m_db);
        const QStringList tables = { QStringLiteral("albums"), QStringLiteral("assets"), QStringLiteral("album_assets") };
        for (const QString &table : tables) {
            query.prepare(QStringLiteral("DELETE FROM %1 WHERE account_id = ?").arg(table));
            query.addBindValue(accountId);
            if (!query.exec()) {
                return fail(query);
            }
        }
    }

    {
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral("INSERT INTO albums (account_id, album_id, name, asset_count,"
                                     " thumbnail_asset_id, updated_at, shared, position)"
                                     " VALUES (?, ?, ?, ?, ?, ?, ?, ?)"));
        int position = 0;
        for (const AlbumInfo &album : albums) {
            query.addBindValue(accountId);
            query.addBindValue(album.id);
            query.addBindValue(album.name);
            query.addBindValue(album.assetCount);
            query.addBindValue(album.thumbnailAssetId);
            query.addBindValue(album.updatedAt);
            query.addBindValue(album.shared ? 1 : 0);
            query.addBindValue(position++);
            if (!query.exec()) {
                return fail(query);
            }
        }
    }

    {
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral("INSERT INTO assets (account_id, asset_id, is_image, created_at, ratio,"
                                     " duration_ms, live_video_id, in_timeline)"
                                     " VALUES (?, ?, ?, ?, ?, ?, ?, ?)"));
        for (auto it = assets.constBegin(); it != assets.constEnd(); ++it) {
            const AssetInfo &asset = it.value();
            query.addBindValue(accountId);
            query.addBindValue(asset.id);
            query.addBindValue(asset.isImage ? 1 : 0);
            query.addBindValue(asset.createdAt);
            query.addBindValue(asset.ratio);
            query.addBindValue(asset.durationMs);
            query.addBindValue(asset.livePhotoVideoId);
            query.addBindValue(asset.inTimeline ? 1 : 0);
            if (!query.exec()) {
                return fail(query);
            }
        }
    }

    {
        QSqlQuery query(m_db);
        query.prepare(QStringLiteral("INSERT OR IGNORE INTO album_assets (account_id, album_id, asset_id)"
                                     " VALUES (?, ?, ?)"));
        for (auto it = albumAssets.constBegin(); it != albumAssets.constEnd(); ++it) {
            for (const QString &assetId : it.value()) {
                query.addBindValue(accountId);
                query.addBindValue(it.key());
                query.addBindValue(assetId);
                if (!query.exec()) {
                    return fail(query);
                }
            }
        }
    }

    if (!m_db.commit()) {
        if (error) {
            *error = m_db.lastError().text();
        }
        m_db.rollback();
        return false;
    }
    return true;
}

bool Database::removeAccount(int accountId, QString *error)
{
    return replaceAccount(accountId, QVector<AlbumInfo>(), QHash<QString, AssetInfo>(),
                          QHash<QString, QStringList>(), error);
}

QList<int> Database::accountIds()
{
    QList<int> result;
    if (!isOpen()) {
        return result;
    }
    QSqlQuery query(m_db);
    if (query.exec(QStringLiteral("SELECT DISTINCT account_id FROM assets"))) {
        while (query.next()) {
            result.append(query.value(0).toInt());
        }
    }
    return result;
}

QVector<AlbumInfo> Database::albums(int accountId)
{
    QVector<AlbumInfo> result;
    if (!isOpen()) {
        return result;
    }
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("SELECT album_id, name, asset_count, thumbnail_asset_id, updated_at, shared"
                                 " FROM albums WHERE account_id = ? ORDER BY position"));
    query.addBindValue(accountId);
    if (!query.exec()) {
        qWarning() << "Immich: album query failed:" << query.lastError().text();
        return result;
    }
    while (query.next()) {
        AlbumInfo album;
        album.id = query.value(0).toString();
        album.name = query.value(1).toString();
        album.assetCount = query.value(2).toInt();
        album.thumbnailAssetId = query.value(3).toString();
        album.updatedAt = query.value(4).toLongLong();
        album.shared = query.value(5).toInt() != 0;
        result.append(album);
    }
    return result;
}

QVector<AssetInfo> Database::assets(int accountId, const QString &albumId)
{
    QVector<AssetInfo> result;
    if (!isOpen()) {
        return result;
    }
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    if (albumId.isEmpty()) {
        query.prepare(QStringLiteral("SELECT asset_id, is_image, created_at, ratio, duration_ms, live_video_id, in_timeline"
                                     " FROM assets WHERE account_id = ? AND in_timeline = 1"
                                     " ORDER BY created_at DESC"));
        query.addBindValue(accountId);
    } else {
        query.prepare(QStringLiteral("SELECT a.asset_id, a.is_image, a.created_at, a.ratio, a.duration_ms,"
                                     " a.live_video_id, a.in_timeline"
                                     " FROM album_assets aa JOIN assets a"
                                     " ON a.account_id = aa.account_id AND a.asset_id = aa.asset_id"
                                     " WHERE aa.account_id = ? AND aa.album_id = ?"
                                     " ORDER BY a.created_at DESC"));
        query.addBindValue(accountId);
        query.addBindValue(albumId);
    }
    if (!query.exec()) {
        qWarning() << "Immich: asset query failed:" << query.lastError().text();
        return result;
    }
    while (query.next()) {
        AssetInfo asset;
        asset.id = query.value(0).toString();
        asset.isImage = query.value(1).toInt() != 0;
        asset.createdAt = query.value(2).toLongLong();
        asset.ratio = query.value(3).toDouble();
        asset.durationMs = query.value(4).toLongLong();
        asset.livePhotoVideoId = query.value(5).toString();
        asset.inTimeline = query.value(6).toInt() != 0;
        result.append(asset);
    }
    return result;
}

int Database::assetCount(int accountId, const QString &albumId)
{
    if (!isOpen()) {
        return 0;
    }
    QSqlQuery query(m_db);
    if (albumId.isEmpty()) {
        query.prepare(QStringLiteral("SELECT COUNT(*) FROM assets WHERE account_id = ? AND in_timeline = 1"));
        query.addBindValue(accountId);
    } else {
        query.prepare(QStringLiteral("SELECT COUNT(*) FROM album_assets WHERE account_id = ? AND album_id = ?"));
        query.addBindValue(accountId);
        query.addBindValue(albumId);
    }
    if (query.exec() && query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

QString Database::latestAssetId(int accountId, const QString &albumId)
{
    if (!isOpen()) {
        return QString();
    }
    QSqlQuery query(m_db);
    if (albumId.isEmpty()) {
        query.prepare(QStringLiteral("SELECT asset_id FROM assets WHERE account_id = ? AND in_timeline = 1"
                                     " AND is_image = 1 ORDER BY created_at DESC LIMIT 1"));
        query.addBindValue(accountId);
    } else {
        query.prepare(QStringLiteral("SELECT a.asset_id FROM album_assets aa JOIN assets a"
                                     " ON a.account_id = aa.account_id AND a.asset_id = aa.asset_id"
                                     " WHERE aa.account_id = ? AND aa.album_id = ?"
                                     " ORDER BY a.created_at DESC LIMIT 1"));
        query.addBindValue(accountId);
        query.addBindValue(albumId);
    }
    if (query.exec() && query.next()) {
        return query.value(0).toString();
    }
    return QString();
}

}
