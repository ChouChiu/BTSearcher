// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/net/SiteCookieJar.h"

#include <QDateTime>
#include <QSet>
#include <QUrl>

namespace btsearcher {
namespace {

bool isCookieAttributeName(const QString& lowerName) {
    static const QSet<QString> kAttributes = {
        QStringLiteral("path"),
        QStringLiteral("domain"),
        QStringLiteral("expires"),
        QStringLiteral("max-age"),
        QStringLiteral("secure"),
        QStringLiteral("httponly"),
        QStringLiteral("samesite"),
        QStringLiteral("priority"),
        QStringLiteral("partitioned"),
    };
    return kAttributes.contains(lowerName);
}

} // namespace

SiteCookieJar::SiteCookieJar(QObject* parent)
    : QNetworkCookieJar(parent) {}

QString SiteCookieJar::normalizeDomain(const QString& domainOrUrl) {
    QString trimmed = domainOrUrl.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    if (trimmed.contains(QLatin1String("://"))) {
        const QUrl url(trimmed);
        if (!url.host().isEmpty()) {
            trimmed = url.host();
        }
    } else {
        const qsizetype slashPos = trimmed.indexOf(QLatin1Char('/'));
        if (slashPos >= 0) {
            trimmed = trimmed.left(slashPos);
        }
        const qsizetype colonPos = trimmed.indexOf(QLatin1Char(':'));
        if (colonPos >= 0) {
            trimmed = trimmed.left(colonPos);
        }
    }

    while (trimmed.startsWith(QLatin1Char('.'))) {
        trimmed.remove(0, 1);
    }
    return trimmed.toLower();
}

bool SiteCookieJar::domainMatches(const QString& cookieDomain, const QString& targetDomain) {
    const QString normCookie = normalizeDomain(cookieDomain);
    const QString normTarget = normalizeDomain(targetDomain);
    if (normCookie.isEmpty() || normTarget.isEmpty()) {
        return false;
    }
    if (normCookie == normTarget) {
        return true;
    }
    if (normTarget.endsWith(QLatin1Char('.') + normCookie)) {
        return true;
    }
    if (normCookie.endsWith(QLatin1Char('.') + normTarget)) {
        return true;
    }
    return false;
}

void SiteCookieJar::importCookieHeader(const QString& domain, const QString& rawHeader) {
    const QString normDomain = normalizeDomain(domain);
    if (normDomain.isEmpty()) {
        return;
    }

    QString header = rawHeader.trimmed();
    if (header.startsWith(QLatin1String("cookie:"), Qt::CaseInsensitive)) {
        header = header.mid(7).trimmed();
    }
    if (header.isEmpty()) {
        return;
    }

    const QStringList parts = header.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        const QString trimmed = part.trimmed();
        const qsizetype eqPos = trimmed.indexOf(QLatin1Char('='));
        if (eqPos <= 0) {
            continue;
        }
        const QString name = trimmed.left(eqPos).trimmed();
        const QString value = trimmed.mid(eqPos + 1).trimmed();
        if (name.isEmpty() || isCookieAttributeName(name.toLower())) {
            continue;
        }

        QNetworkCookie cookie(name.toUtf8(), value.toUtf8());
        cookie.setDomain(QLatin1Char('.') + normDomain);
        cookie.setPath(QStringLiteral("/"));
        setCookieForDomain(normDomain, cookie);
    }
}

QString SiteCookieJar::exportCookieHeader(const QString& domain) const {
    const QList<QNetworkCookie> cookies = cookiesForDomain(domain);
    QStringList pairs;
    pairs.reserve(cookies.size());

    QSet<QByteArray> seenNames;
    for (const QNetworkCookie& cookie : cookies) {
        if (seenNames.contains(cookie.name())) {
            continue;
        }
        seenNames.insert(cookie.name());
        pairs.append(QString::fromUtf8(cookie.name()) + QLatin1Char('=') + QString::fromUtf8(cookie.value()));
    }
    return pairs.join(QStringLiteral("; "));
}

void SiteCookieJar::setCookieForDomain(const QString& domain, const QNetworkCookie& cookie) {
    const QString normDomain = normalizeDomain(domain);
    if (normDomain.isEmpty() || cookie.name().isEmpty()) {
        return;
    }

    QNetworkCookie normalized = cookie;
    if (normalized.domain().trimmed().isEmpty()) {
        normalized.setDomain(QLatin1Char('.') + normDomain);
    }
    if (normalized.path().trimmed().isEmpty()) {
        normalized.setPath(QStringLiteral("/"));
    }

    const QList<QNetworkCookie> existing = allCookies();
    for (const QNetworkCookie& current : existing) {
        if (current.name() == normalized.name()
            && normalizeDomain(current.domain()) == normalizeDomain(normalized.domain())
            && current.path() == normalized.path()) {
            deleteCookie(current);
        }
    }

    insertCookie(normalized);
}

bool SiteCookieJar::hasCookie(const QString& domain, const QString& name) const {
    if (name.isEmpty()) {
        return false;
    }
    const QByteArray targetName = name.toUtf8();
    const QList<QNetworkCookie> cookies = cookiesForDomain(domain);
    for (const QNetworkCookie& cookie : cookies) {
        if (cookie.name() == targetName) {
            return true;
        }
    }
    return false;
}

void SiteCookieJar::clearDomain(const QString& domain) {
    const QString normDomain = normalizeDomain(domain);
    if (normDomain.isEmpty()) {
        return;
    }

    const QList<QNetworkCookie> existing = allCookies();
    for (const QNetworkCookie& cookie : existing) {
        if (domainMatches(cookie.domain(), normDomain)) {
            deleteCookie(cookie);
        }
    }
}

QList<QNetworkCookie> SiteCookieJar::cookiesForDomain(const QString& domain) const {
    const QString normDomain = normalizeDomain(domain);
    if (normDomain.isEmpty()) {
        return {};
    }

    const QDateTime now = QDateTime::currentDateTimeUtc();
    QList<QNetworkCookie> matched;
    const QList<QNetworkCookie> existing = allCookies();
    for (const QNetworkCookie& cookie : existing) {
        if (!cookie.isSessionCookie() && cookie.expirationDate().isValid() && cookie.expirationDate() < now) {
            continue;
        }
        if (domainMatches(cookie.domain(), normDomain)) {
            matched.append(cookie);
        }
    }
    return matched;
}

} // namespace btsearcher
