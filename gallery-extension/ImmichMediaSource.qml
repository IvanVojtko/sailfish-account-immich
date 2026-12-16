// SPDX-License-Identifier: BSD-3-Clause
//
// Loaded by Jolla Gallery from /usr/share/jolla-gallery/mediasources/.

import QtQuick 2.0
import Sailfish.Silica 1.0
import com.jolla.gallery 1.0
import Immich.Gallery 1.0

MediaSource {
    id: root

    //: Title of the Immich entry in Gallery
    //% "Immich"
    title: qsTrId("immich_gallery-la-immich")
    icon: StandardPaths.resolveImport("Immich.Gallery.ImmichGalleryIcon")
    model: immichAccounts.count === 1 ? immichAlbums : immichAccounts
    count: immichAccounts.totalCount
    ready: immichAccounts.count > 0
    page: immichAccounts.count === 1
          ? StandardPaths.resolveImport("Immich.Gallery.ImmichAlbumsPage")
          : StandardPaths.resolveImport("Immich.Gallery.ImmichAccountsPage")

    property ImmichAccountModel immichAccounts: ImmichAccountModel {}

    property ImmichAlbumModel immichAlbums: ImmichAlbumModel {
        accountId: root.immichAccounts.firstAccountId
    }
}
