// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/auth/AuthService.h"

#include "shared/encoding/Cp1251Codec.h"
#include "shared/net/HtmlDocument.h"
#include "shared/net/SiteCookieJar.h"

#include <QPointer>

namespace btsearcher {
namespace {

constexpr const char* kRuTrackerSiteId = "rutracker";
constexpr const char* kRuTrackerSessionCookie = "bb_session";

QUrl resolveImageUrl(const QString& rawSrc, const QString& baseUrl) {
    const QString src = rawSrc.trimmed();
    if (src.isEmpty()) {
        return {};
    }

    QString normalizedBase = baseUrl.trimmed();
    while (normalizedBase.endsWith(QLatin1Char('/'))) {
        normalizedBase.chop(1);
    }

    QUrl base(normalizedBase.isEmpty() ? QString() : normalizedBase + QStringLiteral("/forum/login.php"));
    if (src.startsWith(QLatin1String("//"))) {
        const QString scheme = base.isValid() && !base.scheme().isEmpty() ? base.scheme() : QStringLiteral("https");
        return QUrl(scheme + QLatin1Char(':') + src);
    }

    QUrl parsed(src);
    if (parsed.isRelative() && base.isValid()) {
        return base.resolved(parsed);
    }
    return parsed;
}

} // namespace

AuthService::AuthService(HttpClient& http, CredentialStore& credentials, QObject* parent)
    : QObject(parent), m_http(http), m_credentials(credentials) {}

QString AuthService::cookieSecretKey(const QString& siteId) {
    return QStringLiteral("cookies/%1").arg(siteId.trimmed());
}

QString AuthService::userAgentSecretKey(const QString& siteId) {
    return QStringLiteral("useragent/%1").arg(siteId.trimmed());
}

QString AuthService::stripTrailingSlash(const QString& url) {
    QString trimmed = url.trimmed();
    while (trimmed.endsWith(QLatin1Char('/'))) {
        trimmed.chop(1);
    }
    return trimmed;
}

QUrl AuthService::buildRuTrackerUrl(const QString& baseUrl, const QString& path) {
    const QString base = stripTrailingSlash(baseUrl);
    if (base.isEmpty()) {
        return {};
    }
    if (path.startsWith(QLatin1Char('/'))) {
        return QUrl(base + path);
    }
    return QUrl(base + QLatin1Char('/') + path);
}

QByteArray AuthService::buildRuTrackerLoginBody(const QString& username, const QString& password,
                                                const std::optional<CaptchaChallenge>& solvedCaptcha,
                                                const QString& captchaCode) {
    QByteArray body;
    body.reserve(256);

    body.append("login_username=");
    body.append(Cp1251Codec::percentEncodeCp1251(username, true));
    body.append("&login_password=");
    body.append(Cp1251Codec::percentEncodeCp1251(password, true));
    body.append("&login=");
    body.append(Cp1251Codec::percentEncodeCp1251(QStringLiteral("Вход"), true));
    body.append("&redirect=index.php");

    if (solvedCaptcha.has_value()) {
        if (!solvedCaptcha->capSid.trimmed().isEmpty()) {
            body.append("&cap_sid=");
            body.append(Cp1251Codec::percentEncodeCp1251(solvedCaptcha->capSid.trimmed(), true));
        }
        const QString codeField = solvedCaptcha->capCodeField.trimmed().isEmpty()
                                      ? QStringLiteral("cap_code")
                                      : solvedCaptcha->capCodeField.trimmed();
        body.append('&');
        body.append(codeField.toUtf8());
        body.append('=');
        body.append(Cp1251Codec::percentEncodeCp1251(captchaCode.trimmed(), true));
    }

    return body;
}

QString AuthService::extractRuTrackerErrorMessage(const QString& decodedHtml) {
    const HtmlDocument doc = HtmlDocument::parse(decodedHtml);
    if (!doc.isValid()) {
        return {};
    }

    // RuTracker commonly displays login error banners in <h4 class="warnColor1 ..."> or <div class="mrg_16">
    const QList<HtmlNode> h4Nodes = doc.findByTag(QStringLiteral("h4"));
    for (const HtmlNode& node : h4Nodes) {
        if (node.hasClass(QStringLiteral("warnColor1")) || node.hasClass(QStringLiteral("mrg_16"))) {
            const QString text = node.trimmedText();
            if (!text.isEmpty()) {
                return text;
            }
        }
    }

    const QList<HtmlNode> warnNodes = doc.findByClass(QStringLiteral("warnColor1"));
    for (const HtmlNode& node : warnNodes) {
        const QString text = node.trimmedText();
        if (!text.isEmpty()) {
            return text;
        }
    }

    return {};
}

void AuthService::restoreSavedSessions(const QList<SiteConfig>& sites) {
    SiteCookieJar* jar = m_http.cookieJar();
    if (!jar) {
        return;
    }

    for (const SiteConfig& site : sites) {
        if (site.id.trimmed().isEmpty()) {
            continue;
        }
        const QString domain = SiteCookieJar::normalizeDomain(site.effectiveBaseUrl());
        if (domain.isEmpty()) {
            continue;
        }

        const auto secret = m_credentials.readSecret(cookieSecretKey(site.id));
        if (secret.has_value() && !secret->trimmed().isEmpty()) {
            jar->importCookieHeader(domain, *secret);
        }

        const auto ua = m_credentials.readSecret(userAgentSecretKey(site.id));
        if (ua.has_value() && !ua->trimmed().isEmpty()) {
            m_http.setDomainUserAgent(domain, ua->trimmed());
        }
    }
}

std::expected<void, QString> AuthService::saveManualCookies(const QString& siteId, const QString& baseUrl,
                                                            const QString& rawCookieHeader) {
    if (siteId.trimmed().isEmpty()) {
        return std::unexpected(tr("Site identifier cannot be empty."));
    }
    const QString domain = SiteCookieJar::normalizeDomain(baseUrl);
    if (domain.isEmpty()) {
        return std::unexpected(tr("Site base URL is invalid."));
    }
    if (rawCookieHeader.trimmed().isEmpty()) {
        return std::unexpected(tr("Cookie header cannot be empty."));
    }

    SiteCookieJar* jar = m_http.cookieJar();
    if (!jar) {
        return std::unexpected(tr("HTTP cookie jar is unavailable."));
    }

    jar->clearDomain(domain);
    jar->importCookieHeader(domain, rawCookieHeader);
    const QString exported = jar->exportCookieHeader(domain);
    if (exported.isEmpty()) {
        return std::unexpected(tr("No valid cookies were found in the provided header."));
    }

    return m_credentials.writeSecret(cookieSecretKey(siteId), exported);
}

std::expected<void, QString> AuthService::saveWebCookies(const QString& siteId, const QString& baseUrl,
                                                         const QList<QNetworkCookie>& cookies,
                                                         const QString& userAgent) {
    if (siteId.trimmed().isEmpty()) {
        return std::unexpected(tr("Site identifier cannot be empty."));
    }
    const QString domain = SiteCookieJar::normalizeDomain(baseUrl);
    if (domain.isEmpty()) {
        return std::unexpected(tr("Site base URL is invalid."));
    }
    if (cookies.isEmpty()) {
        return std::unexpected(tr("No cookies were captured."));
    }

    SiteCookieJar* jar = m_http.cookieJar();
    if (!jar) {
        return std::unexpected(tr("HTTP cookie jar is unavailable."));
    }

    jar->clearDomain(domain);
    for (const QNetworkCookie& cookie : cookies) {
        jar->setCookieForDomain(domain, cookie);
    }

    const QString exported = jar->exportCookieHeader(domain);
    if (exported.isEmpty()) {
        return std::unexpected(tr("No valid cookies matched domain %1.").arg(domain));
    }

    if (auto cookieRes = m_credentials.writeSecret(cookieSecretKey(siteId), exported); !cookieRes.has_value()) {
        return cookieRes;
    }

    const QString trimmedUa = userAgent.trimmed();
    if (!trimmedUa.isEmpty()) {
        m_http.setDomainUserAgent(domain, trimmedUa);
        if (auto uaRes = m_credentials.writeSecret(userAgentSecretKey(siteId), trimmedUa); !uaRes.has_value()) {
            return uaRes;
        }
    }

    return {};
}

std::expected<void, QString> AuthService::clearSession(const QString& siteId, const QString& baseUrl) {
    if (siteId.trimmed().isEmpty()) {
        return std::unexpected(tr("Site identifier cannot be empty."));
    }

    const QString domain = SiteCookieJar::normalizeDomain(baseUrl);
    if (!domain.isEmpty()) {
        if (SiteCookieJar* jar = m_http.cookieJar()) {
            jar->clearDomain(domain);
        }
        m_http.clearDomainUserAgent(domain);
    }

    auto cookieRes = m_credentials.deleteSecret(cookieSecretKey(siteId));
    auto uaRes = m_credentials.deleteSecret(userAgentSecretKey(siteId));
    if (!cookieRes.has_value()) {
        return cookieRes;
    }
    return uaRes;
}

bool AuthService::hasSessionCookie(const QString& siteId, const QString& baseUrl) const {
    const SiteCookieJar* jar = m_http.cookieJar();
    if (!jar) {
        return false;
    }

    const QString domain = SiteCookieJar::normalizeDomain(baseUrl);
    if (domain.isEmpty()) {
        return false;
    }

    if (siteId.compare(QLatin1String(kRuTrackerSiteId), Qt::CaseInsensitive) == 0) {
        return jar->hasCookie(domain, QString::fromLatin1(kRuTrackerSessionCookie));
    }

    return !jar->cookiesForDomain(domain).isEmpty();
}

std::optional<CaptchaChallenge> AuthService::detectRuTrackerCaptcha(const QString& decodedHtml,
                                                                    const QString& baseUrl) {
    if (decodedHtml.trimmed().isEmpty()) {
        return std::nullopt;
    }

    const HtmlDocument doc = HtmlDocument::parse(decodedHtml);
    if (!doc.isValid()) {
        return std::nullopt;
    }

    QString capSid;
    QString capCodeField;

    const QList<HtmlNode> inputs = doc.findByTag(QStringLiteral("input"));
    for (const HtmlNode& input : inputs) {
        const QString name = input.attr(QStringLiteral("name")).trimmed();
        if (name.isEmpty()) {
            continue;
        }
        if (name.compare(QLatin1String("cap_sid"), Qt::CaseInsensitive) == 0) {
            capSid = input.attr(QStringLiteral("value")).trimmed();
        } else if (name.startsWith(QLatin1String("cap_code"), Qt::CaseInsensitive)) {
            capCodeField = name;
        }
    }

    if (capSid.isEmpty() && capCodeField.isEmpty()) {
        return std::nullopt;
    }

    if (capCodeField.isEmpty()) {
        capCodeField = QStringLiteral("cap_code");
    }

    QUrl imageUrl;
    const QList<HtmlNode> images = doc.findByTag(QStringLiteral("img"));
    for (const HtmlNode& img : images) {
        const QString src = img.attr(QStringLiteral("src")).trimmed();
        if (src.isEmpty()) {
            continue;
        }
        const QString lowerSrc = src.toLower();
        const QString lowerAlt = img.attr(QStringLiteral("alt")).toLower();
        const QString lowerId = img.attr(QStringLiteral("id")).toLower();
        const QString lowerCls = img.attr(QStringLiteral("class")).toLower();

        const bool matchesCaptcha = lowerSrc.contains(QLatin1String("captcha")) ||
                                    (!capSid.isEmpty() && src.contains(capSid, Qt::CaseInsensitive)) ||
                                    lowerAlt.contains(QLatin1String("captcha")) ||
                                    lowerId.contains(QLatin1String("captcha")) ||
                                    lowerCls.contains(QLatin1String("captcha"));

        if (matchesCaptcha) {
            imageUrl = resolveImageUrl(src, baseUrl);
            break;
        }
    }

    CaptchaChallenge challenge;
    challenge.capSid = std::move(capSid);
    challenge.capCodeField = std::move(capCodeField);
    challenge.imageUrl = std::move(imageUrl);
    return challenge;
}

bool AuthService::detectRuTrackerLoggedIn(const QString& decodedHtml) {
    if (decodedHtml.trimmed().isEmpty()) {
        return false;
    }

    const HtmlDocument doc = HtmlDocument::parse(decodedHtml);
    if (!doc.isValid()) {
        return false;
    }

    if (doc.findById(QStringLiteral("logged-in-username")).isValid()) {
        return true;
    }

    if (doc.findById(QStringLiteral("logout-form")).isValid()) {
        return true;
    }

    bool hasLoginFormInput = false;
    const QList<HtmlNode> inputs = doc.findByTag(QStringLiteral("input"));
    for (const HtmlNode& input : inputs) {
        const QString name = input.attr(QStringLiteral("name")).trimmed();
        if (name.compare(QLatin1String("logout"), Qt::CaseInsensitive) == 0) {
            return true;
        }
        if (name.compare(QLatin1String("login_username"), Qt::CaseInsensitive) == 0 ||
            name.compare(QLatin1String("login_password"), Qt::CaseInsensitive) == 0) {
            hasLoginFormInput = true;
        }
    }

    bool hasProfileOrPmLink = false;
    const QList<HtmlNode> links = doc.findByTag(QStringLiteral("a"));
    for (const HtmlNode& link : links) {
        const QString href = link.attr(QStringLiteral("href")).toLower();
        const QString onclick = link.attr(QStringLiteral("onclick")).toLower();

        if (href.contains(QLatin1String("logout=1")) ||
            (href.contains(QLatin1String("login.php")) && href.contains(QLatin1String("logout"))) ||
            onclick.contains(QLatin1String("logout"))) {
            return true;
        }

        if (href.contains(QLatin1String("profile.php?mode=viewprofile")) ||
            href.contains(QLatin1String("privmsg.php"))) {
            hasProfileOrPmLink = true;
        }
    }

    if (hasLoginFormInput) {
        return false;
    }

    return hasProfileOrPmLink;
}

void AuthService::loginRuTracker(const SiteConfig& site, const QString& username, const QString& password,
                                 const std::optional<CaptchaChallenge>& solvedCaptcha, const QString& captchaCode,
                                 QObject* context, std::function<void(std::expected<LoginResult, QString>)> callback) {
    if (!callback) {
        return;
    }

    if (username.trimmed().isEmpty() || password.isEmpty()) {
        callback(std::unexpected(tr("Username and password are required.")));
        return;
    }

    const QString baseUrl = site.effectiveBaseUrl();
    const QUrl loginUrl = buildRuTrackerUrl(baseUrl, QStringLiteral("/forum/login.php"));
    if (!loginUrl.isValid()) {
        callback(std::unexpected(tr("Invalid RuTracker base URL.")));
        return;
    }

    const QString domain = SiteCookieJar::normalizeDomain(baseUrl);
    const QString siteId = site.id.trimmed().isEmpty() ? QString::fromLatin1(kRuTrackerSiteId) : site.id.trimmed();

    RequestOptions options;
    options.proxyOverride = site.proxyOverrideOption();
    options.followRedirects = true;
    options.headers.insert("Referer", loginUrl.toEncoded());
    if (!loginUrl.scheme().isEmpty() && !loginUrl.host().isEmpty()) {
        QUrl origin;
        origin.setScheme(loginUrl.scheme());
        origin.setHost(loginUrl.host());
        if (loginUrl.port() > 0) {
            origin.setPort(loginUrl.port());
        }
        options.headers.insert("Origin", origin.toEncoded());
    }
    for (auto it = site.customHeaders.cbegin(); it != site.customHeaders.cend(); ++it) {
        options.headers.insert(it.key().toUtf8(), it.value().toUtf8());
    }

    const QByteArray formBody = buildRuTrackerLoginBody(username, password, solvedCaptcha, captchaCode);

    QPointer<AuthService> self(this);
    m_http.postForm(
        loginUrl, formBody, options, context,
        [self, siteId, baseUrl, domain, cb = std::move(callback)](std::expected<HttpResponse, QString> resp) mutable {
            if (!resp.has_value()) {
                cb(std::unexpected(resp.error()));
                return;
            }
            if (resp->isCloudflareOrBlocked) {
                cb(std::unexpected(tr("Request was blocked by anti-bot protection. Please try Browser Login or check "
                                      "your proxy settings.")));
                return;
            }

            const QString decodedHtml = Cp1251Codec::decode(resp->body);

            if (auto captcha = detectRuTrackerCaptcha(decodedHtml, baseUrl); captcha.has_value()) {
                LoginResult result;
                result.authenticated = false;
                result.message = tr("Verification code (CAPTCHA) is required to complete login.");
                result.captcha = std::move(captcha);
                cb(std::move(result));
                return;
            }

            const bool htmlLoggedIn = detectRuTrackerLoggedIn(decodedHtml);
            const bool cookiePresent =
                self && self->m_http.cookieJar() &&
                self->m_http.cookieJar()->hasCookie(domain, QString::fromLatin1(kRuTrackerSessionCookie));
            const bool finalIsLoginPage =
                resp->finalUrl.path().contains(QLatin1String("login.php"), Qt::CaseInsensitive);

            if (htmlLoggedIn || (cookiePresent && !finalIsLoginPage)) {
                if (self && self->m_http.cookieJar()) {
                    const QString exported = self->m_http.cookieJar()->exportCookieHeader(domain);
                    if (!exported.isEmpty()) {
                        if (const auto saveRes = self->m_credentials.writeSecret(cookieSecretKey(siteId), exported);
                            !saveRes.has_value()) {
                            // Session remains active in memory even if secret persistence fails.
                        }
                    }
                }
                LoginResult result;
                result.authenticated = true;
                result.message = tr("Successfully authenticated with RuTracker.");
                cb(std::move(result));
                return;
            }

            const QString serverMessage = extractRuTrackerErrorMessage(decodedHtml);
            LoginResult result;
            result.authenticated = false;
            result.message = serverMessage.isEmpty()
                                 ? tr("Authentication failed. Please check your username and password.")
                                 : serverMessage;
            cb(std::move(result));
        });
}

void AuthService::verifyRuTrackerSession(const SiteConfig& site, QObject* context,
                                         std::function<void(std::expected<bool, QString>)> callback) {
    if (!callback) {
        return;
    }

    const QString baseUrl = site.effectiveBaseUrl();
    const QUrl checkUrl = buildRuTrackerUrl(baseUrl, QStringLiteral("/forum/index.php"));
    if (!checkUrl.isValid()) {
        callback(std::unexpected(tr("Invalid RuTracker base URL.")));
        return;
    }

    RequestOptions options;
    options.proxyOverride = site.proxyOverrideOption();
    options.followRedirects = true;
    for (auto it = site.customHeaders.cbegin(); it != site.customHeaders.cend(); ++it) {
        options.headers.insert(it.key().toUtf8(), it.value().toUtf8());
    }

    m_http.get(
        checkUrl, options, context, [cb = std::move(callback)](std::expected<HttpResponse, QString> resp) mutable {
            if (!resp.has_value()) {
                cb(std::unexpected(resp.error()));
                return;
            }
            if (resp->isCloudflareOrBlocked) {
                cb(std::unexpected(
                    tr("Request was blocked by anti-bot protection. Please check your proxy or use Browser Login.")));
                return;
            }

            const QString decodedHtml = Cp1251Codec::decode(resp->body);
            cb(detectRuTrackerLoggedIn(decodedHtml));
        });
}

} // namespace btsearcher
