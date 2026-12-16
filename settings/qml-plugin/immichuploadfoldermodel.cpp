/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "immichuploadfoldermodel.h"
#include "immichfolders.h"

#include <QDir>
#include <QVariantMap>

#include <algorithm>

ImmichUploadFolderModel::ImmichUploadFolderModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int ImmichUploadFolderModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows.size();
}

QVariant ImmichUploadFolderModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_rows.size()) {
        return QVariant();
    }
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case PathRole: return row.path;
    case DisplayNameRole: return row.displayName;
    case CountRole: return row.count;
    case SelectedRole: return row.selected;
    case ExistsRole: return row.exists;
    case ImmichDownloadsRole:
        // Where the Immich Android app saves downloaded photos.
        return row.path.endsWith(QLatin1String("/DCIM/Immich"));
    }
    return QVariant();
}

QHash<int, QByteArray> ImmichUploadFolderModel::roleNames() const
{
    return {
        { PathRole, "path" },
        { DisplayNameRole, "displayName" },
        { CountRole, "count" },
        { SelectedRole, "selected" },
        { ExistsRole, "exists" },
        { ImmichDownloadsRole, "immichDownloads" }
    };
}

ImmichUploadFolderModel::Row ImmichUploadFolderModel::makeRow(const QString &path, int count, bool exists) const
{
    Row row;
    row.path = path;
    row.displayName = Immich::folderDisplayName(path);
    row.count = count;
    row.exists = exists;
    return row;
}

int ImmichUploadFolderModel::indexOf(const QString &path) const
{
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows.at(i).path == path) {
            return i;
        }
    }
    return -1;
}

void ImmichUploadFolderModel::sortRows()
{
    // Selected first, then by location.
    std::stable_sort(m_rows.begin(), m_rows.end(), [](const Row &a, const Row &b) {
        if (a.selected != b.selected) {
            return a.selected;
        }
        return a.displayName.localeAwareCompare(b.displayName) < 0;
    });
}

void ImmichUploadFolderModel::load(const QString &selection)
{
    QVariantMap settings;
    if (!selection.isEmpty()) {
        settings.insert(Immich::UploadFoldersKey, selection);
    }
    const QStringList selected = Immich::uploadFolders(settings);

    QVector<Row> rows;
    for (const Immich::MediaFolder &folder : Immich::findMediaFolders()) {
        rows.append(makeRow(folder.path, folder.count, true));
    }
    m_rows = rows;
    for (const QString &path : selected) {
        const QString canonical = Immich::canonicalFolder(path);
        const QString key = canonical.isEmpty() ? QDir::cleanPath(path) : canonical;
        int i = indexOf(key);
        if (i < 0) {
            // Selected but empty, missing (e.g. memory card removed) or outside
            // the scanned locations: keep it so it stays selected.
            m_rows.append(makeRow(key, canonical.isEmpty() ? 0
                                       : Immich::mediaFilesInFolder(canonical, true).size(),
                                  !canonical.isEmpty()));
            i = m_rows.size() - 1;
        }
        m_rows[i].selected = true;
    }

    beginResetModel();
    sortRows();
    endResetModel();
    emit countChanged();
    emit selectionChanged();
}

void ImmichUploadFolderModel::setSelected(int row, bool selected)
{
    if (row < 0 || row >= m_rows.size() || m_rows.at(row).selected == selected) {
        return;
    }
    m_rows[row].selected = selected;
    const QModelIndex idx = index(row, 0);
    emit dataChanged(idx, idx, QVector<int>() << SelectedRole);
    emit selectionChanged();
}

QString ImmichUploadFolderModel::addFolder(const QString &path)
{
    const QString canonical = Immich::canonicalFolder(path);
    if (canonical.isEmpty()) {
        //% "The folder does not exist."
        return qtTrId("immich_accounts-la-folder_missing");
    }
    if (Immich::isExcludedFolder(canonical)) {
        //% "This folder contains private app data and cannot be uploaded."
        return qtTrId("immich_accounts-la-folder_excluded");
    }
    const int existing = indexOf(canonical);
    if (existing >= 0) {
        setSelected(existing, true);
        return QString();
    }
    beginInsertRows(QModelIndex(), m_rows.size(), m_rows.size());
    Row row = makeRow(canonical, Immich::mediaFilesInFolder(canonical, true).size(), true);
    row.selected = true;
    m_rows.append(row);
    endInsertRows();
    emit countChanged();
    emit selectionChanged();
    return QString();
}

QString ImmichUploadFolderModel::selection() const
{
    QStringList folders;
    for (const Row &row : m_rows) {
        if (row.selected) {
            folders.append(row.path);
        }
    }
    return Immich::encodeUploadFolders(folders);
}

int ImmichUploadFolderModel::selectedCount() const
{
    int count = 0;
    for (const Row &row : m_rows) {
        count += row.selected ? 1 : 0;
    }
    return count;
}
