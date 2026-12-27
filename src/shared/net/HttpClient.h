// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"
#include "shared/net/SiteCookieJar.h"

#include <QByteArray>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QUrlQuery>

#include <expected>
#include <functional>
#include <optional>

namespace btsearcher {

struct HttpResponse {
    int statusCode = 0;
    QByteArray body;
    QUrl finalUrl;
    QMap<QByteArray, QByteArray> headers;
    QString errorString;
    bool isCloudflareOrBlocked = false;

    [[nodiscard]] bool isSuccess() const noexcept {
        return errorString.isEmpty() && statusCode >= 200 && statusCode < 300 && !isCloudflareOrBlocked;
    }

    [[nodiscard]] QByteArray header(const QByteArray& name) const { return headers.value(name.toLower()); }
};

struct RequestOptions {
    QMap<QByteArray, QByteArray> headers;
    // 0 or negative inherits HttpClient::defaultTimeoutMs().
    int timeoutMs = 0;
    std::optional<bool> proxyOverride;
    bool followRedirects = true;
};

using HttpCallback = std::function<void(std::expected<HttpResponse, QString>)>;

class HttpClient : public QObject {
    Q_OBJECT

public:
    explicit HttpClient(QObject* parent = nullptr);
    ~HttpClient() override;

    QNetworkReply* get(const QUrl& url, const RequestOptions& options, QObject* context, HttpCallback callback);

    QNetworkReply* postForm(const QUrl& url, const QUrlQuery& formData, const RequestOptions& options, QObject* context,
                            HttpCallback callback);

    QNetworkReply* postForm(const QUrl& url, const QByteArray& encodedFormBody, const RequestOptions& options,
                            QObject* context, HttpCallback callback);

    QNetworkReply* postJson(const QUrl& url, const QByteArray& jsonBody, const RequestOptions& options,
                            QObject* context, HttpCallback callback);

    void setGlobalProxy(const ProxyConfig& proxy);
    [[nodiscard]] ProxyConfig globalProxy() const;
    void setDefaultTimeoutMs(int timeoutMs);
    [[nodiscard]] int defaultTimeoutMs() const noexcept;
    [[nodiscard]] SiteCookieJar* cookieJar() const noexcept;

    void setDomainUserAgent(const QString& domain, const QString& userAgent);
    [[nodiscard]] QString domainUserAgent(const QString& domain) const;
    void clearDomainUserAgent(const QString& domain);

private:
    [[nodiscard]] QNetworkAccessManager* selectManager(const RequestOptions& options) const noexcept;
    [[nodiscard]] int resolveTimeoutMs(const RequestOptions& options) const noexcept;
    [[nodiscard]] QNetworkRequest buildRequest(const QUrl& url, const RequestOptions& options) const;
    void attachReplyHandlers(QNetworkReply* reply, int timeoutMs, QObject* context, HttpCallback callback);
    [[nodiscard]] static bool detectCloudflareOrBlocked(int statusCode, const QMap<QByteArray, QByteArray>& headers,
                                                        const QByteArray& body);

    int m_defaultTimeoutMs = 15000;
    ProxyConfig m_globalProxy;
    QMap<QString, QString> m_domainUserAgents;
    SiteCookieJar* m_cookieJar = nullptr;
    QNetworkAccessManager* m_systemNam = nullptr;
    QNetworkAccessManager* m_directNam = nullptr;
    QNetworkAccessManager* m_proxiedNam = nullptr;
};

} // namespace btsearcher
