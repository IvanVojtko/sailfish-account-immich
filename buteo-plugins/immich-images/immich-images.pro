# SPDX-License-Identifier: BSD-3-Clause

TEMPLATE = lib
TARGET = immich-images-client
CONFIG += plugin

include($$PWD/../buteo-common/buteo-common.pri)
include($$PWD/../../common/common.pri)

HEADERS += imagessyncer.h
SOURCES += imagessyncer.cpp imagesclient.cpp

target.path = $$[QT_INSTALL_LIBS]/buteo-plugins-qt5/oopp

sync.path = /etc/buteo/profiles/sync
sync.files = immich.Images.xml

client.path = /etc/buteo/profiles/client
client.files = immich-images.xml

OTHER_FILES += $$sync.files $$client.files

INSTALLS += target sync client
