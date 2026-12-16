/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef IMMICH_UPLOAD_SYNCER_H
#define IMMICH_UPLOAD_SYNCER_H

#include "immichsyncer.h"

#include <QHash>
#include <QList>
#include <QPointer>
#include <QSqlDatabase>
#include <QStringList>

#include <functional>

class QNetworkReply;
namespace Immich { class AssetUpload; }

// Remembers which local files were already uploaded (per account).
class UploadState
{
public:
    UploadState();
    ~UploadState();

    bool open(int accountId, QString *error);
    void close();

    struct Entry { qint64 size = -1; qint64 mtime = -1; QString status; };
    QHash<QString, Entry> entries();
    bool record(const QString &path, qint64 size, qint64 mtime, const QString &checksum,
                const QString &assetId, const QString &status);

    qint64 cutoff();                 // -1 when not set
    bool setCutoff(qint64 msecs);

    static QString path(int accountId);

private:
    QString m_connectionName;
    QSqlDatabase m_db;
};

/*
    Uploads new photos/videos from the camera folders:
      1. scan the selected folders (default ~/Pictures/Camera, ~/Videos/Camera)
      2. skip files already recorded in the upload state database
      3. POST /assets/bulk-upload-check with SHA-1 checksums (server side dedup)
      4. POST /assets for accepted files, one at a time
*/
class UploadSyncer : public ImmichSyncer
{
    Q_OBJECT

public:
    explicit UploadSyncer(QObject *parent = nullptr);
    ~UploadSyncer();

    void abortSync() override;
    void purgeAccount(int accountId) override;

protected:
    void beginSync() override;
    void cleanUp() override;

private:
    struct Candidate {
        QString path;
        qint64 size = 0;
        qint64 mtime = 0;
        QString checksum;
    };

    bool onAllowedNetwork() const;
    void collectCandidates();
    void checkNextBatch();
    void sendBulkCheck(const QList<Candidate> &batch);
    void handleBulkCheck(QNetworkReply *reply, const QList<Candidate> &batch);
    bool retryLater(const QString &what, int status, const QByteArray &body,
                    const std::function<void()> &retry);
    void uploadNext();

    UploadState m_state;
    QString m_deviceId;
    bool m_includeVideos = true;
    QList<Candidate> m_candidates;    // not yet checked against the server
    QList<Candidate> m_toUpload;      // accepted by bulk-upload-check
    QPointer<QNetworkReply> m_reply;
    Immich::AssetUpload *m_upload = nullptr;
    int m_uploaded = 0;
    int m_duplicates = 0;
    int m_failed = 0;
    int m_retries = 0;                // consecutive transient failures
};

#endif // IMMICH_UPLOAD_SYNCER_H
