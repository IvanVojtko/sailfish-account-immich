// SPDX-License-Identifier: BSD-3-Clause
//
// Choose the folders the camera upload takes photos and videos from.

import QtQuick 2.0
import Sailfish.Silica 1.0
import Sailfish.Pickers 1.0
import Immich.Accounts 1.0

Page {
    id: root

    property ImmichUploadFolderModel folderModel
    property string _error

    function _countText(count) {
        //% "1 photo or video"
        return count === 1 ? qsTrId("immich_accounts-la-one_file")
                             //% "%1 photos and videos"
                           : qsTrId("immich_accounts-la-file_count").arg(count)
    }

    SilicaListView {
        id: view

        anchors.fill: parent
        model: root.folderModel

        header: Column {
            width: view.width

            PageHeader {
                //% "Upload folders"
                title: qsTrId("immich_accounts-he-upload_folders")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.highlightColor
                //% "JPEG and HEIC photos and videos directly in the selected folders are uploaded, not those in their subfolders. RAW files, hidden folders and app data, such as photos synced from Nextcloud, are never uploaded."
                text: qsTrId("immich_accounts-la-upload_folders_info")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: root._error !== ""
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.errorColor
                text: root._error
            }

            Item { width: 1; height: Theme.paddingLarge }
        }

        PullDownMenu {
            MenuItem {
                //% "Add folder"
                text: qsTrId("immich_accounts-me-add_folder")
                onClicked: pageStack.animatorPush(folderPickerComponent)
            }
        }

        delegate: TextSwitch {
            checked: model.selected
            automaticCheck: false
            text: model.displayName
            description: !model.exists
                         //% "Not found"
                         ? qsTrId("immich_accounts-la-folder_not_found")
                         : model.immichDownloads
                           //: %1 is the number of files
                           //% "%1 · photos downloaded by the Immich app"
                           ? qsTrId("immich_accounts-la-immich_downloads").arg(root._countText(model.count))
                           : root._countText(model.count)
            onClicked: root.folderModel.setSelected(model.index, !checked)
        }

        ViewPlaceholder {
            enabled: view.count === 0
            //% "No photo folders found"
            text: qsTrId("immich_accounts-la-no_folders")
            //% "Pull down to add a folder"
            hintText: qsTrId("immich_accounts-la-pull_to_add_folder")
        }

        VerticalScrollDecorator {}
    }

    Component {
        id: folderPickerComponent

        FolderPickerPage {
            //% "Upload from"
            dialogTitle: qsTrId("immich_accounts-he-upload_from")
            onSelectedPathChanged: {
                if (selectedPath !== "") {
                    root._error = root.folderModel.addFolder(selectedPath)
                }
            }
        }
    }
}
