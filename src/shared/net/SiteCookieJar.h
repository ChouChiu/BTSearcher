// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QList>
#include <QNetworkCookie>
#include <QNetworkCookieJar>
#include <QString>

namespace btsearcher {

class SiteCookieJar : public QNetworkCookieJar {
    Q_OBJECT

public:
    explicit SiteCookieJar(QObject* parent = nullptr);
    ~SiteCookieJar() override = default;

    void importCookieHeader(const QString& domain, const QString& rawHeader);
    [[nodiscard]] QString exportCookieHeader(const QString& domain) const;
    void setCookieForDomain(const QString& domain, const QNetworkCookie& cookie);
    [[nodiscard]] bool hasCookie(const QString& domain, const QString& name) const;
    void clearDomain(const QString& domain);
    [[nodiscard]] QList<QNetworkCookie> cookiesForDomain(const QString& domain) const;

    [[nodiscard]] static QString normalizeDomain(const QString& domainOrUrl);

private:
    [[nodiscard]] static bool domainMatches(const QString& cookieDomain, const QString& targetDomain);
};

} // namespace btsearcher
