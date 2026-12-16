// SPDX-License-Identifier: BSD-3-Clause

import QtQuick 2.0
import Sailfish.Silica 1.0
import Immich.Accounts 1.0

Page {
    id: root

    property ImmichLogin login
    // Pre-filled when re-signing in to an existing account.
    property string presetEmail
    property bool emailReadOnly
    // Text of the page header; changed by the credentials update flow.
    //% "Sign in"
    property string headerTitle: qsTrId("immich_accounts-he-sign_in")

    property bool _discoveryFailed
    property string _discoveryError
    property Page _oauthPage

    signal signedIn()

    function _closeOAuthPage() {
        if (_oauthPage) {
            pageStack.pop(root, PageStackAction.Immediate)
            _oauthPage = null
        }
    }

    Connections {
        target: root.login
        onDiscovered: {
            root._discoveryFailed = false
            if (root.presetEmail !== "") {
                emailField.text = root.presetEmail
            }
        }
        onDiscoveryFailed: {
            root._discoveryFailed = true
            root._discoveryError = errorString
        }
        onOauthUrlReady: {
            if (root.status === PageStatus.Active) {
                root._oauthPage = pageStack.push(Qt.resolvedUrl("ImmichOAuthPage.qml"),
                                                 { "login": root.login, "authorizeUrl": url })
            }
        }
        onLoggedIn: {
            root._closeOAuthPage()
            passwordField.text = ""
            apiKeyField.text = ""
            root.signedIn()
        }
        onLoginFailed: root._closeOAuthPage()
    }

    SilicaFlickable {
        anchors.fill: parent
        contentHeight: column.height + Theme.paddingLarge

        PullDownMenu {
            visible: root._discoveryFailed
            MenuItem {
                //% "Try again"
                text: qsTrId("immich_accounts-me-try_again")
                onClicked: root.login.discover(root.login.serverUrl)
            }
        }

        ViewPlaceholder {
            enabled: root._discoveryFailed
            //% "Cannot connect to server"
            text: qsTrId("immich_accounts-la-cannot_connect")
            hintText: root._discoveryError
        }

        BusyLabel {
            running: root.login.busy && !root.login.serverReady && !root._discoveryFailed
            //% "Connecting to server"
            text: qsTrId("immich_accounts-la-connecting")
        }

        Column {
            id: column

            width: parent.width
            visible: root.login.serverReady
            opacity: visible ? 1.0 : 0.0
            Behavior on opacity { FadeAnimator {} }

            PageHeader {
                title: root.headerTitle
                description: root.login.serverUrl
                             + (root.login.serverVersion !== "" ? " (v" + root.login.serverVersion + ")" : "")
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: text !== ""
                text: root.login.loginPageMessage
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
                color: Theme.secondaryHighlightColor
                font.pixelSize: Theme.fontSizeSmall
            }

            Label {
                x: Theme.horizontalPageMargin
                width: parent.width - 2 * x
                visible: text !== "" && !root.login.busy
                text: root.login.errorString
                wrapMode: Text.Wrap
                color: Theme.errorColor
            }

            Item { width: 1; height: Theme.paddingLarge }

            // ------------------------------------------------ SSO
            Column {
                width: parent.width
                visible: root.login.oauthEnabled
                spacing: Theme.paddingMedium

                Button {
                    anchors.horizontalCenter: parent.horizontalCenter
                    preferredWidth: Theme.buttonWidthLarge
                    enabled: !root.login.busy
                    text: root.login.oauthButtonText !== ""
                          ? root.login.oauthButtonText
                            //% "Sign in with SSO"
                          : qsTrId("immich_accounts-bt-sign_in_sso")
                    onClicked: root.login.startOAuth()
                }

                Label {
                    x: Theme.horizontalPageMargin
                    width: parent.width - 2 * x
                    //: %1 is the OAuth redirect URI, e.g. https://photos.example.com/auth/login
                    //% "Sign-in uses the redirect URI of the Immich web app, %1. Your identity provider must allow it."
                    text: qsTrId("immich_accounts-la-sso_redirect_hint").arg(root.login.oauthRedirectUri)
                    wrapMode: Text.Wrap
                    color: Theme.secondaryColor
                    font.pixelSize: Theme.fontSizeExtraSmall
                }
            }

            SectionHeader {
                visible: root.login.oauthEnabled && root.login.passwordLoginEnabled
                //% "Or with email and password"
                text: qsTrId("immich_accounts-la-or_email_password")
            }

            // ------------------------------------------------ password
            Column {
                width: parent.width
                visible: root.login.passwordLoginEnabled

                TextField {
                    id: emailField

                    width: parent.width
                    readOnly: root.emailReadOnly
                    //% "Email"
                    label: qsTrId("immich_accounts-la-email")
                    inputMethodHints: Qt.ImhEmailCharactersOnly | Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                    EnterKey.enabled: text.length > 0
                    EnterKey.iconSource: "image://theme/icon-m-enter-next"
                    EnterKey.onClicked: passwordField.focus = true
                }

                PasswordField {
                    id: passwordField

                    width: parent.width
                    EnterKey.enabled: signInButton.enabled
                    EnterKey.iconSource: "image://theme/icon-m-enter-accept"
                    EnterKey.onClicked: signInButton.clicked(null)
                }

                Button {
                    id: signInButton

                    anchors.horizontalCenter: parent.horizontalCenter
                    preferredWidth: Theme.buttonWidthLarge
                    enabled: !root.login.busy && emailField.text.length > 0 && passwordField.text.length > 0
                    //% "Sign in"
                    text: qsTrId("immich_accounts-bt-sign_in")
                    onClicked: {
                        root.focus = true
                        root.login.loginWithPassword(emailField.text, passwordField.text)
                    }
                }
            }

            // ------------------------------------------------ API key
            Item { width: 1; height: Theme.paddingLarge }

            TextSwitch {
                id: apiKeySwitch
                //% "Use an API key instead"
                text: qsTrId("immich_accounts-la-use_api_key")
                //% "Create a key in Immich under Account Settings > API Keys. It needs at least the asset, album, timeline and user read permissions, and asset.upload for uploads."
                description: qsTrId("immich_accounts-la-use_api_key_description")
            }

            Column {
                width: parent.width
                visible: apiKeySwitch.checked

                PasswordField {
                    id: apiKeyField

                    width: parent.width
                    //% "API key"
                    label: qsTrId("immich_accounts-la-api_key")
                    placeholderText: label
                    EnterKey.enabled: apiKeyButton.enabled
                    EnterKey.iconSource: "image://theme/icon-m-enter-accept"
                    EnterKey.onClicked: apiKeyButton.clicked(null)
                }

                Button {
                    id: apiKeyButton

                    anchors.horizontalCenter: parent.horizontalCenter
                    preferredWidth: Theme.buttonWidthLarge
                    enabled: !root.login.busy && apiKeyField.text.length > 0
                    //% "Use API key"
                    text: qsTrId("immich_accounts-bt-use_api_key")
                    onClicked: {
                        root.focus = true
                        root.login.loginWithApiKey(apiKeyField.text)
                    }
                }
            }

            Item { width: 1; height: Theme.paddingLarge }

            BusyIndicator {
                anchors.horizontalCenter: parent.horizontalCenter
                size: BusyIndicatorSize.Medium
                running: root.login.busy && root.login.serverReady
                visible: running
            }
        }

        VerticalScrollDecorator {}
    }
}
