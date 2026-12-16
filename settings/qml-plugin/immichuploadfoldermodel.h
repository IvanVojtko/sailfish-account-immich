/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef IMMICH_UPLOAD_FOLDER_MODEL_H
#define IMMICH_UPLOAD_FOLDER_MODEL_H

#include <QAbstractListModel>
#include <QStringList>
#include <QVector>

// Folders the camera upload can use: the media folders found on the device
// plus any selected folder, each with its selection state.
class ImmichUploadFolderModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(QString selection READ selection NOTIFY selectionChanged)
    Q_PROPERTY(int selectedCount READ selectedCount NOTIFY selectionChanged)

public:
    enum Roles {
        PathRole = Qt::UserRole + 1,
        DisplayNameRole,
        CountRole,
        SelectedRole,
        ExistsRole,
        ImmichDownloadsRole
    };

    explicit ImmichUploadFolderModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // selection: the stored "upload_folders" value (empty: defaults).
    Q_INVOKABLE void load(const QString &selection);
    Q_INVOKABLE void setSelected(int row, bool selected);
    // Returns an error message, or an empty string when the folder was added.
    Q_INVOKABLE QString addFolder(const QString &path);

    QString selection() const;
    int selectedCount() const;

Q_SIGNALS:
    void countChanged();
    void selectionChanged();

private:
    struct Row {
        QString path;
        QString displayName;
        int count = 0;
        bool selected = false;
        bool exists = true;
    };
    int indexOf(const QString &path) const;
    Row makeRow(const QString &path, int count, bool exists) const;
    void sortRows();

    QVector<Row> m_rows;
};

#endif // IMMICH_UPLOAD_FOLDER_MODEL_H
