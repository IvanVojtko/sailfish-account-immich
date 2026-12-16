/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "immichupload.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHttpMultiPart>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QDebug>

namespace Immich {

namespace {

// "backup": picked up by automatic upload. Only camera-ready formats are:
// RAW/DNG files and app working files (ProCam's .raw16 etc.) stay on the
// phone, as do screenshots and other images. Every type here can still be
// sent through the Share menu.
struct MediaSuffix { const char *suffix; const char *mime; bool video; bool backup; };

const MediaSuffix MediaSuffixes[] = {
    { "jpg", "image/jpeg", false, true },
    { "jpeg", "image/jpeg", false, true },
    { "heic", "image/heic", false, true },
    { "heif", "image/heif", false, true },
    { "png", "image/png", false, false },
    { "gif", "image/gif", false, false },
    { "webp", "image/webp", false, false },
    { "avif", "image/avif", false, false },
    { "dng", "image/x-adobe-dng", false, false },
    { "tif", "image/tiff", false, false },
    { "tiff", "image/tiff", false, false },
    { "bmp", "image/bmp", false, false },
    { "mp4", "video/mp4", true, true },
    { "m4v", "video/x-m4v", true, true },
    { "mov", "video/quicktime", true, true },
    { "3gp", "video/3gpp", true, true },
    { "mkv", "video/x-matroska", true, true },
    { "webm", "video/webm", true, true },
    { "avi", "video/x-msvideo", true, true },
};
const MediaSuffix *findSuffix(const QString &filePath)
{
    const QString suffix = QFileInfo(filePath).suffix().toLower();
    for (const MediaSuffix &entry : MediaSuffixes) {
        if (suffix == QLatin1String(entry.suffix)) {
            return &entry;
        }
    }
    return nullptr;
}

QString isoDate(const QDateTime &dateTime)
{
    return dateTime.toUTC().toString(Qt::ISODate);
}

QHttpPart textPart(const QString &name, const QString &value)
{
    QHttpPart part;
    part.setHeader(QNetworkRequest::ContentDispositionHeader,
                   QStringLiteral("form-data; name=\"%1\"").arg(name));
    part.setBody(value.toUtf8());
    return part;
}

}

QString fileChecksum(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return QString();
    }
    QCryptographicHash hash(QCryptographicHash::Sha1);
    if (!hash.addData(&file)) {
        return QString();
    }
    return QString::fromLatin1(hash.result().toBase64());
}

QString mimeTypeForFile(const QString &filePath)
{
    const MediaSuffix *entry = findSuffix(filePath);
    return entry ? QString::fromLatin1(entry->mime) : QStringLiteral("application/octet-stream");
}

bool isSupportedMediaFile(const QString &filePath, bool includeVideos)
{
    const MediaSuffix *entry = findSuffix(filePath);
    return entry && entry->backup && (includeVideos || !entry->video);
}

// ---------------------------------------------------------------- AssetUpload

AssetUpload::AssetUpload(QNetworkAccessManager *qnam, const Auth &auth, QObject *parent)
    : QObject(parent)
    , m_qnam(qnam)
    , m_auth(auth)
{
}

AssetUpload::~AssetUpload()
{
    if (m_reply) {
        m_reply->disconnect(this);
        m_reply->abort();
        m_reply->deleteLater();
    }
}

void AssetUpload::cancel()
{
    m_canceled = true;
    if (m_reply) {
        m_reply->abort();
    }
}

void AssetUpload::start(const QString &filePath, const QString &deviceId, const QString &knownChecksum)
{
    const QFileInfo info(filePath);
    if (!info.isFile() || !info.isReadable()) {
        emit failed(QStringLiteral("Cannot read %1").arg(filePath), LocalFileError, false);
        return;
    }

    const QString checksum = knownChecksum.isEmpty() ? fileChecksum(filePath) : knownChecksum;

    QFile *file = new QFile(filePath);
    if (!file->open(QIODevice::ReadOnly)) {
        delete file;
        emit failed(QStringLiteral("Cannot open %1").arg(filePath), LocalFileError, false);
        return;
    }

    QHttpMultiPart *multiPart = new QHttpMultiPart(QHttpMultiPart::FormDataType);
    const QDateTime modified = info.lastModified();
    // Camera files do not have a reliable birth time on Linux; the server reads
    // the real capture time from EXIF / container metadata anyway.
    const QDateTime created = modified;

    // deviceAssetId / deviceId are required by Immich <= 2.x and ignored by
    // newer servers (unknown multipart fields are stripped).
    multiPart->append(textPart(QStringLiteral("deviceAssetId"),
                               QStringLiteral("%1-%2").arg(info.fileName()).arg(info.size())));
    multiPart->append(textPart(QStringLiteral("deviceId"),
                               deviceId.isEmpty() ? QStringLiteral("sailfishos") : deviceId));
    multiPart->append(textPart(QStringLiteral("fileCreatedAt"), isoDate(created)));
    multiPart->append(textPart(QStringLiteral("fileModifiedAt"), isoDate(modified)));
    multiPart->append(textPart(QStringLiteral("filename"), info.fileName()));
    multiPart->append(textPart(QStringLiteral("isFavorite"), QStringLiteral("false")));

    QHttpPart filePart;
    filePart.setHeader(QNetworkRequest::ContentTypeHeader, mimeTypeForFile(filePath));
    QString escapedName = info.fileName();
    escapedName.replace(QLatin1Char('"'), QLatin1Char('_'));
    filePart.setHeader(QNetworkRequest::ContentDispositionHeader,
                       QStringLiteral("form-data; name=\"assetData\"; filename=\"%1\"").arg(escapedName));
    filePart.setBodyDevice(file);
    file->setParent(multiPart);
    multiPart->append(filePart);

    QNetworkRequest request = createRequest(m_auth, QStringLiteral("/assets"));
    // Multipart responses must not be redirected (body cannot be replayed).
    request.setAttribute(QNetworkRequest::FollowRedirectsAttribute, false);
    if (!checksum.isEmpty()) {
        request.setRawHeader("x-immich-checksum", checksum.toLatin1());
    }

    QNetworkReply *reply = m_qnam->post(request, multiPart);
    multiPart->setParent(reply);
    prepareReply(reply, m_auth.ignoreSslErrors);
    m_reply = reply;

    connect(reply, &QNetworkReply::uploadProgress, this, [this](qint64 sent, qint64 total) {
        if (total > 0) {
            emit progress(qreal(sent) / qreal(total));
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        m_reply.clear();
        const QByteArray body = reply->readAll();
        if (m_canceled) {
            emit canceled();
            return;
        }
        const int status = httpStatus(reply);
        const QJsonObject obj = QJsonDocument::fromJson(body).object();
        const QString id = obj.value(QStringLiteral("id")).toString();
        if (reply->error() != QNetworkReply::NoError || id.isEmpty()) {
            const QJsonValue message = obj.value(QStringLiteral("message"));
            const bool immichError = reply->error() != QNetworkReply::NoError
                    && (message.isString() || message.isArray());
            emit failed(errorMessage(reply, body), status, immichError);
            return;
        }
        emit finished(id, obj.value(QStringLiteral("status")).toString() == QLatin1String("duplicate"));
    });
}

// ---------------------------------------------------------------- AlbumAdder

AlbumAdder::AlbumAdder(QNetworkAccessManager *qnam, const Auth &auth, QObject *parent)
    : QObject(parent)
    , m_qnam(qnam)
    , m_auth(auth)
{
}

void AlbumAdder::fail(QNetworkReply *reply, const QByteArray &body)
{
    emit failed(errorMessage(reply, body), httpStatus(reply));
}

void AlbumAdder::start(const QString &albumName, const QStringList &assetIds)
{
    m_albumName = albumName.trimmed();
    m_assetIds = assetIds;
    if (m_albumName.isEmpty() || m_assetIds.isEmpty()) {
        emit finished();
        return;
    }

    QNetworkReply *reply = m_qnam->get(createRequest(m_auth, QStringLiteral("/albums")));
    prepareReply(reply, m_auth.ignoreSslErrors);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            fail(reply, body);
            return;
        }
        const QJsonArray albums = QJsonDocument::fromJson(body).array();
        for (const QJsonValue &value : albums) {
            const QJsonObject album = value.toObject();
            if (album.value(QStringLiteral("albumName")).toString() == m_albumName) {
                addToAlbum(album.value(QStringLiteral("id")).toString());
                return;
            }
        }

        // Not found: create it with the assets in one call.
        QJsonObject create;
        create.insert(QStringLiteral("albumName"), m_albumName);
        create.insert(QStringLiteral("assetIds"), QJsonArray::fromStringList(m_assetIds));
        QNetworkRequest request = createRequest(m_auth, QStringLiteral("/albums"));
        request.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/json"));
        QNetworkReply *createReply = m_qnam->post(request, QJsonDocument(create).toJson(QJsonDocument::Compact));
        prepareReply(createReply, m_auth.ignoreSslErrors);
        connect(createReply, &QNetworkReply::finished, this, [this, createReply]() {
            createReply->deleteLater();
            const QByteArray createBody = createReply->readAll();
            if (createReply->error() != QNetworkReply::NoError) {
                fail(createReply, createBody);
            } else {
                emit finished();
            }
        });
    });
}

void AlbumAdder::addToAlbum(const QString &albumId)
{
    QJsonObject body;
    body.insert(QStringLiteral("ids"), QJsonArray::fromStringList(m_assetIds));
    QNetworkRequest request = createRequest(m_auth, QStringLiteral("/albums/%1/assets").arg(albumId));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/json"));
    QNetworkReply *reply = m_qnam->put(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    prepareReply(reply, m_auth.ignoreSslErrors);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray data = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            fail(reply, data);
        } else {
            emit finished();
        }
    });
}

}
