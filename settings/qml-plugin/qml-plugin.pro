# SPDX-License-Identifier: BSD-3-Clause

TEMPLATE = lib
TARGET = immichaccountsplugin
TARGET = $$qtLibraryTarget($$TARGET)
CONFIG += plugin
QT += qml network

include($$PWD/../../common/common.pri)

MODULENAME = Immich/Accounts
TARGETPATH = $$[QT_INSTALL_QML]/$$MODULENAME

HEADERS += immichlogin.h immichuploadfoldermodel.h
SOURCES += immichlogin.cpp immichuploadfoldermodel.cpp plugin.cpp

qmldir.files = qmldir
qmldir.path = $$TARGETPATH
target.path = $$TARGETPATH

INSTALLS += target qmldir

# Strings of the account UI QML files and of ImmichLogin.
TRANSLATION_CATALOG = sailfish-account-immich
TRANSLATION_SOURCES = $$PWD $$PWD/../accounts/ui
include($$PWD/../../common/translations.pri)
