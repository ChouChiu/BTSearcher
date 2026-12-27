// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QDateTime>
#include <QList>
#include <QMap>
#include <QMetaType>
#include <QString>

#include <optional>

namespace btsearcher {

enum class ProxyType { Http, Socks5 };

struct ProxyConfig {
    bool enabled = false;
    ProxyType type = ProxyType::Http;
    QString host;
    int port = 0;
    QString username;
    QString password;

    bool operator==(const ProxyConfig&) const = default;
};

struct SiteConfig {
    QString id;
    QString displayName;
    QString baseUrl;
    QString defaultBaseUrl;
    bool enabled = true;
    bool requiresAuth = false;
    bool isNsfw = false;
    bool useProxyOverride = false;
    bool proxyEnabled = true;
    QString apiKey;
    bool isTorznab = false;
    QMap<QString, QString> customHeaders;

    [[nodiscard]] QString effectiveBaseUrl() const {
        const QString custom = baseUrl.trimmed();
        return !custom.isEmpty() ? custom : defaultBaseUrl.trimmed();
    }

    [[nodiscard]] std::optional<bool> proxyOverrideOption() const noexcept {
        return useProxyOverride ? std::optional<bool>(proxyEnabled) : std::nullopt;
    }

    bool operator==(const SiteConfig&) const = default;
};

struct AppSettings {
    QList<SiteConfig> sites;
    QList<SiteConfig> torznabSites;
    ProxyConfig proxy;
    QString tmdbApiKey;
    QString omdbApiKey;
    QString language = QStringLiteral("zh_CN");
    QString theme = QStringLiteral("system");
    int maxResultsPerProvider = 50;
    int requestTimeoutMs = 15000;
    int disclaimerAcceptedVersion = 0;
    QDateTime disclaimerAcceptedAt;

    bool operator==(const AppSettings&) const = default;
};

} // namespace btsearcher

Q_DECLARE_METATYPE(btsearcher::ProxyType)
Q_DECLARE_METATYPE(btsearcher::ProxyConfig)
Q_DECLARE_METATYPE(btsearcher::SiteConfig)
Q_DECLARE_METATYPE(btsearcher::AppSettings)
