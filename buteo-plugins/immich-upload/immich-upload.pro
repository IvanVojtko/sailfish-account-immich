# SPDX-License-Identifier: BSD-3-Clause

TEMPLATE = lib
TARGET = immich-upload-client
CONFIG += plugin

include($$PWD/../buteo-common/buteo-common.pri)
include($$PWD/../../common/common.pri)

HEADERS += uploadsyncer.h
SOURCES += uploadsyncer.cpp uploadclient.cpp

target.path = $$[QT_INSTALL_LIBS]/buteo-plugins-qt5/oopp

sync.path = /etc/buteo/profiles/sync
sync.files = immich.Upload.xml

client.path = /etc/buteo/profiles/client
client.files = immich-upload.xml

OTHER_FILES += $$sync.files $$client.files

INSTALLS += target sync client
