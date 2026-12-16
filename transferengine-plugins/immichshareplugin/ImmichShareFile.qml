// SPDX-License-Identifier: BSD-3-Clause
//
// Share UI: preview of the file plus an optional album name. The album is
// created on the server if it does not exist yet.

import QtQuick 2.6
import Sailfish.Silica 1.0
import Sailfish.Accounts 1.0
import Sailfish.Share 1.0
import Sailfish.TransferEngine 1.0

ShareFilePreview {
    id: root

    imageScaleVisible: false
    descriptionVisible: false
    metaDataSwitchVisible: false

    // The "remote folder" field is used as the Immich album name.
    remoteDirName: account.savedAlbumName
    remoteDirReadOnly: false

    Connections {
        target: root.shareAction

        onDone: {
            if (account.savedAlbumName !== root.remoteDirName) {
                account.setConfigurationValue("immich-sharing", "share_album", root.remoteDirName)
                account.blockingSync()
            }
        }
    }

    Account {
        id: account

        property string savedAlbumName

        identifier: root.sailfishTransfer.transferMethodInfo.accountId

        onStatusChanged: {
            if (status === Account.Initialized) {
                var value = configurationValues("immich-sharing")["share_album"]
                savedAlbumName = value === undefined ? "" : value
            }
        }
    }
}
