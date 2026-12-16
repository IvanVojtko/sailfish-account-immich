# SPDX-License-Identifier: BSD-3-Clause

TEMPLATE = lib
TARGET = $$qtLibraryTarget(immichshareplugin)
CONFIG += plugin

include($$PWD/../../common/common.pri)

CONFIG += link_pkgconfig
PKGCONFIG += nemotransferengine-qt5

SOURCES += immichshareplugin.cpp

target.path = $$[QT_INSTALL_LIBS]/nemo-transferengine/plugins/sharing

shareui.files = ImmichShareFile.qml
shareui.path = /usr/share/nemo-transferengine/plugins/sharing

OTHER_FILES += $$shareui.files

INSTALLS += target shareui
