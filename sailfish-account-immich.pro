# SPDX-License-Identifier: BSD-3-Clause

TEMPLATE = subdirs
SUBDIRS += \
    common \
    settings \
    buteo-plugins \
    gallery-extension \
    transferengine-plugins \
    icons

settings.depends = common
buteo-plugins.depends = common
gallery-extension.depends = common
transferengine-plugins.depends = common

license.files = $$PWD/LICENSES/BSD-3-Clause.txt
license.path = /usr/share/licenses/sailfish-account-immich
INSTALLS += license

OTHER_FILES += rpm/sailfish-account-immich.spec README.md
