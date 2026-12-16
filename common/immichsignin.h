/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Fetches the stored credentials of an Immich account (via signond /
 * AccountAuthenticator) and turns them into an Immich::Auth.
 */

#ifndef IMMICH_SIGNIN_H
#define IMMICH_SIGNIN_H

#include "immichapi.h"

#include <QObject>
#include <QVariantMap>

class AccountAuthenticator;
class AccountAuthenticatorCredentials;

namespace Immich {

class SignIn : public QObject
{
    Q_OBJECT

public:
    explicit SignIn(QObject *parent = nullptr);
    ~SignIn();

    void start(int accountId, const QString &serviceName);
    bool setCredentialsNeedUpdate(int accountId, const QString &serviceName);

Q_SIGNALS:
    void ready(int accountId, const Immich::Auth &auth, const QVariantMap &serviceSettings);
    void failed(int accountId, const QString &errorString);

private:
    void handleCompleted(int accountId, const QString &serviceName,
                         const AccountAuthenticatorCredentials &credentials);

    AccountAuthenticator *m_authenticator;
};

// Reads a value from the account's global settings (e.g. immich_device_id).
QVariant accountGlobalValue(int accountId, const QString &key);

// Reads a bool service setting that may have been stored as bool or string.
bool settingBool(const QVariantMap &settings, const QString &key, bool defaultValue);

}

#endif // IMMICH_SIGNIN_H
