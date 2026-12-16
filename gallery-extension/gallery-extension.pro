# SPDX-License-Identifier: BSD-3-Clause

TEMPLATE = lib
TARGET = immichgalleryplugin
TARGET = $$qtLibraryTarget($$TARGET)
CONFIG += plugin
QT += qml quick

include($$PWD/../common/common.pri)

MODULENAME = Immich/Gallery
TARGETPATH = $$[QT_INSTALL_QML]/$$MODULENAME

HEADERS += \
    immichgallerycache.h \
    immichmodels.h

SOURCES += \
    immichgallerycache.cpp \
    immichmodels.cpp \
    plugin.cpp

import.files = \
    qmldir \
    ImmichGalleryIcon.qml \
    ImmichAccountsPage.qml \
    ImmichAlbumsPage.qml \
    ImmichPhotoGridPage.qml \
    ImmichFullscreenPage.qml
import.path = $$TARGETPATH
target.path = $$TARGETPATH

mediasource.files = ImmichMediaSource.qml
mediasource.path = /usr/share/jolla-gallery/mediasources

OTHER_FILES += $$import.files $$mediasource.files

INSTALLS += target import mediasource

TRANSLATION_CATALOG = gallery-extension-immich
TRANSLATION_SOURCES = $$PWD
include($$PWD/../common/translations.pri)
