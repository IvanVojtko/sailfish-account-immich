// SPDX-License-Identifier: BSD-3-Clause
//
// Edit the custom HTTP headers sent with every request to the Immich server,
// e.g. the service token of Cloudflare Access or another authenticating
// reverse proxy. Stored as "Name: Value" lines.

import QtQuick 2.0
import Sailfish.Silica 1.0
import Immich.Accounts 1.0

Dialog {
    id: root

    // In: the current headers. Out (after accept): the edited headers.
    property string headers

    function _load() {
        headerModel.clear()
        var lines = root.headers.split("\n")
        for (var i = 0; i < lines.length; ++i) {
            var line = lines[i].trim()
            if (line === "") {
                continue
            }
            var colon = line.indexOf(":")
            headerModel.append({
                "name": colon > 0 ? line.substring(0, colon).trim() : line,
                "value": colon > 0 ? line.substring(colon + 1).trim() : ""
            })
        }
        if (headerModel.count === 0) {
            _addRow()
        }
    }

    function _addRow() {
        headerModel.append({ "name": "", "value": "" })
    }

    function _isBlank(index) {
        var row = headerModel.get(index)
        return row.name.trim() === "" && row.value.trim() === ""
    }

    function _error(index) {
        return _isBlank(index) ? "" : validator.customHeaderError(headerModel.get(index).name,
                                                                  headerModel.get(index).value)
    }

    function _text() {
        var lines = []
        for (var i = 0; i < headerModel.count; ++i) {
            if (!_isBlank(i)) {
                var row = headerModel.get(i)
                lines.push(row.name.trim() + ": " + row.value.trim())
            }
        }
        return lines.join("\n")
    }

    // Bumped on every edit so that canAccept is re-evaluated: bindings do
    // not see changes inside a ListModel.
    property int _revision
    canAccept: {
        _revision
        for (var i = 0; i < headerModel.count; ++i) {
            if (_error(i) !== "") {
                return false
            }
        }
        return true
    }

    onAccepted: root.headers = _text()

    Component.onCompleted: _load()

    ImmichLogin { id: validator }

    ListModel { id: headerModel }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        PullDownMenu {
            MenuItem {
                //% "Add header"
                text: qsTrId("immich_accounts-me-add_header")
                onClicked: root._addRow()
            }
        }

        Column {
            id: column

            width: parent.width

            DialogHeader {
                //% "Custom headers"
                title: qsTrId("immich_accounts-he-custom_headers")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                wrapMode: Text.Wrap
                font.pixelSize: Theme.fontSizeSmall
                color: Theme.highlightColor
                //% "Headers sent with every request to the Immich server, for example the credentials of Cloudflare Access or another reverse proxy. They are not sent to the single sign-on page or for video playback."
                text: qsTrId("immich_accounts-la-custom_headers_info")
            }

            Item { width: 1; height: Theme.paddingLarge }

            Repeater {
                model: headerModel

                delegate: Column {
                    id: rowItem

                    readonly property string error: {
                        root._revision
                        return root._error(model.index)
                    }

                    width: column.width

                    Item {
                        width: parent.width
                        height: nameField.height

                        TextField {
                            id: nameField

                            width: parent.width - removeButton.width - Theme.horizontalPageMargin
                            text: model.name
                            //% "Header name"
                            label: qsTrId("immich_accounts-la-header_name")
                            placeholderText: "CF-Access-Client-Id"
                            inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhUrlCharactersOnly
                            errorHighlight: rowItem.error !== ""
                            onTextChanged: {
                                headerModel.setProperty(model.index, "name", text)
                                root._revision++
                            }
                            EnterKey.iconSource: "image://theme/icon-m-enter-next"
                            EnterKey.onClicked: valueField.focus = true
                        }

                        IconButton {
                            id: removeButton

                            anchors {
                                right: parent.right
                                rightMargin: Theme.horizontalPageMargin
                                top: parent.top
                            }
                            icon.source: "image://theme/icon-m-delete"
                            onClicked: {
                                headerModel.remove(model.index)
                                if (headerModel.count === 0) {
                                    root._addRow()
                                }
                                root._revision++
                            }
                        }
                    }

                    TextField {
                        id: valueField

                        width: parent.width
                        text: model.value
                        //% "Value"
                        label: qsTrId("immich_accounts-la-header_value")
                        placeholderText: label
                        inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase | Qt.ImhSensitiveData
                        onTextChanged: {
                            headerModel.setProperty(model.index, "value", text)
                            root._revision++
                        }
                        EnterKey.iconSource: "image://theme/icon-m-enter-close"
                        EnterKey.onClicked: root.focus = true
                    }

                    Label {
                        x: Theme.horizontalPageMargin
                        width: parent.width - 2 * x
                        visible: rowItem.error !== ""
                        text: rowItem.error
                        wrapMode: Text.Wrap
                        color: Theme.errorColor
                        font.pixelSize: Theme.fontSizeExtraSmall
                    }

                    Item { width: 1; height: Theme.paddingLarge }
                }
            }

            BackgroundItem {
                width: parent.width
                onClicked: root._addRow()

                Label {
                    x: Theme.horizontalPageMargin
                    width: parent.width - 2 * x
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTrId("immich_accounts-me-add_header")
                    color: parent.highlighted ? Theme.highlightColor : Theme.primaryColor
                }
            }
        }

        VerticalScrollDecorator {}
    }
}
