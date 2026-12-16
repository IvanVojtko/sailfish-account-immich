# SPDX-License-Identifier: BSD-3-Clause

INCLUDEPATH += $$PWD
DEPENDPATH += $$PWD
QT += network sql dbus
CONFIG += link_pkgconfig
PKGCONFIG += accounts-qt5 sailfishaccounts
LIBS += -L$$shadowed($$PWD) -limmichcommon
