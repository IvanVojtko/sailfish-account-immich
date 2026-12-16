// SPDX-License-Identifier: BSD-3-Clause

import QtQuick 2.0
import Sailfish.Silica 1.0
import com.jolla.gallery 1.0
import Immich.Gallery 1.0

MediaSourceIcon {
    id: root

    property int _index
    // Clamped: the album list may shrink after a sync.
    readonly property int _safeIndex: albums.count > 0 ? Math.min(_index, albums.count - 1) : 0

    // Cycle through album covers, like the other Gallery sources do.
    timerEnabled: albums.count > 1
    timerInterval: Math.floor(Math.random() * 8000) + 6000
    onTimerTriggered: _index = (_safeIndex + 1) % Math.max(1, albums.count)

    ImmichAccountModel {
        id: accounts
    }

    ImmichAlbumModel {
        id: albums
        accountId: accounts.firstAccountId
    }

    ImmichImageDownloader {
        id: cover
        accountId: albums.count > 0 ? albums.at(root._safeIndex).accountId : 0
        assetId: albums.count > 0 ? albums.at(root._safeIndex).thumbnailAssetId : ""
    }

    Image {
        anchors.fill: parent
        source: cover.status === ImmichImageDownloader.Ready ? cover.imagePath : ""
        sourceSize.width: width
        sourceSize.height: height
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        clip: true
    }

    Image {
        anchors.centerIn: parent
        source: "image://theme/graphic-m-service-immich"
        visible: cover.status !== ImmichImageDownloader.Ready
    }
}
