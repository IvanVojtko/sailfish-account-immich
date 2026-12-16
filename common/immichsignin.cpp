/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "immichsignin.h"

#include <accountauthenticator.h>

#include <Accounts/Account>
#include <Accounts/Manager>

#include <QDebug>

namespace Immich {

SignIn::SignIn(QObject *parent)
    : QObject(parent)
    , m_authenticator(new AccountAuthenticator(this))
{
    connect(m_authenticator, &AccountAuthenticator::signInCompleted,
            this, &SignIn::handleCompleted);
    connect(m_authenticator, &AccountAuthenticator::signInError,
            this, [this](int accountId, const QString &serviceName, const QString &errorString) {
        qWarning() << "Immich: sign in failed for account" << accountId << serviceName << errorString;
        emit failed(accountId, errorString);
    });
}

SignIn::~SignIn()
{
}

void SignIn::start(int accountId, const QString &serviceName)
{
    m_authenticator->signIn(accountId, serviceName);
}

bool SignIn::setCredentialsNeedUpdate(int accountId, const QString &serviceName)
{
    return m_authenticator->setCredentialsNeedUpdate(accountId, serviceName);
}

void SignIn::handleCompleted(int accountId, const QString &serviceName,
                             const AccountAuthenticatorCredentials &credentials)
{
    // The secret is stored as the password; accessToken is only used by OAuth
    // signon methods, which this provider does not use, but accept it anyway.
    const QString secret = credentials.password.isEmpty() ? credentials.accessToken : credentials.password;
    const Auth auth = Auth::fromCredentials(secret, credentials.serviceSettings);
    if (!auth.isValid()) {
        qWarning() << "Immich: account" << accountId << serviceName << "has incomplete settings";
        emit failed(accountId, QStringLiteral("Account %1 has no server address or credentials").arg(accountId));
        return;
    }
    emit ready(accountId, auth, credentials.serviceSettings);
}

QVariant accountGlobalValue(int accountId, const QString &key)
{
    Accounts::Manager manager;
    Accounts::Account *account = manager.account(Accounts::AccountId(accountId));
    if (!account) {
        return QVariant();
    }
    // The Account is cached and owned by the Manager; do not delete it.
    account->selectService(Accounts::Service());
    return account->value(key);
}

bool settingBool(const QVariantMap &settings, const QString &key, bool defaultValue)
{
    if (!settings.contains(key)) {
        return defaultValue;
    }
    const QVariant value = settings.value(key);
    if (value.type() == QVariant::String) {
        const QString s = value.toString().toLower();
        return s == QLatin1String("true") || s == QLatin1String("1");
    }
    return value.toBool();
}

}
