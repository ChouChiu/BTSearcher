// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/net/HttpClient.h"

#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QNetworkRequest>
#include <QPointer>
#include <QTimer>

#include <algorithm>
#include <memory>

namespace btsearcher {
namespace {

constexpr const char* kDefaultUserAgent =
    "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";

} // namespace

HttpClient::HttpClient(QObject* parent)
    : QObject(parent), m_cookieJar(new SiteCookieJar(this)), m_systemNam(new QNetworkAccessManager(this)),
      m_directNam(new QNetworkAccessManager(this)), m_proxiedNam(new QNetworkAccessManager(this)) {
    QNetworkProxyFactory::setUseSystemConfiguration(true);

    m_systemNam->setProxy(QNetworkProxy(QNetworkProxy::DefaultProxy));
    m_directNam->setProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    m_proxiedNam->setProxy(QNetworkProxy(QNetworkProxy::DefaultProxy));

    m_systemNam->setCookieJar(m_cookieJar);
    m_directNam->setCookieJar(m_cookieJar);
    m_proxiedNam->setCookieJar(m_cookieJar);
    // Keep ownership exclusively on HttpClient so no NAM deletes the shared jar prematurely.
    m_cookieJar->setParent(this);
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

int HttpClient::resolveTimeoutMs(const RequestOptions& options) const noexcept {
    return options.timeoutMs > 0 ? options.timeoutMs : m_defaultTimeoutMs;
}

SiteCookieJar* HttpClient::cookieJar() const noexcept {
    return m_cookieJar;
}

void HttpClient::setDomainUserAgent(const QString& domain, const QString& userAgent) {
    const QString normDomain = SiteCookieJar::normalizeDomain(domain);
    if (normDomain.isEmpty()) {
        return;
    }

    const QString trimmedUa = userAgent.trimmed();
    if (trimmedUa.isEmpty()) {
        m_domainUserAgents.remove(normDomain);
    } else {
        m_domainUserAgents.insert(normDomain, trimmedUa);
    }
}

QString HttpClient::domainUserAgent(const QString& domain) const {
    const QString normDomain = SiteCookieJar::normalizeDomain(domain);
    if (normDomain.isEmpty()) {
        return {};
    }

    if (const auto exactIt = m_domainUserAgents.constFind(normDomain); exactIt != m_domainUserAgents.cend()) {
        return exactIt.value();
    }

    QString bestMatch;
    qsizetype bestLength = -1;
    for (auto it = m_domainUserAgents.cbegin(); it != m_domainUserAgents.cend(); ++it) {
        if (SiteCookieJar::domainMatches(it.key(), normDomain) && it.key().size() > bestLength) {
            bestLength = it.key().size();
            bestMatch = it.value();
        }
    }
    return bestMatch;
}

void HttpClient::clearDomainUserAgent(const QString& domain) {
    const QString normDomain = SiteCookieJar::normalizeDomain(domain);
    if (normDomain.isEmpty()) {
        return;
    }

    for (auto it = m_domainUserAgents.begin(); it != m_domainUserAgents.end();) {
        if (SiteCookieJar::domainMatches(it.key(), normDomain)) {
            it = m_domainUserAgents.erase(it);
        } else {
            ++it;
        }
    }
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
        const QString domainUa = domainUserAgent(url.host());
        request.setRawHeader("User-Agent", domainUa.isEmpty() ? QByteArray(kDefaultUserAgent) : domainUa.toUtf8());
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
    QNetworkAccessManager* manager = selectManager(options);
    QNetworkRequest request = buildRequest(url, options);
    QNetworkReply* reply = manager->get(request);
    attachReplyHandlers(reply, resolveTimeoutMs(options), context, std::move(callback));
    return reply;
}

QNetworkReply* HttpClient::postForm(const QUrl& url, const QUrlQuery& formData, const RequestOptions& options,
                                    QObject* context, HttpCallback callback) {
    return postForm(url, formData.toString(QUrl::FullyEncoded).toUtf8(), options, context, std::move(callback));
}

QNetworkReply* HttpClient::postForm(const QUrl& url, const QByteArray& encodedFormBody, const RequestOptions& options,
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
        effectiveOptions.headers.insert("Content-Type", "application/x-www-form-urlencoded");
    }

    QNetworkAccessManager* manager = selectManager(effectiveOptions);
    QNetworkRequest request = buildRequest(url, effectiveOptions);
    QNetworkReply* reply = manager->post(request, encodedFormBody);
    attachReplyHandlers(reply, resolveTimeoutMs(effectiveOptions), context, std::move(callback));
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

    QNetworkAccessManager* manager = selectManager(effectiveOptions);
    QNetworkRequest request = buildRequest(url, effectiveOptions);
    QNetworkReply* reply = manager->post(request, jsonBody);
    attachReplyHandlers(reply, resolveTimeoutMs(effectiveOptions), context, std::move(callback));
    return reply;
}

} // namespace btsearcher
