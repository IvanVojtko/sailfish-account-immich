// SPDX-License-Identifier: BSD-3-Clause

import QtQuick 2.6
import Sailfish.Silica 1.0
import Sailfish.Accounts 1.0
import com.jolla.settings.accounts 1.0
import Immich.Accounts 1.0

StandardAccountSettingsDisplay {
    id: root

    readonly property var serviceNames: ["immich-images", "immich-upload", "immich-sharing"]

    property bool _settingsLoaded
    property QtObject _imagesSyncOptions
    property QtObject _uploadSyncOptions
    property string _imagesProfileId
    property string _uploadProfileId
    property string _serverAddress
    property string _authType
    property bool _uploadEnabled
    property string _customHeaders

    settingsModified: true

    function _boolConfig(serviceName, key, defaultValue) {
        var value = account.configurationValues(serviceName)[key]
        if (value === undefined) {
            return defaultValue
        }
        return value === true || value === "true"
    }

    function _loadSettings() {
        serviceModel.clear()
        for (var i = 0; i < serviceNames.length; ++i) {
            var service = accountManager.service(serviceNames[i])
            if (!service) {
                continue
            }
            var enabled = account.isEnabledWithService(service.name)
            var profileIds = syncManager.profileIds(account.identifier, service.name)
            var profileId = profileIds.length > 0 ? profileIds[0] : ""
            if (service.name === "immich-images" && profileId !== "") {
                _imagesProfileId = profileId
                _imagesSyncOptions = syncManager.accountSyncOptions(profileId)
            } else if (service.name === "immich-upload" && profileId !== "") {
                _uploadProfileId = profileId
                _uploadSyncOptions = syncManager.accountSyncOptions(profileId)
            }
            if (service.name === "immich-upload") {
                _uploadEnabled = enabled
            }
            serviceModel.append({
                "service": service,
                "serviceName": service.name,
                "enableWhenSaved": enabled,
                "iconName": service.iconName,
                "description": _serviceDescription(service.name)
            })
        }

        var config = account.configurationValues("immich-images")
        _serverAddress = config["server_address"] || ""
        _authType = config["auth_type"] || "password"
        ignoreSslSwitch.checked = _boolConfig("immich-images", "ignore_ssl_errors", false)
        _customHeaders = config["custom_headers"] || ""
        wifiOnlySwitch.checked = _boolConfig("immich-upload", "upload_wifi_only", true)
        videosSwitch.checked = _boolConfig("immich-upload", "upload_videos", true)
        existingSwitch.checked = _boolConfig("immich-upload", "upload_existing", false)
        var folders = account.configurationValues("immich-upload")["upload_folders"]
        folderModel.load(folders === undefined ? "" : String(folders))
        _settingsLoaded = true
    }

    function _headerSummary(headers) {
        var count = headers.split("\n").filter(function(line) { return line.trim() !== "" }).length
        return count === 0
               ? qsTrId("immich_accounts-la-no_custom_headers")
               : count === 1
                 ? qsTrId("immich_accounts-la-one_custom_header")
                 : qsTrId("immich_accounts-la-custom_header_count").arg(count)
    }

    function _serviceDescription(name) {
        if (name === "immich-images") {
            //% "Browse your Immich library and albums in Gallery"
            return qsTrId("immich_accounts-la-service_images_description")
        } else if (name === "immich-upload") {
            //% "Upload new photos and videos taken on this device"
            return qsTrId("immich_accounts-la-service_upload_description")
        } else if (name === "immich-sharing") {
            //% "Upload files to Immich from the Share menu"
            return qsTrId("immich_accounts-la-service_sharing_description")
        }
        return ""
    }

    onAboutToSaveAccount: {
        for (var i = 0; i < serviceModel.count; ++i) {
            var data = serviceModel.get(i)
            if (data.enableWhenSaved) {
                account.enableWithService(data.serviceName)
            } else {
                account.disableWithService(data.serviceName)
            }
            account.setConfigurationValue(data.serviceName, "ignore_ssl_errors", ignoreSslSwitch.checked)
            if (_settingsLoaded) {
                account.setConfigurationValue(data.serviceName, "custom_headers", _customHeaders)
            }

            var profileId = data.serviceName === "immich-images" ? _imagesProfileId
                          : data.serviceName === "immich-upload" ? _uploadProfileId : ""
            var options = data.serviceName === "immich-images" ? _imagesSyncOptions
                        : data.serviceName === "immich-upload" ? _uploadSyncOptions : null
            if (profileId !== "" && options) {
                syncManager.updateProfile(profileId,
                                          { "enabled": data.enableWhenSaved ? "true" : "false" },
                                          options)
            }
        }
        account.setConfigurationValue("immich-upload", "upload_wifi_only", wifiOnlySwitch.checked)
        account.setConfigurationValue("immich-upload", "upload_videos", videosSwitch.checked)
        account.setConfigurationValue("immich-upload", "upload_existing", existingSwitch.checked)
        if (_settingsLoaded) {
            account.setConfigurationValue("immich-upload", "upload_folders", folderModel.selection)
        }
    }

    ListModel { id: serviceModel }

    ImmichUploadFolderModel { id: folderModel }

    AccountSyncManager { id: syncManager }

    Connections {
        target: root.account
        onStatusChanged: {
            if (root.account.status === Account.Initialized) {
                root._loadSettings()
            }
        }
    }

    DetailItem {
        //% "Server"
        label: qsTrId("immich_accounts-la-server")
        value: root._serverAddress
        visible: value !== ""
    }

    DetailItem {
        //% "Signed in with"
        label: qsTrId("immich_accounts-la-signed_in_with")
        value: root._authType === "oauth"
                 //% "Single sign-on"
               ? qsTrId("immich_accounts-la-auth_oauth")
               : root._authType === "apikey"
                 //% "API key"
                 ? qsTrId("immich_accounts-la-auth_apikey")
                   //% "Email and password"
                 : qsTrId("immich_accounts-la-auth_password")
    }

    SectionHeader {
        //% "Services"
        text: qsTrId("immich_accounts-la-services")
    }

    Repeater {
        id: serviceRepeater
        model: serviceModel

        delegate: IconTextSwitch {
            checked: model.enableWhenSaved
            automaticCheck: false
            text: AccountsUtil.serviceDisplayNameForService(model.service)
            icon.source: model.iconName
            description: model.description

            onClicked: {
                if (checked && AccountsUtil.countCheckedSwitches(serviceRepeater) === 1) {
                    minimumServiceEnabledNotification.publish()
                    return
                }
                // Read before setProperty(): "checked" is bound to the model
                // and changes as soon as the model does.
                var enable = !checked
                serviceModel.setProperty(model.index, "enableWhenSaved", enable)
                if (model.serviceName === "immich-upload") {
                    root._uploadEnabled = enable
                }
            }
        }
    }

    SectionHeader {
        visible: root._imagesSyncOptions !== null
        //% "Gallery sync"
        text: qsTrId("immich_accounts-la-gallery_sync")
    }

    SyncScheduleOptions {
        visible: root._imagesSyncOptions !== null
        schedule: root._imagesSyncOptions ? root._imagesSyncOptions.schedule : null
    }

    SectionHeader {
        visible: root._uploadEnabled
        //% "Camera upload"
        text: qsTrId("immich_accounts-la-camera_upload")
    }

    Column {
        width: parent.width
        visible: root._uploadEnabled

        SyncScheduleOptions {
            visible: root._uploadSyncOptions !== null
            schedule: root._uploadSyncOptions ? root._uploadSyncOptions.schedule : null
        }

        ValueButton {
            //% "Folders"
            label: qsTrId("immich_accounts-la-upload_folders")
            value: folderModel.selectedCount === 0
                     //% "None"
                   ? qsTrId("immich_accounts-la-no_upload_folders")
                   : folderModel.selectedCount === 1
                       //% "1 folder"
                     ? qsTrId("immich_accounts-la-one_upload_folder")
                       //% "%1 folders"
                     : qsTrId("immich_accounts-la-upload_folder_count").arg(folderModel.selectedCount)
            onClicked: pageStack.animatorPush(Qt.resolvedUrl("ImmichUploadFoldersPage.qml"),
                                              { "folderModel": folderModel })
        }

        TextSwitch {
            id: wifiOnlySwitch
            //% "Upload over Wi-Fi only"
            text: qsTrId("immich_accounts-la-upload_wifi_only")
        }

        TextSwitch {
            id: videosSwitch
            //% "Upload videos"
            text: qsTrId("immich_accounts-la-upload_videos")
        }

        TextSwitch {
            id: existingSwitch
            //% "Upload existing photos"
            text: qsTrId("immich_accounts-la-upload_existing")
            //% "Also upload photos and videos that were in the folders before camera upload was turned on. Files already on the server are skipped."
            description: qsTrId("immich_accounts-la-upload_existing_description")
        }
    }

    SectionHeader {
        //% "Connection"
        text: qsTrId("immich_accounts-la-connection")
    }

    TextSwitch {
        id: ignoreSslSwitch
        //% "Ignore SSL errors"
        text: qsTrId("immich_accounts-la-ignore_ssl_errors")
    }

    ValueButton {
        label: qsTrId("immich_accounts-la-custom_headers")
        value: root._headerSummary(root._customHeaders)
        description: qsTrId("immich_accounts-la-custom_headers_description")
        onClicked: {
            var dialog = pageStack.push(Qt.resolvedUrl("ImmichCustomHeadersDialog.qml"),
                                        { "headers": root._customHeaders })
            dialog.accepted.connect(function() { root._customHeaders = dialog.headers })
        }
    }

    MinimumServiceEnabledNotification {
        id: minimumServiceEnabledNotification
    }
}
