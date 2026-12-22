// SPDX-License-Identifier: BSD-3-Clause
//
// Sign in again to an existing account (e.g. after the session was revoked on
// the server). Stores the new session token / API key as the signon secret.

import QtQuick 2.0
import Sailfish.Silica 1.0
import Sailfish.Accounts 1.0
import com.jolla.settings.accounts 1.0
import Immich.Accounts 1.0

AccountCredentialsAgent {
    id: root

    readonly property var _serviceNames: ["immich-images", "immich-upload", "immich-sharing"]
    property Page _busyPage
    property bool _started

    canCancelUpdate: true

    function _start() {
        if (_started || account.status !== Account.Initialized
                || signInPage.status !== PageStatus.Active) {
            return
        }
        _started = true
        var config = account.configurationValues("immich-images")
        immichLogin.ignoreSslErrors = config["ignore_ssl_errors"] === true || config["ignore_ssl_errors"] === "true"
        immichLogin.customHeaders = config["custom_headers"] || ""
        immichLogin.discover(config["server_address"] || "")
    }

    function _showError(message) {
        if (_busyPage) {
            _busyPage.state = "info"
            _busyPage.infoDescription = _busyPage.accountUpdateErrorText
            _busyPage.infoExtraDescription = message
        }
        root.credentialsUpdateError(message)
    }

    function _storeCredentials() {
        _busyPage = busyComponent.createObject(root)
        pageStack.animatorPush(_busyPage)

        var storedUserId = account.configurationValues("immich-images")["user_id"] || ""
        if (storedUserId !== "" && storedUserId !== immichLogin.userId) {
            //% "You signed in as a different Immich user. Add a new account for that user instead."
            _showError(qsTrId("immich_accounts-la-different_user"))
            return
        }

        for (var i = 0; i < _serviceNames.length; ++i) {
            account.setConfigurationValue(_serviceNames[i], "auth_type", immichLogin.authType)
            account.setConfigurationValue(_serviceNames[i], "api_url", immichLogin.apiUrl)
            account.setConfigurationValue(_serviceNames[i], "ignore_ssl_errors", immichLogin.ignoreSslErrors)
        }

        var userName = account.defaultCredentialsUserName !== ""
                ? account.defaultCredentialsUserName : immichLogin.userEmail
        var params = account.signInParameters("immich-images", userName, immichLogin.accessToken)
        if (account.hasSignInCredentials("Jolla", "Jolla")) {
            account.updateSignInCredentials("Jolla", "Jolla", params)
        } else {
            var configValues = { "": account.configurationValues("") }
            for (var j = 0; j < _serviceNames.length; ++j) {
                configValues[_serviceNames[j]] = account.configurationValues(_serviceNames[j])
            }
            accountFactory.recreateAccountCredentials(account.identifier, "immich-images",
                                                      userName, immichLogin.accessToken, params,
                                                      "Jolla", "", "Jolla", configValues)
        }
    }

    function _done() {
        account.sync()
        root.credentialsUpdated(root.accountId)
        root.goToEndDestination()
    }

    ImmichLogin {
        id: immichLogin
    }

    Account {
        id: account

        identifier: root.accountId
        onStatusChanged: root._start()
        onSignInCredentialsUpdated: root._done()
        onSignInError: root._showError(message)
    }

    AccountFactory {
        id: accountFactory

        onSuccess: root._done()
        onError: root._showError(message)
    }

    Component {
        id: busyComponent

        AccountBusyPage {
            busyDescription: updatingAccountText
        }
    }

    initialPage: ImmichSignInPage {
        id: signInPage

        login: immichLogin
        presetEmail: account.defaultCredentialsUserName
        onStatusChanged: root._start()
        onSignedIn: root._storeCredentials()
    }
}
