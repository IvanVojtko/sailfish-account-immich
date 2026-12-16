# SPDX-License-Identifier: BSD-3-Clause
#
# Engineering English catalog from the qsTrId()/qtTrId() //% comments.
# Set TRANSLATION_CATALOG and TRANSLATION_SOURCES before including.

TS_FILE = $$OUT_PWD/$${TRANSLATION_CATALOG}.ts
EE_QM = $$OUT_PWD/$${TRANSLATION_CATALOG}_eng_en.qm

ts.commands += lupdate $$TRANSLATION_SOURCES -ts $$TS_FILE
ts.CONFIG += no_check_exist no_link
ts.output = $$TS_FILE
ts.input = .

ts_install.files = $$TS_FILE
ts_install.path = /usr/share/translations/source
ts_install.CONFIG += no_check_exist

engineering_english.commands += lrelease -idbased $$TS_FILE -qm $$EE_QM
engineering_english.CONFIG += no_check_exist no_link
engineering_english.depends = ts
engineering_english.input = $$TS_FILE
engineering_english.output = $$EE_QM

engineering_english_install.path = /usr/share/translations
engineering_english_install.files = $$EE_QM
engineering_english_install.CONFIG += no_check_exist

QMAKE_EXTRA_TARGETS += ts engineering_english
PRE_TARGETDEPS += ts engineering_english
INSTALLS += ts_install engineering_english_install
