// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SiteConfig.h"
#include "shared/net/HttpClient.h"
#include "shared/security/CredentialStore.h"

#include <QList>
#include <QNetworkCookie>
#include <QObject>
#include <QString>
#include <QUrl>

#include <expected>
#include <functional>
#include <optional>

namespace btsearcher {

struct CaptchaChallenge {
    QString capSid;
    QString capCodeField;
    QUrl imageUrl;

    bool operator==(const CaptchaChallenge&) const = default;
};

struct LoginResult {
    bool authenticated = false;
    QString message;
    std::optional<CaptchaChallenge> captcha;
};

class AuthService : public QObject {
    Q_OBJECT

public:
    AuthService(HttpClient& http, CredentialStore& credentials, QObject* parent = nullptr);
    ~AuthService() override = default;

    void restoreSavedSessions(const QList<SiteConfig>& sites);

    [[nodiscard]] std::expected<void, QString> saveManualCookies(const QString& siteId, const QString& baseUrl,
                                                                 const QString& rawCookieHeader);

    [[nodiscard]] std::expected<void, QString> saveWebCookies(const QString& siteId, const QString& baseUrl,
                                                              const QList<QNetworkCookie>& cookies,
                                                              const QString& userAgent = {});

    [[nodiscard]] std::expected<void, QString> clearSession(const QString& siteId, const QString& baseUrl);

    [[nodiscard]] bool hasSessionCookie(const QString& siteId, const QString& baseUrl) const;

    void loginRuTracker(const SiteConfig& site, const QString& username, const QString& password,
                        const std::optional<CaptchaChallenge>& solvedCaptcha, const QString& captchaCode,
                        QObject* context, std::function<void(std::expected<LoginResult, QString>)> callback);

    void verifyRuTrackerSession(const SiteConfig& site, QObject* context,
                                std::function<void(std::expected<bool, QString>)> callback);

    [[nodiscard]] static std::optional<CaptchaChallenge> detectRuTrackerCaptcha(const QString& decodedHtml,
                                                                                const QString& baseUrl);

    [[nodiscard]] static bool detectRuTrackerLoggedIn(const QString& decodedHtml);

    [[nodiscard]] static QString cookieSecretKey(const QString& siteId);
    [[nodiscard]] static QString userAgentSecretKey(const QString& siteId);

private:
    [[nodiscard]] static QString stripTrailingSlash(const QString& url);
    [[nodiscard]] static QUrl buildRuTrackerUrl(const QString& baseUrl, const QString& path);
    [[nodiscard]] static QByteArray buildRuTrackerLoginBody(const QString& username, const QString& password,
                                                            const std::optional<CaptchaChallenge>& solvedCaptcha,
                                                            const QString& captchaCode);
    [[nodiscard]] static QString extractRuTrackerErrorMessage(const QString& decodedHtml);

    HttpClient& m_http;
    CredentialStore& m_credentials;
};

} // namespace btsearcher
