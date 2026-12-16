/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Uploads one local file to POST /api/assets. Used by the camera upload Buteo
 * plugin and by the Transfer Engine (Share menu) plugin.
 */

#ifndef IMMICH_UPLOAD_H
#define IMMICH_UPLOAD_H

#include "immichapi.h"

#include <QObject>
#include <QPointer>
#include <QStringList>

class QNetworkAccessManager;
class QNetworkReply;
class QFile;

namespace Immich {

// SHA-1 of the file, base64 encoded (as accepted by x-immich-checksum and
// /assets/bulk-upload-check). Empty on read error.
QString fileChecksum(const QString &filePath);

// MIME type guess from the file name, e.g. "image/jpeg", "video/mp4".
QString mimeTypeForFile(const QString &filePath);
// True for files automatic upload takes: JPEG/HEIC photos and videos.
bool isSupportedMediaFile(const QString &filePath, bool includeVideos);

class AssetUpload : public QObject
{
    Q_OBJECT

public:
    AssetUpload(QNetworkAccessManager *qnam, const Auth &auth, QObject *parent = nullptr);
    ~AssetUpload();

    // checksum may be empty; it is computed if needed.
    void start(const QString &filePath, const QString &deviceId, const QString &checksum = QString());
    void cancel();

public:
    enum { LocalFileError = -1 };

Q_SIGNALS:
    void progress(qreal fraction);
    void finished(const QString &assetId, bool duplicate);
    // httpStatus is LocalFileError when the file cannot be read. immichError
    // is true when the server answered with an Immich JSON error body (a real
    // rejection rather than a proxy or gateway failure).
    void failed(const QString &errorString, int httpStatus, bool immichError);
    void canceled();

private:
    QNetworkAccessManager *m_qnam;
    Auth m_auth;
    QPointer<QNetworkReply> m_reply;
    bool m_canceled = false;
};

// Adds assets to the album with the given name, creating the album if needed.
class AlbumAdder : public QObject
{
    Q_OBJECT

public:
    AlbumAdder(QNetworkAccessManager *qnam, const Auth &auth, QObject *parent = nullptr);

    void start(const QString &albumName, const QStringList &assetIds);

Q_SIGNALS:
    void finished();
    void failed(const QString &errorString, int httpStatus);

private:
    void addToAlbum(const QString &albumId);
    void fail(QNetworkReply *reply, const QByteArray &body);

    QNetworkAccessManager *m_qnam;
    Auth m_auth;
    QString m_albumName;
    QStringList m_assetIds;
};

}

#endif // IMMICH_UPLOAD_H
