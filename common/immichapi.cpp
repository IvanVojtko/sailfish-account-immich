/*
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "immichapi.h"

#include <QFile>
#include <QJsonObject>
#include <QJsonArray>
#include <QNetworkReply>
#include <QDateTime>

namespace Immich {

const QString ProviderName = QStringLiteral("immich");
const QString ImagesServiceName = QStringLiteral("immich-images");
const QString UploadServiceName = QStringLiteral("immich-upload");
const QString SharingServiceName = QStringLiteral("immich-sharing");

const QString ServerAddressKey = QStringLiteral("server_address");
const QString ApiUrlKey = QStringLiteral("api_url");
const QString AuthTypeKey = QStringLiteral("auth_type");
const QString UserIdKey = QStringLiteral("user_id");
const QString IgnoreSslErrorsKey = QStringLiteral("ignore_ssl_errors");

const QString AccountUserKey = QStringLiteral("immich_user_key");
const QString DeviceIdKey = QStringLiteral("immich_device_id");

const QString DefaultOAuthRedirectUri = QStringLiteral("app.immich:///oauth-callback");
const QByteArray UserAgent = QByteArrayLiteral("Immich-SailfishOS/1.0 (Linux; SailfishOS)");

QString authTypeToString(AuthType type, bool viaOAuth)
{
    if (type == ApiKey) {
        return QStringLiteral("apikey");
    }
    return viaOAuth ? QStringLiteral("oauth") : QStringLiteral("password");
}

AuthType authTypeFromString(const QString &value)
{
    return value == QLatin1String("apikey") ? ApiKey : SessionToken;
}

Auth Auth::fromCredentials(const QString &secret, const QVariantMap &serviceSettings)
{
    Auth auth;
    auth.secret = secret;
    auth.type = authTypeFromString(serviceSettings.value(AuthTypeKey).toString());
    auth.ignoreSslErrors = serviceSettings.value(IgnoreSslErrorsKey).toBool();

    const QString apiUrl = serviceSettings.value(ApiUrlKey).toString();
    if (!apiUrl.isEmpty()) {
        auth.apiUrl = QUrl(apiUrl);
    } else {
        auth.apiUrl = defaultApiUrl(normalizeServerUrl(serviceSettings.value(ServerAddressKey).toString()));
    }
    return auth;
}

QUrl normalizeServerUrl(const QString &input)
{
    QString text = input.trimmed();
    if (text.isEmpty()) {
        return QUrl();
    }
    if (!text.contains(QStringLiteral("://"))) {
        text.prepend(QStringLiteral("https://"));
    }

    QUrl url(text, QUrl::TolerantMode);
    if (!url.isValid() || url.host().isEmpty()) {
        return QUrl();
    }
    url.setQuery(QString());
    url.setFragment(QString());

    QString path = url.path();
    while (path.endsWith(QLatin1Char('/'))) {
        path.chop(1);
    }
    if (path.endsWith(QLatin1String("/api"))) {
        path.chop(4);
    }
    url.setPath(path);
    return url;
}

QUrl defaultApiUrl(const QUrl &serverUrl)
{
    if (serverUrl.isEmpty()) {
        return QUrl();
    }
    QUrl url(serverUrl);
    url.setPath(serverUrl.path() + QStringLiteral("/api"));
    return url;
}

QUrl apiEndpoint(const QUrl &apiUrl, const QString &path, const QUrlQuery &query)
{
    QUrl url(apiUrl);
    QString base = url.path();
    while (base.endsWith(QLatin1Char('/'))) {
        base.chop(1);
    }
    url.setPath(base + (path.startsWith(QLatin1Char('/')) ? path : QLatin1Char('/') + path));
    if (!query.isEmpty()) {
        url.setQuery(query);
    }
    return url;
}

void applyAuth(QNetworkRequest *request, const Auth &auth)
{
    if (auth.secret.isEmpty()) {
        return;
    }
    // Qt copies all headers to a redirect target, whatever its host: never
    // follow redirects with credentials attached.
    request->setAttribute(QNetworkRequest::FollowRedirectsAttribute, false);
    if (auth.type == ApiKey) {
        request->setRawHeader("x-api-key", auth.secret.toUtf8());
    } else {
        request->setRawHeader("Authorization", QByteArrayLiteral("Bearer ") + auth.secret.toUtf8());
    }
}

QNetworkRequest createUnauthenticatedRequest(const QUrl &apiUrl, const QString &path, const QUrlQuery &query)
{
    QNetworkRequest request(apiEndpoint(apiUrl, path, query));
    request.setRawHeader("User-Agent", UserAgent);
    request.setRawHeader("Accept", "application/json");
    request.setAttribute(QNetworkRequest::FollowRedirectsAttribute, true);
    return request;
}

QNetworkRequest createRequest(const Auth &auth, const QString &path, const QUrlQuery &query)
{
    QNetworkRequest request = createUnauthenticatedRequest(auth.apiUrl, path, query);
    applyAuth(&request, auth);
    return request;
}

void prepareReply(QNetworkReply *reply, bool ignoreSslErrors)
{
    if (ignoreSslErrors && reply) {
        QObject::connect(reply, &QNetworkReply::sslErrors, reply, [reply](const QList<QSslError> &) {
            reply->ignoreSslErrors();
        });
    }
}

int httpStatus(QNetworkReply *reply)
{
    return reply ? reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() : 0;
}

QString errorMessage(QNetworkReply *reply, const QByteArray &body)
{
    const QJsonDocument doc = QJsonDocument::fromJson(body);
    if (doc.isObject()) {
        const QJsonValue message = doc.object().value(QStringLiteral("message"));
        if (message.isString() && !message.toString().isEmpty()) {
            return message.toString();
        }
        if (message.isArray()) {
            QStringList parts;
            for (const QJsonValue &v : message.toArray()) {
                parts.append(v.toString());
            }
            if (!parts.isEmpty()) {
                return parts.join(QStringLiteral("; "));
            }
        }
    }
    if (!reply) {
        return QString();
    }
    const int status = httpStatus(reply);
    if (reply->error() != QNetworkReply::NoError) {
        return status > 0
                ? QStringLiteral("%1 (HTTP %2)").arg(reply->errorString()).arg(status)
                : reply->errorString();
    }
    return status >= 400 ? QStringLiteral("HTTP %1").arg(status) : QString();
}

QJsonDocument parseJson(const QByteArray &body, QString *error)
{
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(body, &parseError);
    if (error) {
        *error = parseError.error == QJsonParseError::NoError ? QString() : parseError.errorString();
    }
    return doc;
}

QByteArray randomBytes(int count)
{
    QByteArray result;
    QFile urandom(QStringLiteral("/dev/urandom"));
    if (urandom.open(QIODevice::ReadOnly)) {
        result = urandom.read(count);
    }
    if (result.size() != count) {
        // Should never happen on Linux; fall back to qrand so we never return
        // an empty value, but this is not cryptographically strong.
        qsrand(uint(QDateTime::currentMSecsSinceEpoch()));
        result.resize(count);
        for (int i = 0; i < count; ++i) {
            result[i] = char(qrand() & 0xff);
        }
    }
    return result;
}

QString base64Url(const QByteArray &data)
{
    return QString::fromLatin1(data.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

}
