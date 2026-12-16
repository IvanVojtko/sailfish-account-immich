# SPDX-License-Identifier: BSD-3-Clause

TEMPLATE = lib
TARGET = $$qtLibraryTarget(immichtransferplugin)
CONFIG += plugin

include($$PWD/../../common/common.pri)

CONFIG += link_pkgconfig
PKGCONFIG += nemotransferengine-qt5

SOURCES += immichtransferplugin.cpp

target.path = $$[QT_INSTALL_LIBS]/nemo-transferengine/plugins/transfer

INSTALLS += target
