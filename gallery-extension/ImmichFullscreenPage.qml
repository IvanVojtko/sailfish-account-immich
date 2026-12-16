// SPDX-License-Identifier: BSD-3-Clause

import QtQuick 2.6
import QtMultimedia 5.0
import Sailfish.Silica 1.0
import Sailfish.Silica.private 1.0 as SilicaPrivate
import Sailfish.Gallery 1.0
import Immich.Gallery 1.0

FullscreenContentPage {
    id: root

    property var assetModel
    property alias currentIndex: slideshow.currentIndex
    property bool overlayActive: true

    readonly property var currentData: assetModel && currentIndex >= 0 ? assetModel.get(currentIndex) : null
    readonly property bool currentIsVideo: currentData !== null && currentData !== undefined && !currentData.isImage
    property string _videoAssetId

    function playCurrent() {
        if (!currentIsVideo) {
            return
        }
        var url = ImmichCache.videoUrl(currentData.accountId, currentData.assetId)
        if (url === "") {
            // Credentials are still loading; retried from credentialsChanged.
            _videoAssetId = currentData.assetId
            return
        }
        _videoAssetId = ""
        if (player.source.toString() !== url) {
            player.source = url
        }
        player.play()
        overlayActive = false
    }

    function stopVideo() {
        _videoAssetId = ""
        player.stop()
        player.source = ""
    }

    allowedOrientations: Orientation.All

    onCurrentIndexChanged: {
        stopVideo()
        var previous = pageStack.previousPage(root)
        if (previous && previous.jumpToIndex) {
            previous.jumpToIndex(currentIndex)
        }
    }
    onStatusChanged: if (status === PageStatus.Deactivating) stopVideo()

    Connections {
        target: ImmichCache
        onCredentialsChanged: {
            if (root._videoAssetId !== "" && root.currentData && root.currentData.assetId === root._videoAssetId) {
                root.playCurrent()
            }
        }
    }

    MediaPlayer {
        id: player
        autoLoad: false
        onError: console.warn("Immich gallery: video error:", errorString)
    }

    SlideshowView {
        id: slideshow

        anchors.fill: parent
        itemWidth: width
        itemHeight: height
        interactive: count > 1 && player.playbackState !== MediaPlayer.PlayingState
        model: root.assetModel

        delegate: Item {
            id: delegateItem

            readonly property bool isCurrent: PathView.isCurrentItem
            readonly property bool isVideo: !model.isImage

            width: slideshow.width
            height: slideshow.height

            ImmichImageDownloader {
                id: preview
                accountId: model.accountId
                assetId: model.assetId
                preview: true
                // Load the visible item and its neighbours only.
                active: Math.abs(model.index - slideshow.currentIndex) <= 1
            }

            ImageViewer {
                id: viewer

                anchors.fill: parent
                visible: !delegateItem.isVideo
                enabled: !delegateItem.isVideo
                source: !delegateItem.isVideo && preview.status === ImmichImageDownloader.Ready
                        ? preview.imagePath : ""
                active: delegateItem.isCurrent
                viewMoving: slideshow.moving

                onZoomedChanged: root.overlayActive = !zoomed
                onClicked: {
                    if (zoomed) {
                        zoomOut()
                    } else {
                        root.overlayActive = !root.overlayActive
                    }
                }
            }

            // Video: poster image, replaced by the video output while playing.
            Image {
                anchors.fill: parent
                visible: delegateItem.isVideo
                source: delegateItem.isVideo && preview.status === ImmichImageDownloader.Ready
                        ? preview.imagePath : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                sourceSize.width: Math.max(width, height)
                sourceSize.height: Math.max(width, height)
            }

            VideoOutput {
                anchors.fill: parent
                visible: delegateItem.isVideo && delegateItem.isCurrent
                         && player.playbackState !== MediaPlayer.StoppedState
                source: delegateItem.isVideo && delegateItem.isCurrent ? player : null
                fillMode: VideoOutput.PreserveAspectFit
            }

            MouseArea {
                anchors.fill: parent
                enabled: delegateItem.isVideo
                onClicked: root.overlayActive = !root.overlayActive
            }

            IconButton {
                anchors.centerIn: parent
                visible: delegateItem.isVideo && delegateItem.isCurrent
                         && player.playbackState !== MediaPlayer.PlayingState
                icon.source: "image://theme/icon-l-play"
                onClicked: {
                    if (player.playbackState === MediaPlayer.PausedState) {
                        player.play()
                    } else {
                        root.playCurrent()
                    }
                }
            }

            InfoLabel {
                anchors.centerIn: parent
                visible: preview.status === ImmichImageDownloader.Error
                //% "Image download failed"
                text: qsTrId("immich_gallery-la-download_failed")
            }

            BusyIndicator {
                anchors.centerIn: parent
                size: BusyIndicatorSize.Large
                running: delegateItem.isCurrent
                         && (preview.status === ImmichImageDownloader.Downloading
                             || (delegateItem.isVideo && player.status === MediaPlayer.Loading)
                             || (delegateItem.isVideo && player.status === MediaPlayer.Buffering
                                 && player.playbackState === MediaPlayer.PlayingState)
                             || (delegateItem.isVideo && root._videoAssetId === model.assetId))
            }
        }
    }

    // ------------------------------------------------------------ overlay

    Item {
        anchors.fill: parent
        opacity: root.overlayActive ? 1.0 : 0.0
        visible: opacity > 0
        Behavior on opacity { FadeAnimator {} }

        SilicaPrivate.DismissButton {}

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: bottomColumn.height + 2 * Theme.paddingLarge
            gradient: Gradient {
                GradientStop { position: 0.0; color: "transparent" }
                GradientStop { position: 1.0; color: Theme.rgba("black", 0.6) }
            }

            Column {
                id: bottomColumn

                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                    bottomMargin: Theme.paddingLarge
                }

                Row {
                    visible: root.currentIsVideo
                    x: Theme.horizontalPageMargin
                    width: parent.width - 2 * x
                    spacing: Theme.paddingMedium

                    IconButton {
                        id: playButton
                        anchors.verticalCenter: parent.verticalCenter
                        icon.source: player.playbackState === MediaPlayer.PlayingState
                                     ? "image://theme/icon-m-pause" : "image://theme/icon-m-play"
                        onClicked: {
                            if (player.playbackState === MediaPlayer.PlayingState) {
                                player.pause()
                            } else if (player.playbackState === MediaPlayer.PausedState) {
                                player.play()
                            } else {
                                root.playCurrent()
                            }
                        }
                    }

                    Slider {
                        width: parent.width - playButton.width - parent.spacing
                        anchors.verticalCenter: parent.verticalCenter
                        minimumValue: 0
                        maximumValue: Math.max(1, player.duration)
                        value: player.position
                        enabled: player.seekable
                        valueText: Format.formatDuration(Math.floor(value / 1000),
                                                         player.duration >= 3600000 ? Formatter.DurationLong
                                                                                    : Formatter.DurationShort)
                        onReleased: player.seek(value)
                    }
                }

                Label {
                    x: Theme.horizontalPageMargin
                    visible: root.currentData !== null && root.currentData !== undefined
                    text: visible ? Format.formatDate(root.currentData.created, Formatter.TimepointRelative) : ""
                    color: Theme.highlightColor
                    font.pixelSize: Theme.fontSizeSmall
                }
            }
        }
    }
}
