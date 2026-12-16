/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Folders scanned by the camera upload, shared by the settings UI and the
 * immich-upload sync plugin.
 */

#ifndef IMMICH_FOLDERS_H
#define IMMICH_FOLDERS_H

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantMap>

namespace Immich {

// immich-upload service setting: JSON array of absolute folder paths.
// Missing means defaultUploadFolders(); an empty array means no folder.
extern const QString UploadFoldersKey;   // "upload_folders"

QStringList defaultUploadFolders();
QStringList uploadFolders(const QVariantMap &serviceSettings);
QString encodeUploadFolders(const QStringList &folders);

// Folders that are never uploaded, even when selected: hidden folders,
// private app data (e.g. the Nextcloud/OneDrive/Dropbox gallery caches in
// ~/.local/share/system/privileged) and Android app data.
bool isExcludedFolder(const QString &path);

// Absolute, cleaned, symlink-resolved path (empty if it does not exist).
QString canonicalFolder(const QString &path);

// Supported media files directly in the folder (subfolders not included).
QStringList mediaFilesInFolder(const QString &folder, bool includeVideos);

struct MediaFolder {
    QString path;
    int count = 0;
};

// Folders under the usual photo/video locations (internal storage, Android
// storage, memory cards) that directly contain media files.
QList<MediaFolder> findMediaFolders();

// Human readable location, e.g. "Pictures/ProCam" or "Android: DCIM/Camera".
QString folderDisplayName(const QString &path);

}

#endif // IMMICH_FOLDERS_H
