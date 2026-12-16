# SPDX-License-Identifier: BSD-3-Clause

TEMPLATE = lib
TARGET = immichcommon
TARGET = $$qtLibraryTarget($$TARGET)

QT -= gui
QT += network sql dbus
CONFIG += link_pkgconfig
PKGCONFIG += accounts-qt5 sailfishaccounts

INCLUDEPATH += $$PWD

HEADERS += \
    $$PWD/immichtranslator.h \
    $$PWD/immichapi.h \
    $$PWD/immichdatabase.h \
    $$PWD/immichfolders.h \
    $$PWD/immichsignin.h \
    $$PWD/immichupload.h

SOURCES += \
    $$PWD/immichapi.cpp \
    $$PWD/immichdatabase.cpp \
    $$PWD/immichfolders.cpp \
    $$PWD/immichsignin.cpp \
    $$PWD/immichupload.cpp

target.path = $$[QT_INSTALL_LIBS]
INSTALLS += target
