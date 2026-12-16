/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef IMMICH_GALLERY_CACHE_H
#define IMMICH_GALLERY_CACHE_H

#include "immichapi.h"
#include "immichdatabase.h"

#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QScopedPointer>
#include <QSet>
#include <QTimer>

namespace Immich { class SignIn; }
class QNetworkReply;

/*
    Process wide singleton used by the Gallery extension:
      - read access to the metadata database + change notifications
      - credentials of each account (from signond)
      - on-disk cache of thumbnails and previews, downloaded on demand
*/
class ImmichGalleryCache : public QObject
{
    Q_OBJECT

public:
    enum ImageSize { Thumbnail = 0, Preview = 1 };
    Q_ENUM(ImageSize)

    static ImmichGalleryCache *instance();
    ~ImmichGalleryCache();

    Immich::Database *database();

    // Path of the cached image file, or empty if not downloaded yet.
    QString cachedImagePath(int accountId, const QString &assetId, int size) const;
    void requestImage(int accountId, const QString &assetId, int size);
    void cancelImage(int accountId, const QString &assetId, int size);

    // Streaming URL (credentials in the query, as the media player cannot set
    // headers). Empty until the account's credentials are loaded; listen to
    // credentialsChanged() and ask again.
    Q_INVOKABLE QString videoUrl(int accountId, const QString &assetId);
    Q_INVOKABLE bool hasCredentials(int accountId) const { return m_auth.contains(accountId); }
    Q_INVOKABLE void triggerSync(int accountId);

Q_SIGNALS:
    void imageReady(int accountId, const QString &assetId, int size, const QString &path);
    void imageFailed(int accountId, const QString &assetId, int size);
    void dataChanged();
    void credentialsChanged(int accountId);

private Q_SLOTS:
    void onDatabaseChanged();
    void onSyncStatus(const QString &profileId, int status, const QString &message, int details);

private:
    explicit ImmichGalleryCache(QObject *parent = nullptr);

    struct Request {
        int accountId;
        QString assetId;
        int size;
        QString key() const;
    };

    void ensureSignedIn(int accountId);
    void processQueue();
    void startDownload(const Request &request);
    void finishRequest(const Request &request, QNetworkReply *reply);
    void failAccountRequests(int accountId);

    QNetworkAccessManager m_qnam;
    QScopedPointer<Immich::Database> m_db;
    Immich::SignIn *m_signIn;
    QHash<int, Immich::Auth> m_auth;
    QSet<int> m_signingIn;
    QHash<int, qint64> m_signInFailed;   // account -> time of failure (ms)
    QList<Request> m_pending;         // newest last; processed LIFO
    QSet<QString> m_inFlight;
    QTimer m_changeTimer;
};

#endif // IMMICH_GALLERY_CACHE_H
