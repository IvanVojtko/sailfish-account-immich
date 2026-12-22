/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "immichlogin.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrlQuery>
#include <QDebug>

namespace {

// "app.immich:///oauth-callback" -> "app.immich:oauth-callback"
// Different browsers / IdPs collapse the slashes after a custom scheme in
// different ways, so compare without them (the Immich app does the same).
QString canonicalRedirect(const QString &uri)
{
    const int colon = uri.indexOf(QLatin1Char(':'));
    if (colon <= 0) {
        return uri;
    }
    int rest = colon + 1;
    while (rest < uri.size() && uri.at(rest) == QLatin1Char('/')) {
        ++rest;
    }
    return uri.left(colon).toLower() + QLatin1Char(':') + uri.mid(rest);
}

// Where a 3xx reply points to, if Qt did not follow it (custom headers set).
QUrl redirectTarget(QNetworkReply *reply)
{
    const int status = Immich::httpStatus(reply);
    if (status < 300 || status >= 400) {
        return QUrl();
    }
    const QUrl location = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
    return location.isEmpty() ? QUrl() : reply->url().resolved(location);
}

const int MaxRedirects = 5;

QString stripQueryAndFragment(const QString &uri)
{
    int end = uri.size();
    const int q = uri.indexOf(QLatin1Char('?'));
    const int h = uri.indexOf(QLatin1Char('#'));
    if (q >= 0) end = qMin(end, q);
    if (h >= 0) end = qMin(end, h);
    return uri.left(end);
}

}

ImmichLogin::ImmichLogin(QObject *parent)
    : QObject(parent)
{
}

ImmichLogin::~ImmichLogin()
{
    cancel();
}

void ImmichLogin::setIgnoreSslErrors(bool ignore)
{
    if (m_ignoreSslErrors != ignore) {
        m_ignoreSslErrors = ignore;
        emit ignoreSslErrorsChanged();
    }
}

QString ImmichLogin::oauthRedirectUri() const
{
    if (!m_oauthRedirectUri.isEmpty()) {
        return m_oauthRedirectUri;
    }
    if (!m_serverUrl.isValid() || m_serverUrl.host().isEmpty()) {
        return QString();
    }
    QUrl url = m_serverUrl;
    QString path = url.path();
    while (path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    url.setPath(path + QStringLiteral("/auth/login"));
    url.setQuery(QString());
    url.setFragment(QString());
    // The web app's origin never carries a default port.
    if ((url.scheme() == QLatin1String("https") && url.port() == 443)
            || (url.scheme() == QLatin1String("http") && url.port() == 80)) {
        url.setPort(-1);
    }
    return url.toString(QUrl::FullyEncoded);
}

void ImmichLogin::setOauthRedirectUri(const QString &uri)
{
    const QString value = uri.trimmed();
    if (m_oauthRedirectUri != value) {
        m_oauthRedirectUri = value;
        emit oauthRedirectUriChanged();
    }
}

void ImmichLogin::setCustomHeaders(const QString &text)
{
    if (m_customHeadersText != text) {
        m_customHeadersText = text;
        m_customHeaders = Immich::parseCustomHeaders(text);
        emit customHeadersChanged();
    }
}

QString ImmichLogin::customHeaderError(const QString &name, const QString &value) const
{
    switch (Immich::checkCustomHeader(name.trimmed(), value.trimmed())) {
    case Immich::HeaderOk:
        return QString();
    case Immich::HeaderNameInvalid:
        //% "Enter a header name without spaces or special characters"
        return qtTrId("immich_accounts-la-header_name_invalid");
    case Immich::HeaderValueInvalid:
        //% "The value can only contain Latin characters"
        return qtTrId("immich_accounts-la-header_value_invalid");
    case Immich::HeaderReserved:
        //% "This header is set by the app and cannot be changed"
        return qtTrId("immich_accounts-la-header_reserved");
    }
    return QString();
}

QString ImmichLogin::accountUserKey() const
{
    if (m_apiUrl.isEmpty() || m_userId.isEmpty()) {
        return QString();
    }
    return m_apiUrl.toString() + QLatin1Char('|') + m_userId;
}

QString ImmichLogin::normalizeServerAddress(const QString &address) const
{
    return Immich::normalizeServerUrl(address).toString();
}

QString ImmichLogin::generateDeviceId() const
{
    return QString::fromLatin1(Immich::randomBytes(16).toHex());
}

void ImmichLogin::cancel()
{
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply.clear();
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
        emit busyChanged();
    }
}

void ImmichLogin::setReply(QNetworkReply *reply)
{
    const bool wasBusy = busy();
    m_reply = reply;
    if (wasBusy != busy()) {
        emit busyChanged();
    }
}

void ImmichLogin::setError(const QString &error)
{
    if (m_errorString != error) {
        m_errorString = error;
        emit errorStringChanged();
    }
}

QNetworkReply *ImmichLogin::get(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", Immich::UserAgent);
    request.setRawHeader("Accept", "application/json");
    Immich::applyCustomHeaders(&request, m_customHeaders);
    // Qt copies every header to a redirect target, whatever its host, and
    // custom headers often hold proxy credentials: with them, redirects are
    // followed by hand and only within the server (see handleDiscoveryReply).
    request.setAttribute(QNetworkRequest::FollowRedirectsAttribute, m_customHeaders.isEmpty());
    QNetworkReply *reply = m_qnam.get(request);
    Immich::prepareReply(reply, m_ignoreSslErrors);
    return reply;
}

QNetworkReply *ImmichLogin::postJson(const QString &path, const QByteArray &json)
{
    QNetworkRequest request = Immich::createUnauthenticatedRequest(m_apiUrl, path, QUrlQuery(), m_customHeaders);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QByteArrayLiteral("application/json"));
    // See get(). Discovery already moved m_apiUrl to the redirected location.
    request.setAttribute(QNetworkRequest::FollowRedirectsAttribute, m_customHeaders.isEmpty());
    QNetworkReply *reply = m_qnam.post(request, json);
    Immich::prepareReply(reply, m_ignoreSslErrors);
    return reply;
}

QString ImmichLogin::replyError(QNetworkReply *reply, const QByteArray &body) const
{
    const QUrl target = reply && !m_customHeaders.isEmpty() ? redirectTarget(reply) : QUrl();
    if (!target.isEmpty()) {
        //: %1 is the address the server redirected to
        //% "The server redirected to %1. With custom headers, only redirects within the same server are followed."
        return qtTrId("immich_accounts-la-redirect_blocked").arg(target.toString(QUrl::RemoveQuery | QUrl::RemoveUserInfo));
    }
    return Immich::errorMessage(reply, body);
}

void ImmichLogin::resetServer()
{
    m_serverReady = false;
    m_wellKnownFound = false;
    m_serverUrl.clear();
    m_apiUrl.clear();
    m_serverVersion.clear();
    m_passwordLogin = true;
    m_oauth = false;
    m_oauthAutoLaunch = false;
    m_oauthButtonText.clear();
    m_loginPageMessage.clear();
    emit serverChanged();
}

// ---------------------------------------------------------------- discovery

void ImmichLogin::discover(const QString &address)
{
    cancel();
    setError(QString());
    resetServer();

    m_serverUrl = Immich::normalizeServerUrl(address);
    if (m_serverUrl.isEmpty()) {
        //% "Invalid server address"
        const QString error = qtTrId("immich_accounts-la-invalid_server_address");
        setError(error);
        emit discoveryFailed(error);
        return;
    }
    m_apiUrl = Immich::defaultApiUrl(m_serverUrl);
    emit serverChanged();
    discoveryStep(WellKnown);
}

void ImmichLogin::discoveryStep(DiscoveryStep step)
{
    QUrl url;
    switch (step) {
    case WellKnown:
        url = m_serverUrl;
        url.setPath(m_serverUrl.path() + QStringLiteral("/.well-known/immich"));
        break;
    case Ping:
        url = Immich::apiEndpoint(m_apiUrl, QStringLiteral("/server/ping"));
        break;
    case Version:
        url = Immich::apiEndpoint(m_apiUrl, QStringLiteral("/server/version"));
        break;
    case Features:
        url = Immich::apiEndpoint(m_apiUrl, QStringLiteral("/server/features"));
        break;
    case Config:
        url = Immich::apiEndpoint(m_apiUrl, QStringLiteral("/server/config"));
        break;
    }

    discoveryRequest(step, url, 0);
}

void ImmichLogin::discoveryRequest(DiscoveryStep step, const QUrl &url, int redirects)
{
    QNetworkReply *reply = get(url);
    setReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, step, reply, redirects]() {
        handleDiscoveryReply(step, reply, redirects);
    });
}

void ImmichLogin::handleDiscoveryReply(DiscoveryStep step, QNetworkReply *reply, int redirects)
{
    reply->deleteLater();
    if (m_reply != reply) {
        return;
    }
    setReply(nullptr);

    // Only set when Qt did not follow the redirect (custom headers set).
    const QUrl target = redirectTarget(reply);
    if (!target.isEmpty()) {
        const QUrl from = reply->url();
        const bool sameServer = target.host().compare(from.host(), Qt::CaseInsensitive) == 0;
        const bool downgrade = from.scheme() == QLatin1String("https") && target.scheme() != QLatin1String("https");
        if (sameServer && !downgrade && redirects < MaxRedirects) {
            discoveryRequest(step, target, redirects + 1);
            return;
        }
        qWarning() << "Immich: not following redirect to" << target.host() << "with custom headers";
    }

    const QByteArray body = reply->readAll();
    const bool ok = reply->error() == QNetworkReply::NoError && target.isEmpty();
    const QJsonObject obj = QJsonDocument::fromJson(body).object();

    switch (step) {
    case WellKnown: {
        // Optional; servers behind a sub path publish their API location here.
        const QString endpoint = obj.value(QStringLiteral("api")).toObject()
                .value(QStringLiteral("endpoint")).toString();
        if (ok && !endpoint.isEmpty()) {
            QUrl api = QUrl(endpoint);
            if (api.isRelative()) {
                api = m_serverUrl;
                QString path = m_serverUrl.path();
                api.setPath(path + (endpoint.startsWith(QLatin1Char('/')) ? endpoint : QLatin1Char('/') + endpoint));
            }
            QString path = api.path();
            while (path.endsWith(QLatin1Char('/'))) {
                path.chop(1);
            }
            api.setPath(path);
            m_apiUrl = api;
            m_wellKnownFound = true;
        }
        discoveryStep(Ping);
        return;
    }
    case Ping: {
        if (!ok || obj.value(QStringLiteral("res")).toString() != QLatin1String("pong")) {
            QString error;
            if (reply->error() == QNetworkReply::SslHandshakeFailedError) {
                //% "Secure connection to the server failed. If the server uses a self-signed certificate, enable 'Ignore SSL errors'."
                error = qtTrId("immich_accounts-la-ssl_error");
            } else if (ok || Immich::httpStatus(reply) == 404) {
                //% "No Immich server found at this address"
                error = qtTrId("immich_accounts-la-not_immich_server");
            } else {
                error = replyError(reply, body);
            }
            setError(error);
            emit discoveryFailed(error);
            return;
        }
        {
            // Follow e.g. an http -> https redirect for good: later POSTs
            // (login) would otherwise be turned into GETs by the redirect.
            const QUrl finalUrl = reply->url();
            const QString pingPath = QStringLiteral("/server/ping");
            if (finalUrl.isValid() && finalUrl.path().endsWith(pingPath)) {
                QUrl api = finalUrl;
                api.setQuery(QString());
                api.setPath(finalUrl.path().left(finalUrl.path().length() - pingPath.length()));
                if (api != m_apiUrl) {
                    if (api.host() == m_serverUrl.host()) {
                        m_serverUrl.setScheme(api.scheme());
                        m_serverUrl.setPort(api.port());
                    }
                    m_apiUrl = api;
                }
            }
        }
        discoveryStep(Version);
        return;
    }
    case Version: {
        if (ok) {
            m_serverVersion = QStringLiteral("%1.%2.%3")
                    .arg(obj.value(QStringLiteral("major")).toInt())
                    .arg(obj.value(QStringLiteral("minor")).toInt())
                    .arg(obj.value(QStringLiteral("patch")).toInt());
        }
        discoveryStep(Features);
        return;
    }
    case Features: {
        if (ok) {
            m_oauth = obj.value(QStringLiteral("oauth")).toBool();
            m_oauthAutoLaunch = obj.value(QStringLiteral("oauthAutoLaunch")).toBool();
            m_passwordLogin = obj.value(QStringLiteral("passwordLogin")).toBool(true);
        } else {
            // Unknown server API: offer everything and let the server decide.
            qWarning() << "Immich: /server/features failed:" << reply->errorString();
            m_oauth = true;
            m_passwordLogin = true;
        }
        discoveryStep(Config);
        return;
    }
    case Config: {
        if (ok) {
            m_oauthButtonText = obj.value(QStringLiteral("oauthButtonText")).toString();
            m_loginPageMessage = obj.value(QStringLiteral("loginPageMessage")).toString();
        }
        m_serverReady = true;
        emit serverChanged();
        emit oauthRedirectUriChanged();   // derived from the server address
        emit discovered();
        return;
    }
    }
}

// ---------------------------------------------------------------- login

void ImmichLogin::loginWithPassword(const QString &email, const QString &password)
{
    cancel();
    setError(QString());

    QJsonObject body;
    body.insert(QStringLiteral("email"), email.trimmed());
    body.insert(QStringLiteral("password"), password);

    QNetworkReply *reply = postJson(QStringLiteral("/auth/login"),
                                    QJsonDocument(body).toJson(QJsonDocument::Compact));
    setReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        handleLoginReply(reply, Immich::authTypeToString(Immich::SessionToken, false));
    });
}

void ImmichLogin::startOAuth()
{
    cancel();
    setError(QString());

    // PKCE (RFC 7636) + state. Servers without PKCE support ignore the extra fields.
    m_oauthState = Immich::base64Url(Immich::randomBytes(24));
    m_oauthCodeVerifier = Immich::base64Url(Immich::randomBytes(48));
    const QString challenge = Immich::base64Url(
                QCryptographicHash::hash(m_oauthCodeVerifier.toLatin1(), QCryptographicHash::Sha256));

    QJsonObject body;
    m_activeRedirectUri = oauthRedirectUri();
    body.insert(QStringLiteral("redirectUri"), m_activeRedirectUri);
    body.insert(QStringLiteral("state"), m_oauthState);
    body.insert(QStringLiteral("codeChallenge"), challenge);

    QNetworkReply *reply = postJson(QStringLiteral("/oauth/authorize"),
                                    QJsonDocument(body).toJson(QJsonDocument::Compact));
    setReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (m_reply != reply) {
            return;
        }
        setReply(nullptr);
        const QByteArray data = reply->readAll();
        const QString url = QJsonDocument::fromJson(data).object().value(QStringLiteral("url")).toString();
        if (reply->error() != QNetworkReply::NoError || url.isEmpty()) {
            QString error = replyError(reply, data);
            if (error.isEmpty()) {
                //% "The server did not return a sign-in address. Is OAuth enabled on the server?"
                error = qtTrId("immich_accounts-la-oauth_no_url");
            }
            setError(error);
            emit loginFailed(error);
            return;
        }
        emit oauthUrlReady(url);
    });
}

QString ImmichLogin::extractOAuthCallback(const QString &url) const
{
    if (url.isEmpty()) {
        return QString();
    }

    // Gecko shows an error page for schemes it cannot handle; the original
    // target is in its "u" query parameter.
    if (url.startsWith(QLatin1String("about:neterror")) || url.startsWith(QLatin1String("about:certerror"))) {
        const int q = url.indexOf(QLatin1Char('?'));
        if (q >= 0) {
            const QUrlQuery query(url.mid(q + 1));
            const QString inner = query.queryItemValue(QStringLiteral("u"), QUrl::FullyDecoded);
            if (!inner.isEmpty()) {
                return extractOAuthCallback(inner);
            }
        }
        return QString();
    }

    const QString redirectUri = m_activeRedirectUri.isEmpty() ? oauthRedirectUri() : m_activeRedirectUri;
    if (redirectUri.isEmpty()) {
        return QString();
    }
    const QString target = canonicalRedirect(stripQueryAndFragment(redirectUri)).toLower();
    const QString candidate = canonicalRedirect(url);
    if (!candidate.toLower().startsWith(target)) {
        return QString();
    }
    const QString rest = candidate.mid(target.size());
    if (!rest.isEmpty() && !rest.startsWith(QLatin1Char('?')) && !rest.startsWith(QLatin1Char('#'))) {
        return QString();   // e.g. "oauth-callback-something"
    }
    // Only the IdP's answer counts: the web callback page is also reached
    // without one (e.g. a plain redirect to the login page).
    const QUrlQuery query(QUrl(QStringLiteral("x:") + rest).query());
    if (!query.hasQueryItem(QStringLiteral("code")) && !query.hasQueryItem(QStringLiteral("error"))) {
        return QString();
    }
    // Rebuild with the exact redirect URI the server sent to the IdP: the server
    // derives redirect_uri for the token exchange from this URL.
    return stripQueryAndFragment(redirectUri) + rest;
}

void ImmichLogin::finishOAuth(const QString &callbackUrl)
{
    cancel();
    setError(QString());

    QJsonObject body;
    body.insert(QStringLiteral("url"), callbackUrl);
    if (!m_oauthState.isEmpty()) {
        body.insert(QStringLiteral("state"), m_oauthState);
    }
    if (!m_oauthCodeVerifier.isEmpty()) {
        body.insert(QStringLiteral("codeVerifier"), m_oauthCodeVerifier);
    }

    QNetworkReply *reply = postJson(QStringLiteral("/oauth/callback"),
                                    QJsonDocument(body).toJson(QJsonDocument::Compact));
    setReply(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        handleLoginReply(reply, Immich::authTypeToString(Immich::SessionToken, true));
    });
}

void ImmichLogin::handleLoginReply(QNetworkReply *reply, const QString &authType)
{
    reply->deleteLater();
    if (m_reply != reply) {
        return;
    }
    setReply(nullptr);

    const QByteArray data = reply->readAll();
    const QJsonObject obj = QJsonDocument::fromJson(data).object();
    const QString token = obj.value(QStringLiteral("accessToken")).toString();
    if (reply->error() != QNetworkReply::NoError || token.isEmpty()) {
        QString error = replyError(reply, data);
        if (error.isEmpty()) {
            //% "Sign in failed"
            error = qtTrId("immich_accounts-la-sign_in_failed");
        }
        setError(error);
        emit loginFailed(error);
        return;
    }

    m_oauthState.clear();
    m_oauthCodeVerifier.clear();
    m_accessToken = token;
    m_authType = authType;
    m_userId = obj.value(QStringLiteral("userId")).toString();
    m_userEmail = obj.value(QStringLiteral("userEmail")).toString();
    m_userName = obj.value(QStringLiteral("name")).toString();
    emit loggedIn();
}

void ImmichLogin::loginWithApiKey(const QString &apiKey)
{
    cancel();
    setError(QString());

    Immich::Auth auth;
    auth.apiUrl = m_apiUrl;
    auth.type = Immich::ApiKey;
    auth.secret = apiKey.trimmed();
    auth.ignoreSslErrors = m_ignoreSslErrors;
    auth.customHeaders = m_customHeaders;

    QNetworkReply *reply = m_qnam.get(Immich::createRequest(auth, QStringLiteral("/users/me")));
    Immich::prepareReply(reply, m_ignoreSslErrors);
    setReply(reply);
    const QString key = auth.secret;
    connect(reply, &QNetworkReply::finished, this, [this, reply, key]() {
        handleApiKeyReply(reply, key);
    });
}

void ImmichLogin::handleApiKeyReply(QNetworkReply *reply, const QString &apiKey)
{
    reply->deleteLater();
    if (m_reply != reply) {
        return;
    }
    setReply(nullptr);

    const QByteArray data = reply->readAll();
    const QJsonObject obj = QJsonDocument::fromJson(data).object();
    const QString id = obj.value(QStringLiteral("id")).toString();
    if (reply->error() != QNetworkReply::NoError || id.isEmpty()) {
        QString error = replyError(reply, data);
        if (error.isEmpty()) {
            //% "The API key was not accepted"
            error = qtTrId("immich_accounts-la-api_key_rejected");
        }
        setError(error);
        emit loginFailed(error);
        return;
    }

    m_accessToken = apiKey;
    m_authType = Immich::authTypeToString(Immich::ApiKey);
    m_userId = id;
    m_userEmail = obj.value(QStringLiteral("email")).toString();
    m_userName = obj.value(QStringLiteral("name")).toString();
    emit loggedIn();
}
