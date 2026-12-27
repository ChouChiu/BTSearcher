// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"

#include <QByteArray>
#include <QMap>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QObject>
#include <QString>
#include <QUrl>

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
    int timeoutMs = 0;
    std::optional<bool> proxyOverride;
    bool followRedirects = true;
};

using HttpCallback = std::function<void(std::expected<HttpResponse, QString>)>;

class HttpClient : public QObject {
    Q_OBJECT

public:
    using MockTransport = std::function<std::optional<HttpResponse>(const QUrl&, const RequestOptions&)>;

    explicit HttpClient(QObject* parent = nullptr);
    ~HttpClient() override;

    QNetworkReply* get(const QUrl& url, const RequestOptions& options, QObject* context, HttpCallback callback);

    QNetworkReply* postJson(const QUrl& url, const QByteArray& jsonBody, const RequestOptions& options,
                            QObject* context, HttpCallback callback);

    void setGlobalProxy(const ProxyConfig& proxy);
    [[nodiscard]] ProxyConfig globalProxy() const;
    void setDefaultTimeoutMs(int timeoutMs);
    [[nodiscard]] int defaultTimeoutMs() const noexcept;

    void setMockTransport(MockTransport transport);
    [[nodiscard]] bool hasMockTransport() const noexcept;

private:
    [[nodiscard]] QNetworkAccessManager* selectManager(const RequestOptions& options) const noexcept;
    [[nodiscard]] int resolveTimeoutMs(const RequestOptions& options) const noexcept;
    [[nodiscard]] QNetworkRequest buildRequest(const QUrl& url, const RequestOptions& options) const;
    void attachReplyHandlers(QNetworkReply* reply, int timeoutMs, QObject* context, HttpCallback callback);
    void dispatchMockRequest(const QUrl& url, const RequestOptions& options, QObject* context, HttpCallback callback);
    [[nodiscard]] static bool detectCloudflareOrBlocked(int statusCode, const QMap<QByteArray, QByteArray>& headers,
                                                        const QByteArray& body);

    int m_defaultTimeoutMs = 15000;
    ProxyConfig m_globalProxy;
    MockTransport m_mockTransport;
    QNetworkAccessManager* m_systemNam = nullptr;
    QNetworkAccessManager* m_directNam = nullptr;
    QNetworkAccessManager* m_proxiedNam = nullptr;
};

} // namespace btsearcher
