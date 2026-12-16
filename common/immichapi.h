/*
 * SPDX-License-Identifier: BSD-3-Clause
 *
 * Shared helpers for talking to an Immich server: account/config keys,
 * URL normalisation, authenticated request construction and error parsing.
 * Used by the account settings plugin, the Buteo sync plugins, the Gallery
 * extension and the Transfer Engine plugin.
 */

#ifndef IMMICH_API_H
#define IMMICH_API_H

#include <QByteArray>
#include <QJsonDocument>
#include <QNetworkRequest>
#include <QString>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantMap>

class QNetworkReply;

namespace Immich {

// accounts&sso names
extern const QString ProviderName;            // "immich"
extern const QString ImagesServiceName;       // "immich-images"
extern const QString UploadServiceName;       // "immich-upload"
extern const QString SharingServiceName;      // "immich-sharing"

// Per-service configuration keys (written to every service at account creation)
extern const QString ServerAddressKey;        // "server_address": base URL as typed/normalised, e.g. https://photos.example.org
extern const QString ApiUrlKey;               // "api_url": resolved API root, e.g. https://photos.example.org/api
extern const QString AuthTypeKey;             // "auth_type": "password" | "oauth" | "apikey"
extern const QString UserIdKey;               // "user_id": Immich user UUID
extern const QString IgnoreSslErrorsKey;      // "ignore_ssl_errors": bool

// Global (account level) configuration keys
extern const QString AccountUserKey;          // "immich_user_key": "<api_url>|<user_id>", used to detect duplicates
extern const QString DeviceIdKey;             // "immich_device_id": stable id used for uploads from this phone

// The Immich mobile app's redirect URI. Not used by default: the Gecko
// WebView cannot observe navigations to custom schemes.
extern const QString DefaultOAuthRedirectUri; // "app.immich:///oauth-callback"
extern const QByteArray UserAgent;

enum AuthType {
    SessionToken,   // token from /auth/login or /oauth/callback, sent as Bearer
    ApiKey          // user created API key, sent as x-api-key
};

QString authTypeToString(AuthType type, bool viaOAuth = false);
AuthType authTypeFromString(const QString &value);

struct Auth
{
    QUrl apiUrl;              // ends with /api (no trailing slash)
    AuthType type = SessionToken;
    QString secret;           // session token or API key
    bool ignoreSslErrors = false;

    bool isValid() const { return apiUrl.isValid() && !apiUrl.isEmpty() && !secret.isEmpty(); }

    // Build from the values returned by AccountAuthenticator (password == secret).
    static Auth fromCredentials(const QString &secret, const QVariantMap &serviceSettings);
};

// Accepts "photos.example.org", "http://host:2283/", "https://host/api", ...
// Returns scheme://host[:port][/path] without trailing slash or trailing "/api".
QUrl normalizeServerUrl(const QString &input);

// Appends "/api" to a normalised server URL.
QUrl defaultApiUrl(const QUrl &serverUrl);

// Joins apiUrl and an API path such as "/server/ping".
QUrl apiEndpoint(const QUrl &apiUrl, const QString &path, const QUrlQuery &query = QUrlQuery());

// Request with user agent, JSON accept header and (if auth is set) auth header.
QNetworkRequest createRequest(const Auth &auth, const QString &path, const QUrlQuery &query = QUrlQuery());
QNetworkRequest createUnauthenticatedRequest(const QUrl &apiUrl, const QString &path, const QUrlQuery &query = QUrlQuery());
void applyAuth(QNetworkRequest *request, const Auth &auth);

// Connects sslErrors -> ignoreSslErrors() when requested.
void prepareReply(QNetworkReply *reply, bool ignoreSslErrors);

int httpStatus(QNetworkReply *reply);

// Human readable error for a finished reply: uses Immich's {"message": ...} body
// when present, otherwise the network error string.
QString errorMessage(QNetworkReply *reply, const QByteArray &body);

QJsonDocument parseJson(const QByteArray &body, QString *error = nullptr);

// Random bytes from /dev/urandom (Qt 5.6 has no QRandomGenerator).
QByteArray randomBytes(int count);
QString base64Url(const QByteArray &data);

}

#endif // IMMICH_API_H
