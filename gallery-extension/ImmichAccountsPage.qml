// SPDX-License-Identifier: BSD-3-Clause

import QtQuick 2.0
import Sailfish.Silica 1.0
import com.jolla.gallery 1.0
import Immich.Gallery 1.0

MediaSourcePage {
    id: root

    SilicaListView {
        anchors.fill: parent
        model: root.model

        header: PageHeader {
            title: root.title
        }

        delegate: BackgroundItem {
            width: parent.width
            height: Theme.itemSizeLarge

            Image {
                id: icon
                x: Theme.horizontalPageMargin
                anchors.verticalCenter: parent.verticalCenter
                source: "image://theme/graphic-m-service-immich"
            }

            Column {
                anchors {
                    left: icon.right
                    leftMargin: Theme.paddingLarge
                    right: parent.right
                    rightMargin: Theme.horizontalPageMargin
                    verticalCenter: parent.verticalCenter
                }

                Label {
                    width: parent.width
                    text: model.displayName
                    truncationMode: TruncationMode.Fade
                    color: highlighted ? Theme.highlightColor : Theme.primaryColor
                }
                Label {
                    text: model.count
                    font.pixelSize: Theme.fontSizeSmall
                    color: highlighted ? Theme.secondaryHighlightColor : Theme.secondaryColor
                }
            }

            onClicked: pageStack.animatorPush(Qt.resolvedUrl("ImmichAlbumsPage.qml"), {
                                                  "title": model.displayName,
                                                  "accountId": model.accountId
                                              })
        }

        VerticalScrollDecorator {}
    }
}
