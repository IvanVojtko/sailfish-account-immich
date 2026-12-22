/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef IMMICH_LOGIN_H
#define IMMICH_LOGIN_H

#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QNetworkAccessManager>

#include "immichapi.h"

class QNetworkReply;

/*
    Drives the sign-in to an Immich server from the account settings UI:

      1. discover(address): resolve the API URL (/.well-known/immich), ping the
         server and read which login methods it offers.
      2. one of
           loginWithPassword(email, password)
           startOAuth() -> oauthUrlReady(url) -> [web view] -> finishOAuth(callbackUrl)
           loginWithApiKey(key)
      3. loggedIn(): accessToken/userId/userEmail/userName/authType are set.
*/
class ImmichLogin : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
    Q_PROPERTY(bool ignoreSslErrors READ ignoreSslErrors WRITE setIgnoreSslErrors NOTIFY ignoreSslErrorsChanged)
    Q_PROPERTY(QString oauthRedirectUri READ oauthRedirectUri WRITE setOauthRedirectUri NOTIFY oauthRedirectUriChanged)
    // "Name: Value" lines sent with every request (stored as custom_headers).
    Q_PROPERTY(QString customHeaders READ customHeaders WRITE setCustomHeaders NOTIFY customHeadersChanged)

    // discovery results
    Q_PROPERTY(bool serverReady READ serverReady NOTIFY serverChanged)
    Q_PROPERTY(QString serverUrl READ serverUrl NOTIFY serverChanged)
    Q_PROPERTY(QString apiUrl READ apiUrl NOTIFY serverChanged)
    Q_PROPERTY(QString serverVersion READ serverVersion NOTIFY serverChanged)
    Q_PROPERTY(bool passwordLoginEnabled READ passwordLoginEnabled NOTIFY serverChanged)
    Q_PROPERTY(bool oauthEnabled READ oauthEnabled NOTIFY serverChanged)
    Q_PROPERTY(bool oauthAutoLaunch READ oauthAutoLaunch NOTIFY serverChanged)
    Q_PROPERTY(QString oauthButtonText READ oauthButtonText NOTIFY serverChanged)
    Q_PROPERTY(QString loginPageMessage READ loginPageMessage NOTIFY serverChanged)

    // login results
    Q_PROPERTY(QString accessToken READ accessToken NOTIFY loggedIn)
    Q_PROPERTY(QString authType READ authType NOTIFY loggedIn)
    Q_PROPERTY(QString userId READ userId NOTIFY loggedIn)
    Q_PROPERTY(QString userEmail READ userEmail NOTIFY loggedIn)
    Q_PROPERTY(QString userName READ userName NOTIFY loggedIn)
    Q_PROPERTY(QString accountUserKey READ accountUserKey NOTIFY loggedIn)

public:
    explicit ImmichLogin(QObject *parent = nullptr);
    ~ImmichLogin();

    bool busy() const { return !m_reply.isNull(); }
    QString errorString() const { return m_errorString; }
    bool ignoreSslErrors() const { return m_ignoreSslErrors; }
    void setIgnoreSslErrors(bool ignore);
    // Explicitly set URI, or by default the Immich web callback of the server
    // (<server>/auth/login): every working OAuth setup allows it, and unlike
    // app.immich:/// it is a real page the WebView navigates to.
    QString oauthRedirectUri() const;
    void setOauthRedirectUri(const QString &uri);
    QString customHeaders() const { return m_customHeadersText; }
    void setCustomHeaders(const QString &text);

    bool serverReady() const { return m_serverReady; }
    QString serverUrl() const { return m_serverUrl.toString(); }
    QString apiUrl() const { return m_apiUrl.toString(); }
    QString serverVersion() const { return m_serverVersion; }
    bool passwordLoginEnabled() const { return m_passwordLogin; }
    bool oauthEnabled() const { return m_oauth; }
    bool oauthAutoLaunch() const { return m_oauthAutoLaunch; }
    QString oauthButtonText() const { return m_oauthButtonText; }
    QString loginPageMessage() const { return m_loginPageMessage; }

    QString accessToken() const { return m_accessToken; }
    QString authType() const { return m_authType; }
    QString userId() const { return m_userId; }
    QString userEmail() const { return m_userEmail; }
    QString userName() const { return m_userName; }
    QString accountUserKey() const;

    Q_INVOKABLE void discover(const QString &address);
    Q_INVOKABLE void loginWithPassword(const QString &email, const QString &password);
    Q_INVOKABLE void startOAuth();
    Q_INVOKABLE void finishOAuth(const QString &callbackUrl);
    Q_INVOKABLE void loginWithApiKey(const QString &apiKey);
    Q_INVOKABLE void cancel();

    // Returns the OAuth callback URL if the given web view URL is (or wraps,
    // e.g. about:neterror?...&u=<url>) a navigation to the redirect URI;
    // otherwise an empty string.
    Q_INVOKABLE QString extractOAuthCallback(const QString &url) const;

    // Random identifier for this device, stored in the account and used for uploads.
    Q_INVOKABLE QString generateDeviceId() const;

    // Normalised display form of a server address, or "" if invalid.
    Q_INVOKABLE QString normalizeServerAddress(const QString &address) const;

    // Translated reason why a custom header cannot be used, or "".
    Q_INVOKABLE QString customHeaderError(const QString &name, const QString &value) const;

Q_SIGNALS:
    void busyChanged();
    void errorStringChanged();
    void ignoreSslErrorsChanged();
    void oauthRedirectUriChanged();
    void customHeadersChanged();
    void serverChanged();

    void discovered();
    void discoveryFailed(const QString &errorString);
    void oauthUrlReady(const QString &url);
    void loggedIn();
    void loginFailed(const QString &errorString);

private:
    enum DiscoveryStep { WellKnown, Ping, Version, Features, Config };

    QNetworkReply *get(const QUrl &url);
    QNetworkReply *postJson(const QString &path, const QByteArray &json);
    void setReply(QNetworkReply *reply);
    QString replyError(QNetworkReply *reply, const QByteArray &body) const;
    void setError(const QString &error);
    void discoveryStep(DiscoveryStep step);
    void discoveryRequest(DiscoveryStep step, const QUrl &url, int redirects);
    void handleDiscoveryReply(DiscoveryStep step, QNetworkReply *reply, int redirects);
    void handleLoginReply(QNetworkReply *reply, const QString &authType);
    void handleApiKeyReply(QNetworkReply *reply, const QString &apiKey);
    void resetServer();

    QNetworkAccessManager m_qnam;
    QPointer<QNetworkReply> m_reply;
    QString m_errorString;
    bool m_ignoreSslErrors = false;
    QString m_oauthRedirectUri;     // explicit override, normally empty
    QString m_activeRedirectUri;    // the one sent with the running authorization
    QString m_customHeadersText;
    Immich::HeaderList m_customHeaders;

    bool m_serverReady = false;
    bool m_wellKnownFound = false;
    QUrl m_serverUrl;
    QUrl m_apiUrl;
    QString m_serverVersion;
    bool m_passwordLogin = true;
    bool m_oauth = false;
    bool m_oauthAutoLaunch = false;
    QString m_oauthButtonText;
    QString m_loginPageMessage;

    QString m_oauthState;
    QString m_oauthCodeVerifier;

    QString m_accessToken;
    QString m_authType;
    QString m_userId;
    QString m_userEmail;
    QString m_userName;
};

#endif // IMMICH_LOGIN_H
