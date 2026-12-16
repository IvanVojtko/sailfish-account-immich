// SPDX-License-Identifier: BSD-3-Clause

import QtQuick 2.0
import Sailfish.Silica 1.0
import com.jolla.gallery 1.0
import Immich.Gallery 1.0

MediaSourcePage {
    id: root

    // Set when pushed from ImmichAccountsPage; otherwise taken from the
    // album model Gallery passes in.
    property int accountId: model && model.accountId !== undefined ? model.accountId : 0

    ImmichAlbumModel {
        id: albumModel
        accountId: root.accountId
    }

    SilicaListView {
        id: view

        anchors.fill: parent
        model: albumModel
        cacheBuffer: Screen.height

        header: PageHeader {
            //% "Immich"
            title: root.title !== "" ? root.title : qsTrId("immich_gallery-la-immich")
        }

        PullDownMenu {
            MenuItem {
                //% "Refresh"
                text: qsTrId("immich_gallery-me-refresh")
                onClicked: ImmichCache.triggerSync(root.accountId)
            }
        }

        ViewPlaceholder {
            enabled: view.count === 0
            //% "No photos yet"
            text: qsTrId("immich_gallery-la-no_photos")
            //% "Pull down to synchronise with the server"
            hintText: qsTrId("immich_gallery-la-pull_to_sync")
        }

        delegate: BackgroundItem {
            id: albumItem

            width: view.width
            height: Theme.itemSizeExtraLarge

            ImmichImageDownloader {
                id: cover
                accountId: model.accountId
                assetId: model.thumbnailAssetId
            }

            Rectangle {
                id: thumbnail
                width: Theme.itemSizeExtraLarge
                height: width
                color: Theme.rgba(Theme.highlightBackgroundColor, Theme.opacityFaint)

                Image {
                    anchors.fill: parent
                    source: cover.imagePath
                    sourceSize.width: width
                    sourceSize.height: height
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    clip: true
                    opacity: albumItem.highlighted ? Theme.opacityHigh : 1.0
                }
            }

            Column {
                anchors {
                    left: thumbnail.right
                    leftMargin: Theme.paddingLarge
                    right: parent.right
                    rightMargin: Theme.horizontalPageMargin
                    verticalCenter: parent.verticalCenter
                }

                Label {
                    width: parent.width
                    text: model.isLibrary
                          //% "All photos"
                          ? qsTrId("immich_gallery-la-all_photos")
                          : model.name
                    truncationMode: TruncationMode.Fade
                    color: albumItem.highlighted ? Theme.highlightColor : Theme.primaryColor
                }
                Label {
                    text: model.shared
                          //: %1 is the number of photos in a shared album
                          //% "%1 · shared"
                          ? qsTrId("immich_gallery-la-count_shared").arg(model.count)
                          : model.count
                    font.pixelSize: Theme.fontSizeSmall
                    color: albumItem.highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                }
            }

            onClicked: pageStack.animatorPush(Qt.resolvedUrl("ImmichPhotoGridPage.qml"), {
                                                  "accountId": model.accountId,
                                                  "albumId": model.albumId,
                                                  "title": model.isLibrary
                                                           ? qsTrId("immich_gallery-la-all_photos")
                                                           : model.name
                                              })
        }

        VerticalScrollDecorator {}
    }
}
