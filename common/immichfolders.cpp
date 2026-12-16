/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "immichfolders.h"
#include "immichupload.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <QStandardPaths>

namespace Immich {

const QString UploadFoldersKey = QStringLiteral("upload_folders");

namespace {

const int MaxScanDepth = 3;

QString home()
{
    return QDir::homePath();
}

QString androidStorage()
{
    return home() + QStringLiteral("/android_storage");
}

QString removableMediaRoot()
{
    return QStringLiteral("/run/media/") + QDir::home().dirName();
}

bool isUnder(const QString &path, const QString &root)
{
    return path == root || path.startsWith(root + QLatin1Char('/'));
}

void scan(const QString &dir, int depth, QList<MediaFolder> *result, QSet<QString> *seen)
{
    const QString canonical = canonicalFolder(dir);
    if (canonical.isEmpty() || seen->contains(canonical) || isExcludedFolder(canonical)) {
        return;
    }
    seen->insert(canonical);

    const int count = mediaFilesInFolder(canonical, true).size();
    if (count > 0) {
        MediaFolder folder;
        folder.path = canonical;
        folder.count = count;
        result->append(folder);
    }
    if (depth >= MaxScanDepth) {
        return;
    }
    const QStringList subdirs = QDir(canonical).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &name : subdirs) {
        scan(canonical + QLatin1Char('/') + name, depth + 1, result, seen);
    }
}

}

QStringList defaultUploadFolders()
{
    return QStringList()
            << QStandardPaths::writableLocation(QStandardPaths::PicturesLocation) + QStringLiteral("/Camera")
            << QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + QStringLiteral("/Camera");
}

QStringList uploadFolders(const QVariantMap &serviceSettings)
{
    const QVariant value = serviceSettings.value(UploadFoldersKey);
    if (!value.isValid() || value.toString().isEmpty()) {
        return defaultUploadFolders();
    }
    const QJsonDocument doc = QJsonDocument::fromJson(value.toString().toUtf8());
    if (!doc.isArray()) {
        return defaultUploadFolders();
    }
    QStringList folders;
    for (const QJsonValue &item : doc.array()) {
        const QString path = item.toString();
        if (!path.isEmpty() && !folders.contains(path)) {
            folders.append(path);
        }
    }
    return folders;
}

QString encodeUploadFolders(const QStringList &folders)
{
    return QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(folders)).toJson(QJsonDocument::Compact));
}

QString canonicalFolder(const QString &path)
{
    const QFileInfo info(path);
    if (!info.isDir()) {
        return QString();
    }
    const QString canonical = info.canonicalFilePath();
    return canonical.isEmpty() ? QDir::cleanPath(info.absoluteFilePath()) : canonical;
}

bool isExcludedFolder(const QString &path)
{
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty() || !clean.startsWith(QLatin1Char('/'))) {
        return true;
    }
    for (const QString &part : clean.split(QLatin1Char('/'), QString::SkipEmptyParts)) {
        if (part.startsWith(QLatin1Char('.'))) {
            return true;   // ~/.local (privileged caches), .thumbnails, .recording, ...
        }
    }
    const QString privileged = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
            + QStringLiteral("/system/privileged");
    return isUnder(clean, privileged)
            || isUnder(clean, androidStorage() + QStringLiteral("/Android"))   // app data, e.g. Nextcloud client
            || isUnder(clean, home() + QStringLiteral("/.cache"));
}

QStringList mediaFilesInFolder(const QString &folder, bool includeVideos)
{
    QStringList files;
    if (isExcludedFolder(folder)) {
        return files;
    }
    const QFileInfoList entries = QDir(folder).entryInfoList(QDir::Files | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &entry : entries) {
        if (!entry.fileName().startsWith(QLatin1Char('.'))
                && isSupportedMediaFile(entry.absoluteFilePath(), includeVideos)) {
            files.append(entry.absoluteFilePath());
        }
    }
    return files;
}

QList<MediaFolder> findMediaFolders()
{
    QStringList roots;
    roots << QStandardPaths::writableLocation(QStandardPaths::PicturesLocation)
          << QStandardPaths::writableLocation(QStandardPaths::MoviesLocation)
          << androidStorage() + QStringLiteral("/DCIM")
          << androidStorage() + QStringLiteral("/Pictures")
          << androidStorage() + QStringLiteral("/Movies");
    const QStringList cards = QDir(removableMediaRoot()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &card : cards) {
        const QString base = removableMediaRoot() + QLatin1Char('/') + card;
        roots << base + QStringLiteral("/DCIM") << base + QStringLiteral("/Pictures")
              << base + QStringLiteral("/Videos") << base + QStringLiteral("/Movies");
    }

    QList<MediaFolder> result;
    QSet<QString> seen;
    for (const QString &root : roots) {
        scan(root, 0, &result, &seen);
    }
    return result;
}

QString folderDisplayName(const QString &path)
{
    const QString clean = QDir::cleanPath(path);
    const QString android = androidStorage();
    if (isUnder(clean, android)) {
        //: Prefix of folders in the Android app support storage
        return QStringLiteral("Android: ") + clean.mid(android.size() + 1);
    }
    const QString media = removableMediaRoot();
    if (isUnder(clean, media)) {
        return clean.mid(media.size() + 1);   // "<card label>/DCIM/Camera"
    }
    if (isUnder(clean, home()) && clean != home()) {
        return clean.mid(home().size() + 1);
    }
    return clean;
}

}
