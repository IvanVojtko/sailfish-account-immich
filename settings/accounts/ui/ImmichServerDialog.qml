// SPDX-License-Identifier: BSD-3-Clause

import QtQuick 2.0
import Sailfish.Silica 1.0
import Immich.Accounts 1.0

Dialog {
    id: root

    property ImmichLogin login
    property alias serverAddress: addressField.text
    property alias ignoreSslErrors: sslSwitch.checked
    property string customHeaders

    canAccept: login && login.normalizeServerAddress(addressField.text) !== ""

    onAccepted: {
        login.ignoreSslErrors = sslSwitch.checked
        login.customHeaders = root.customHeaders
        login.discover(addressField.text)
    }

    function _headerSummary(headers) {
        var count = headers.split("\n").filter(function(line) { return line.trim() !== "" }).length
        return count === 0
                 //% "None"
               ? qsTrId("immich_accounts-la-no_custom_headers")
               : count === 1
                 //% "1 header"
                 ? qsTrId("immich_accounts-la-one_custom_header")
                   //% "%1 headers"
                 : qsTrId("immich_accounts-la-custom_header_count").arg(count)
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        Column {
            id: column
            width: parent.width

            DialogHeader {
                //% "Next"
                acceptText: qsTrId("immich_accounts-he-next")
            }

            Row {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                spacing: Theme.paddingLarge

                Image {
                    id: providerIcon
                    source: "image://theme/graphic-service-immich"
                    width: Theme.iconSizeLarge
                    height: width
                    sourceSize.width: width
                    sourceSize.height: height
                }

                Label {
                    width: parent.width - providerIcon.width - parent.spacing
                    anchors.verticalCenter: parent.verticalCenter
                    //% "Sign in to your Immich server to browse your photos in Gallery and upload photos and videos from this device."
                    text: qsTrId("immich_accounts-la-intro")
                    wrapMode: Text.Wrap
                    color: Theme.highlightColor
                    font.pixelSize: Theme.fontSizeSmall
                }
            }

            Item { width: 1; height: Theme.paddingLarge }

            TextField {
                id: addressField

                width: parent.width
                focus: true
                //% "Server address"
                label: qsTrId("immich_accounts-la-server_address")
                placeholderText: "https://photos.example.org"
                inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                EnterKey.enabled: root.canAccept
                EnterKey.iconSource: "image://theme/icon-m-enter-accept"
                EnterKey.onClicked: root.accept()
            }

            TextSwitch {
                id: sslSwitch
                //% "Ignore SSL errors"
                text: qsTrId("immich_accounts-la-ignore_ssl_errors")
                //% "Only use this for a server with a self-signed certificate on a network you trust."
                description: qsTrId("immich_accounts-la-ignore_ssl_errors_description")
            }

            ValueButton {
                //% "Custom headers"
                label: qsTrId("immich_accounts-la-custom_headers")
                value: root._headerSummary(root.customHeaders)
                //% "Only needed if a proxy in front of the server requires them"
                description: qsTrId("immich_accounts-la-custom_headers_description")
                onClicked: {
                    var dialog = pageStack.push(Qt.resolvedUrl("ImmichCustomHeadersDialog.qml"),
                                                { "headers": root.customHeaders })
                    dialog.accepted.connect(function() { root.customHeaders = dialog.headers })
                }
            }
        }

        VerticalScrollDecorator {}
    }
}
