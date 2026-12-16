/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef IMMICH_TRANSLATOR_H
#define IMMICH_TRANSLATOR_H

#include <QCoreApplication>
#include <QLocale>
#include <QTranslator>

namespace Immich {

// Installed on the application while the owning QML engine lives.
class AppTranslator : public QTranslator
{
public:
    explicit AppTranslator(QObject *parent)
        : QTranslator(parent)
    {
    }

    ~AppTranslator()
    {
        if (m_installed) {
            QCoreApplication::removeTranslator(this);
        }
    }

    // Engineering English first, then the locale's catalog on top of it.
    static void installCatalog(QObject *owner, const QString &catalog)
    {
        AppTranslator *engineeringEnglish = new AppTranslator(owner);
        if (engineeringEnglish->load(catalog + QStringLiteral("_eng_en"), QStringLiteral("/usr/share/translations"))) {
            engineeringEnglish->install();
        }
        AppTranslator *translator = new AppTranslator(owner);
        if (translator->load(QLocale(), catalog, QStringLiteral("-"), QStringLiteral("/usr/share/translations"))) {
            translator->install();
        }
    }

private:
    void install()
    {
        m_installed = QCoreApplication::installTranslator(this);
    }

    bool m_installed = false;
};

}

#endif // IMMICH_TRANSLATOR_H
