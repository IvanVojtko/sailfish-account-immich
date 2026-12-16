// SPDX-License-Identifier: BSD-3-Clause
//
// Shows the identity provider's sign-in page and catches the navigation to the
// OAuth redirect URI (the server's web callback, <server>/auth/login, by
// default). The page is stopped before the Immich web app loads, and the
// callback URL is handed to the Immich server, which exchanges the code.
//
// A custom scheme such as app.immich:/// does not work here: Gecko silently
// drops script-initiated navigations to unknown schemes, so the WebView never
// reports the callback and the IdP page just keeps "loading".

import QtQuick 2.0
import Sailfish.Silica 1.0
import Sailfish.WebView 1.0
import Immich.Accounts 1.0

Page {
    id: root

    property ImmichLogin login
    property string authorizeUrl
    property bool _callbackHandled

    function _check(url) {
        if (_callbackHandled) {
            return
        }
        var callback = login.extractOAuthCallback(String(url))
        if (callback !== "") {
            _callbackHandled = true
            webView.stop()
            login.finishOAuth(callback)
        }
    }

    WebView {
        id: webView

        anchors.fill: parent
        visible: !root._callbackHandled
        privateMode: true
        url: root.authorizeUrl

        onUrlChanged: root._check(url)
        onLoadingChanged: root._check(url)
        onTitleChanged: root._check(url)
    }

    ProgressBar {
        width: parent.width
        anchors.top: parent.top
        visible: webView.loading && !root._callbackHandled
        minimumValue: 0
        maximumValue: 100
        value: webView.loadProgress
    }

    BusyLabel {
        running: root._callbackHandled
        //% "Signing in"
        text: qsTrId("immich_accounts-la-signing_in")
    }
}
