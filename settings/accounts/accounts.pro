# SPDX-License-Identifier: BSD-3-Clause

TEMPLATE = aux

provider.files = $$PWD/providers/immich.provider
provider.path = /usr/share/accounts/providers/

services.files = \
    $$PWD/services/immich-images.service \
    $$PWD/services/immich-upload.service \
    $$PWD/services/immich-sharing.service
services.path = /usr/share/accounts/services/

ui.files = \
    $$PWD/ui/immich.qml \
    $$PWD/ui/immich-settings.qml \
    $$PWD/ui/immich-update.qml \
    $$PWD/ui/ImmichServerDialog.qml \
    $$PWD/ui/ImmichSignInPage.qml \
    $$PWD/ui/ImmichOAuthPage.qml \
    $$PWD/ui/ImmichSettingsDisplay.qml \
    $$PWD/ui/ImmichUploadFoldersPage.qml \
    $$PWD/ui/ImmichCustomHeadersDialog.qml
ui.path = /usr/share/accounts/ui/

OTHER_FILES += $$provider.files $$services.files $$ui.files

INSTALLS += provider services ui
