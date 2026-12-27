// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/net/HttpClient.h"

#include <QMetaObject>
#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QNetworkRequest>
#include <QPointer>
#include <QTimer>

#include <algorithm>
#include <memory>
#include <utility>

namespace btsearcher {
namespace {

constexpr const char* kDefaultUserAgent =
    "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";

} // namespace

HttpClient::HttpClient(QObject* parent)
    : QObject(parent), m_systemNam(new QNetworkAccessManager(this)), m_directNam(new QNetworkAccessManager(this)),
      m_proxiedNam(new QNetworkAccessManager(this)) {
    QNetworkProxyFactory::setUseSystemConfiguration(true);

    m_systemNam->setProxy(QNetworkProxy(QNetworkProxy::DefaultProxy));
    m_directNam->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    m_proxiedNam->setProxy(QNetworkProxy(QNetworkProxy::DefaultProxy));
}

HttpClient::~HttpClient() {
    delete m_proxiedNam;
    m_proxiedNam = nullptr;
    delete m_directNam;
    m_directNam = nullptr;
    delete m_systemNam;
    m_systemNam = nullptr;
}

void HttpClient::setGlobalProxy(const ProxyConfig& proxy) {
    m_globalProxy = proxy;

    if (!proxy.host.trimmed().isEmpty() && proxy.port > 0) {
        const auto type = (proxy.type == ProxyType::Socks5) ? QNetworkProxy::Socks5Proxy : QNetworkProxy::HttpProxy;
        const auto port = static_cast<quint16>(std::clamp(proxy.port, 0, 65535));
        QNetworkProxy netProxy(type, proxy.host.trimmed(), port, proxy.username, proxy.password);
        m_proxiedNam->setProxy(netProxy);
    } else {
        m_proxiedNam->setProxy(QNetworkProxy(QNetworkProxy::DefaultProxy));
    }
}

ProxyConfig HttpClient::globalProxy() const {
    return m_globalProxy;
}

void HttpClient::setDefaultTimeoutMs(int timeoutMs) {
    m_defaultTimeoutMs = std::clamp(timeoutMs, 1000, 120000);
}

int HttpClient::defaultTimeoutMs() const noexcept {
    return m_defaultTimeoutMs;
}

void HttpClient::setMockTransport(MockTransport transport) {
    m_mockTransport = std::move(transport);
}

bool HttpClient::hasMockTransport() const noexcept {
    return static_cast<bool>(m_mockTransport);
}

int HttpClient::resolveTimeoutMs(const RequestOptions& options) const noexcept {
    return options.timeoutMs > 0 ? options.timeoutMs : m_defaultTimeoutMs;
}

QNetworkAccessManager* HttpClient::selectManager(const RequestOptions& options) const noexcept {
    if (options.proxyOverride.has_value() && !*options.proxyOverride) {
        return m_directNam;
    }

    const bool hasProxyEndpoint = !m_globalProxy.host.trimmed().isEmpty() && m_globalProxy.port > 0;
    if ((options.proxyOverride.value_or(false) || m_globalProxy.enabled) && hasProxyEndpoint) {
        return m_proxiedNam;
    }

    return m_systemNam;
}

QNetworkRequest HttpClient::buildRequest(const QUrl& url, const RequestOptions& options) const {
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, options.followRedirects
                                                                       ? QNetworkRequest::NoLessSafeRedirectPolicy
                                                                       : QNetworkRequest::ManualRedirectPolicy);
    const int timeoutMs = resolveTimeoutMs(options);
    if (timeoutMs > 0) {
        request.setTransferTimeout(timeoutMs);
    }

    bool hasUserAgent = false;
    for (auto it = options.headers.cbegin(); it != options.headers.cend(); ++it) {
        if (it.key().compare("user-agent", Qt::CaseInsensitive) == 0) {
            hasUserAgent = true;
        }
        request.setRawHeader(it.key(), it.value());
    }

    if (!hasUserAgent) {
        request.setRawHeader("User-Agent", QByteArray(kDefaultUserAgent));
    }
    return request;
}

bool HttpClient::detectCloudflareOrBlocked(int statusCode, const QMap<QByteArray, QByteArray>& headers,
                                           const QByteArray& body) {
    const QByteArray cfMitigated = headers.value("cf-mitigated").toLower();
    if (cfMitigated.contains("challenge")) {
        return true;
    }

    if (statusCode != 403 && statusCode != 503 && statusCode != 429) {
        return false;
    }

    const QByteArray server = headers.value("server").toLower();
    const QByteArray lowerBody = body.left(65536).toLower();

    const bool hasChallengeMarker = lowerBody.contains("just a moment") ||
                                    lowerBody.contains("cf-browser-verification") ||
                                    lowerBody.contains("challenge-platform") || lowerBody.contains("_cf_chl_opt") ||
                                    lowerBody.contains("attention required! | cloudflare") ||
                                    lowerBody.contains("ddos-guard") || lowerBody.contains("checking your browser");

    if (hasChallengeMarker) {
        return true;
    }

    return (server.contains("cloudflare") || server.contains("ddos-guard")) &&
           (statusCode == 403 || statusCode == 503) && lowerBody.contains("<html");
}

void HttpClient::dispatchMockRequest(const QUrl& url, const RequestOptions& options, QObject* context,
                                     HttpCallback callback) {
    std::optional<HttpResponse> mocked = m_mockTransport(url, options);
    const bool hasContext = (context != nullptr);
    QPointer<QObject> contextGuard(context);

    QMetaObject::invokeMethod(
        this,
        [url, mocked = std::move(mocked), hasContext, contextGuard, cb = std::move(callback)]() mutable {
            if ((hasContext && contextGuard.isNull()) || !cb) {
                return;
            }
            if (!mocked.has_value()) {
                cb(std::unexpected(QStringLiteral("No mock response for URL: %1").arg(url.toString())));
                return;
            }

            HttpResponse response = std::move(*mocked);
            if (response.finalUrl.isEmpty()) {
                response.finalUrl = url;
            }

            QMap<QByteArray, QByteArray> normalizedHeaders;
            for (auto it = response.headers.cbegin(); it != response.headers.cend(); ++it) {
                normalizedHeaders.insert(it.key().toLower(), it.value());
            }
            response.headers = std::move(normalizedHeaders);

            if (response.statusCode == 0 && !response.errorString.isEmpty()) {
                cb(std::unexpected(response.errorString));
                return;
            }

            response.isCloudflareOrBlocked =
                response.isCloudflareOrBlocked ||
                detectCloudflareOrBlocked(response.statusCode, response.headers, response.body);

            cb(std::move(response));
        },
        Qt::QueuedConnection);
}

void HttpClient::attachReplyHandlers(QNetworkReply* reply, int timeoutMs, QObject* context, HttpCallback callback) {
    const bool hasContext = (context != nullptr);
    QPointer<QObject> contextGuard(context);
    auto timedOut = std::make_shared<bool>(false);
    auto completed = std::make_shared<bool>(false);

    QTimer* timer = nullptr;
    if (timeoutMs > 0) {
        timer = new QTimer(reply);
        timer->setSingleShot(true);
        QObject::connect(timer, &QTimer::timeout, reply, [reply, timedOut]() {
            *timedOut = true;
            if (reply->isRunning()) {
                reply->abort();
            }
        });
        timer->start(timeoutMs);
    }

    if (hasContext) {
        QObject* const lifetimeOwner = context;
        QObject::connect(lifetimeOwner, &QObject::destroyed, reply, [reply, completed]() {
            *completed = true;
            if (reply->isRunning()) {
                reply->abort();
            }
        });
    }

    QObject::connect(reply, &QNetworkReply::finished, reply,
                     [reply, timer, hasContext, contextGuard, timedOut, completed, cb = std::move(callback)]() mutable {
                         if (timer) {
                             timer->stop();
                         }
                         const bool alreadyHandled = *completed;
                         *completed = true;
                         reply->deleteLater();

                         if (alreadyHandled || (hasContext && contextGuard.isNull()) || !cb) {
                             return;
                         }

                         const QVariant statusVar = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
                         const int statusCode = statusVar.isValid() ? statusVar.toInt() : 0;

                         if (*timedOut && statusCode == 0) {
                             cb(std::unexpected(QStringLiteral("Request timed out")));
                             return;
                         }

                         if (reply->error() != QNetworkReply::NoError && statusCode == 0) {
                             cb(std::unexpected(reply->errorString()));
                             return;
                         }

                         HttpResponse response;
                         response.statusCode = statusCode;
                         response.body = reply->readAll();
                         response.finalUrl = reply->url();

                         const auto rawHeaders = reply->rawHeaderPairs();
                         for (const auto& pair : rawHeaders) {
                             response.headers.insert(pair.first.toLower(), pair.second);
                         }

                         if (reply->error() != QNetworkReply::NoError) {
                             response.errorString = reply->errorString();
                         }
                         response.isCloudflareOrBlocked =
                             detectCloudflareOrBlocked(response.statusCode, response.headers, response.body);

                         cb(std::move(response));
                     });
}

QNetworkReply* HttpClient::get(const QUrl& url, const RequestOptions& options, QObject* context,
                               HttpCallback callback) {
    if (m_mockTransport) {
        dispatchMockRequest(url, options, context, std::move(callback));
        return nullptr;
    }

    QNetworkAccessManager* manager = selectManager(options);
    QNetworkRequest request = buildRequest(url, options);
    QNetworkReply* reply = manager->get(request);
    attachReplyHandlers(reply, resolveTimeoutMs(options), context, std::move(callback));
    return reply;
}

QNetworkReply* HttpClient::postJson(const QUrl& url, const QByteArray& jsonBody, const RequestOptions& options,
                                    QObject* context, HttpCallback callback) {
    RequestOptions effectiveOptions = options;
    bool hasContentType = false;
    for (auto it = effectiveOptions.headers.cbegin(); it != effectiveOptions.headers.cend(); ++it) {
        if (it.key().compare("content-type", Qt::CaseInsensitive) == 0) {
            hasContentType = true;
            break;
        }
    }
    if (!hasContentType) {
        effectiveOptions.headers.insert("Content-Type", "application/json");
    }

    if (m_mockTransport) {
        dispatchMockRequest(url, effectiveOptions, context, std::move(callback));
        return nullptr;
    }

    QNetworkAccessManager* manager = selectManager(effectiveOptions);
    QNetworkRequest request = buildRequest(url, effectiveOptions);
    QNetworkReply* reply = manager->post(request, jsonBody);
    attachReplyHandlers(reply, resolveTimeoutMs(effectiveOptions), context, std::move(callback));
    return reply;
}

} // namespace btsearcher
