// SPDX-License-Identifier: BSD-3-Clause

import QtQuick 2.0
import Sailfish.Silica 1.0
import Immich.Gallery 1.0

Page {
    id: root

    property int accountId
    property string albumId
    property string title

    function jumpToIndex(index) {
        grid.positionViewAtIndex(index, GridView.Visible)
    }

    allowedOrientations: Orientation.All

    ImmichAssetModel {
        id: assetModel
        accountId: root.accountId
        albumId: root.albumId
    }

    SilicaGridView {
        id: grid

        readonly property int columns: Math.max(3, Math.floor(width / (Theme.itemSizeExtraLarge * 0.9)))

        anchors.fill: parent
        model: assetModel
        cellWidth: Math.floor(width / columns)
        cellHeight: cellWidth
        cacheBuffer: cellHeight * 4

        header: PageHeader {
            title: root.title
        }

        PullDownMenu {
            MenuItem {
                //% "Refresh"
                text: qsTrId("immich_gallery-me-refresh")
                onClicked: ImmichCache.triggerSync(root.accountId)
            }
        }

        ViewPlaceholder {
            enabled: grid.count === 0
            //% "No photos yet"
            text: qsTrId("immich_gallery-la-no_photos")
        }

        delegate: BackgroundItem {
            id: cell

            width: grid.cellWidth
            height: grid.cellHeight

            ImmichImageDownloader {
                id: thumb
                accountId: model.accountId
                assetId: model.assetId
            }

            Rectangle {
                anchors.fill: parent
                anchors.margins: 1
                color: Theme.rgba(Theme.highlightBackgroundColor, Theme.opacityFaint)

                Image {
                    anchors.fill: parent
                    source: thumb.imagePath
                    sourceSize.width: width
                    sourceSize.height: height
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    clip: true
                    opacity: cell.highlighted ? Theme.opacityHigh : 1.0
                }
            }

            Image {
                visible: !model.isImage
                anchors {
                    left: parent.left
                    bottom: parent.bottom
                    margins: Theme.paddingSmall
                }
                source: "image://theme/icon-s-video"
            }

            Label {
                visible: !model.isImage && model.duration > 0
                anchors {
                    right: parent.right
                    bottom: parent.bottom
                    margins: Theme.paddingSmall
                }
                text: Format.formatDuration(model.duration,
                                            model.duration >= 3600 ? Formatter.DurationLong
                                                                   : Formatter.DurationShort)
                font.pixelSize: Theme.fontSizeTiny
                color: "white"
            }

            onClicked: pageStack.animatorPush(Qt.resolvedUrl("ImmichFullscreenPage.qml"), {
                                                  "assetModel": assetModel,
                                                  "currentIndex": model.index
                                              })
        }

        VerticalScrollDecorator {}
    }
}
