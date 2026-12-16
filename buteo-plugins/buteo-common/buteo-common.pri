# SPDX-License-Identifier: BSD-3-Clause
# Compiled into each Immich Buteo plugin.

INCLUDEPATH += $$PWD
DEPENDPATH += $$PWD
QT -= gui
QT += network dbus sql
CONFIG += link_pkgconfig
PKGCONFIG += buteosyncfw5 accounts-qt5 sailfishaccounts

HEADERS += $$PWD/immichsyncer.h
SOURCES += $$PWD/immichsyncer.cpp
