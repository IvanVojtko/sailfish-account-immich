// SPDX-License-Identifier: BSD-3-Clause
//
// Account creation flow:
//   ImmichServerDialog -> ImmichSignInPage (password | OAuth web view | API key)
//   -> AccountBusyPage (create account) -> settings dialog -> endDestination

import QtQuick 2.0
import Sailfish.Silica 1.0
import Sailfish.Accounts 1.0
import com.jolla.settings.accounts 1.0
import Immich.Accounts 1.0

AccountCreationAgent {
    id: root

    readonly property var _serviceNames: ["immich-images", "immich-upload", "immich-sharing"]
    // Camera upload sends personal data off the device: only on explicit opt-in.
    readonly property var _defaultEnabledServices: ["immich-images", "immich-sharing"]

    property Page _busyPage
    property Page _settingsDialog
    property int _newAccountId
    property bool _settingsShown

    initialPage: ImmichServerDialog {
        id: serverDialog
        login: immichLogin
        acceptDestination: signInPage
    }

    ImmichLogin {
        id: immichLogin
    }

    property Page _signInPage: ImmichSignInPage {
        id: signInPage
        login: immichLogin
        onSignedIn: root._createAccount()
    }

    AccountFactory {
        id: accountFactory

        onError: {
            console.warn("Immich: account creation failed:", message)
            root._showError(message)
        }
        onSuccess: {
            root._newAccountId = newAccountId
            newAccount.identifier = newAccountId
        }
    }

    Account {
        id: newAccount

        property bool _configured
        property bool _finished

        function _finish() {
            if (!_finished) {
                _finished = true
                saveTimeout.stop()
                root._showSettings(identifier)
            }
        }

        // After sync() the status is normally Synced, but msyncd writes its
        // sync profile ids into a new account at the same time; the external
        // change makes the Account reload and report Initialized instead.
        // Like the stock account plugins, treat both as "done".
        onStatusChanged: {
            console.warn("Immich: new account", identifier, "status", status)
            if (status === Account.Initialized || status === Account.Synced) {
                if (!_configured) {
                    _configured = true
                    setConfigurationValue("", "immich_user_key", immichLogin.accountUserKey)
                    setConfigurationValue("", "immich_device_id", immichLogin.generateDeviceId())
                    setConfigurationValue("", "default_credentials_username", immichLogin.userEmail)
                    for (var i = 0; i < root._serviceNames.length; ++i) {
                        var name = root._serviceNames[i]
                        if (root._defaultEnabledServices.indexOf(name) >= 0) {
                            enableWithService(name)
                        } else {
                            disableWithService(name)
                        }
                    }
                    saveTimeout.start()
                    sync()
                } else {
                    _finish()
                }
            } else if (status === Account.Error) {
                console.warn("Immich: failed to configure new account:", errorMessage)
                saveTimeout.stop()
                _configured = false   // a retry must configure the next account
                _finished = false
                remove()
                root._showError(errorMessage)
            }
        }
    }

    // Never leave the user on the busy page: the settings dialog saves the
    // account again anyway.
    Timer {
        id: saveTimeout

        interval: 8000
        onTriggered: {
            console.warn("Immich: no save confirmation for the new account, continuing")
            newAccount._finish()
        }
    }

    function _serviceConfig() {
        var config = {}
        for (var i = 0; i < _serviceNames.length; ++i) {
            config[_serviceNames[i]] = {
                "server_address": immichLogin.serverUrl,
                "api_url": immichLogin.apiUrl,
                "auth_type": immichLogin.authType,
                "user_id": immichLogin.userId,
                "ignore_ssl_errors": immichLogin.ignoreSslErrors,
                "custom_headers": immichLogin.customHeaders
            }
        }
        return config
    }

    function _createAccount() {
        _busyPage = busyComponent.createObject(root)
        pageStack.animatorPush(_busyPage)

        if (accountFactory.findAccount("immich", "", "immich_user_key", immichLogin.accountUserKey) !== 0) {
            //% "This Immich account has already been added."
            _showError(qsTrId("immich_accounts-la-duplicate_account"))
            return
        }

        var userName = immichLogin.userEmail !== "" ? immichLogin.userEmail : immichLogin.userId
        accountFactory.createAccount("immich",
                                     "immich-images",
                                     userName,
                                     immichLogin.accessToken,   // stored as the signon secret
                                     userName,                  // display name
                                     _serviceConfig(),
                                     "Jolla",                   // applicationName
                                     "",                        // symmetricKey
                                     "Jolla")                   // credentialsName
    }

    function _showError(message) {
        if (_busyPage) {
            _busyPage.state = "info"
            _busyPage.infoExtraDescription = message
        }
        root.accountCreationError(message)
    }

    function _showSettings(accountId) {
        root.accountCreated(accountId)
        _settingsDialog = settingsComponent.createObject(root, {"accountId": accountId})
        _replaceBusyPage()
    }

    // Account creation can finish while the busy page is still being pushed.
    // A replace issued during that transition hits the page below, and the
    // busy page then lands on top of the settings dialog. So wait until the
    // busy page is really the active page.
    function _replaceBusyPage() {
        if (!_settingsDialog || _settingsShown) {
            return  // nothing pending, or already shown
        }
        if (_busyPage && (_busyPage.status !== PageStatus.Active || pageStack.busy)) {
            return  // retried from the Connections below
        }
        _settingsShown = true
        pageStack.animatorReplace(_settingsDialog)
    }

    Connections {
        target: root._busyPage
        onStatusChanged: root._replaceBusyPage()
    }

    Connections {
        target: pageStack
        onBusyChanged: root._replaceBusyPage()
    }

    Component {
        id: busyComponent

        AccountBusyPage {
            //% "Creating account"
            busyDescription: qsTrId("immich_accounts-la-creating_account")
        }
    }

    Component {
        id: settingsComponent

        Dialog {
            property alias accountId: settingsDisplay.accountId

            acceptDestination: root.endDestination
            acceptDestinationAction: root.endDestinationAction
            acceptDestinationProperties: root.endDestinationProperties
            acceptDestinationReplaceTarget: root.endDestinationReplaceTarget
            backNavigation: false

            onAccepted: {
                root.delayDeletion = true
                settingsDisplay.saveAccountAndSync()
            }

            SilicaFlickable {
                anchors.fill: parent
                contentHeight: header.height + settingsDisplay.height + Theme.paddingLarge

                DialogHeader {
                    id: header
                }

                ImmichSettingsDisplay {
                    id: settingsDisplay

                    anchors.top: header.bottom
                    accountManager: root.accountManager
                    accountProvider: root.accountProvider
                    autoEnableAccount: true

                    onAccountSaveCompleted: root.delayDeletion = false
                }

                VerticalScrollDecorator {}
            }
        }
    }
}
