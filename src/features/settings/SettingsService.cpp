// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/SettingsService.h"

#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QSet>
#include <QSettings>
#include <QUrl>

#include <algorithm>
#include <memory>

namespace btsearcher {
namespace {

constexpr const char* kTmdbApiKeySecret = "api/tmdb";
constexpr const char* kOmdbApiKeySecret = "api/omdb";
constexpr const char* kProxyPasswordSecret = "proxy/password";
constexpr const char* kRuTrackerUsernameSecret = "auth/rutracker/username";
constexpr const char* kRuTrackerPasswordSecret = "auth/rutracker/password";

std::unique_ptr<QSettings> makeQSettings(const QString& customIniPath) {
    if (!customIniPath.trimmed().isEmpty()) {
        return std::make_unique<QSettings>(customIniPath, QSettings::IniFormat);
    }
    return std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("BTSearcher"),
                                       QStringLiteral("BTSearcher"));
}

SiteConfig makeBuiltInSite(const QString& id, const QString& displayName, const QString& defaultBaseUrl,
                           bool requiresAuth = false) {
    SiteConfig site;
    site.id = id;
    site.displayName = displayName;
    site.baseUrl = defaultBaseUrl;
    site.defaultBaseUrl = defaultBaseUrl;
    site.enabled = true;
    site.requiresAuth = requiresAuth;
    site.useProxyOverride = false;
    site.proxyEnabled = true;
    site.isTorznab = false;
    return site;
}

} // namespace

SettingsService::SettingsService(CredentialStore& credentials, QString customIniPath, QObject* parent)
    : QObject(parent), m_credentials(credentials), m_customIniPath(std::move(customIniPath)) {
    m_current = load();
}

QList<SiteConfig> SettingsService::defaultSiteConfigs() {
    return {
        makeBuiltInSite(QStringLiteral("rutracker"), QStringLiteral("RuTracker"),
                        QStringLiteral("https://rutracker.org"), true),
        makeBuiltInSite(QStringLiteral("piratebay"), QStringLiteral("The Pirate Bay"),
                        QStringLiteral("https://apibay.org"), false),
        makeBuiltInSite(QStringLiteral("yts"), QStringLiteral("YTS"), QStringLiteral("https://movies-api.accel.li"),
                        false),
        makeBuiltInSite(QStringLiteral("1337x"), QStringLiteral("1337x"), QStringLiteral("https://1337x.to"), false),
        makeBuiltInSite(QStringLiteral("eztv"), QStringLiteral("EZTV"), QStringLiteral("https://eztvx.to"), false),
        makeBuiltInSite(QStringLiteral("nyaa"), QStringLiteral("Nyaa"), QStringLiteral("https://nyaa.si"), false),
        makeBuiltInSite(QStringLiteral("mikan"), QStringLiteral("Mikan"), QStringLiteral("https://mikanani.me"), false),
        makeBuiltInSite(QStringLiteral("dmhy"), QStringLiteral("DMHY (\u52a8\u6f2b\u82b1\u56ed)"),
                        QStringLiteral("https://share.dmhy.org"), false),
        makeBuiltInSite(QStringLiteral("acgnx"), QStringLiteral("AcgnX (\u672b\u65e5\u52a8\u6f2b)"),
                        QStringLiteral("https://share.acgnx.se"), false),
        makeBuiltInSite(QStringLiteral("animegarden"), QStringLiteral("AnimeGarden"),
                        QStringLiteral("https://api.animes.garden"), false),
        makeBuiltInSite(QStringLiteral("libgen"), QStringLiteral("LibGen"), QStringLiteral("https://libgen.is"), false),
        makeBuiltInSite(QStringLiteral("archive_org"), QStringLiteral("Internet Archive"),
                        QStringLiteral("https://archive.org"), false),
        makeBuiltInSite(QStringLiteral("fitgirl"), QStringLiteral("FitGirl Repacks"),
                        QStringLiteral("https://fitgirl-repacks.site"), false),
        makeBuiltInSite(QStringLiteral("byrutgame"), QStringLiteral("ByrutGame"),
                        QStringLiteral("https://byrutgame.org"), false),
        makeBuiltInSite(QStringLiteral("dodi"), QStringLiteral("DODI Repacks"),
                        QStringLiteral("https://dodi-repacks.site"), false),
        makeBuiltInSite(QStringLiteral("knaben"), QStringLiteral("Knaben"), QStringLiteral("https://api.knaben.org"),
                        false),
        makeBuiltInSite(QStringLiteral("torrents_csv"), QStringLiteral("Torrents-CSV"),
                        QStringLiteral("https://torrents-csv.com"), false),
        makeBuiltInSite(QStringLiteral("solidtorrents"), QStringLiteral("SolidTorrents"),
                        QStringLiteral("https://solidtorrents.to"), false),
    };
}

QString SettingsService::torznabApiKeySecret(const QString& siteId) {
    return QStringLiteral("torznab/%1/apiKey").arg(siteId.trimmed());
}

void SettingsService::writeOrDeleteSecret(const QString& key, const QString& value) {
    if (value.isEmpty()) {
        if (const auto res = m_credentials.deleteSecret(key); !res.has_value()) {
            // Best-effort secret deletion.
        }
    } else {
        if (const auto res = m_credentials.writeSecret(key, value); !res.has_value()) {
            // Best-effort secret persistence.
        }
    }
}

QString SettingsService::readSecretOrEmpty(const QString& key) const {
    const auto result = m_credentials.readSecret(key);
    return result.has_value() ? *result : QString();
}

AppSettings SettingsService::load() {
    auto qs = makeQSettings(m_customIniPath);

    AppSettings settings;
    settings.language = qs->value(QStringLiteral("general/language"), QStringLiteral("zh_CN")).toString();
    settings.theme = qs->value(QStringLiteral("general/theme"), QStringLiteral("system")).toString();
    settings.maxResultsPerProvider =
        std::clamp(qs->value(QStringLiteral("general/maxResultsPerProvider"), 50).toInt(), 10, 200);
    settings.requestTimeoutMs =
        std::clamp(qs->value(QStringLiteral("general/requestTimeoutMs"), 15000).toInt(), 1000, 120000);

    settings.disclaimerAcceptedVersion = qs->value(QStringLiteral("disclaimer/acceptedVersion"), 0).toInt();
    const QString acceptedAtIso = qs->value(QStringLiteral("disclaimer/acceptedAt")).toString();
    if (!acceptedAtIso.isEmpty()) {
        settings.disclaimerAcceptedAt = QDateTime::fromString(acceptedAtIso, Qt::ISODate);
    }

    settings.proxy.enabled = qs->value(QStringLiteral("proxy/enabled"), false).toBool();
    const QString proxyTypeStr = qs->value(QStringLiteral("proxy/type"), QStringLiteral("http")).toString().toLower();
    settings.proxy.type = (proxyTypeStr == QLatin1String("socks5")) ? ProxyType::Socks5 : ProxyType::Http;
    settings.proxy.host = qs->value(QStringLiteral("proxy/host")).toString().trimmed();
    settings.proxy.port = std::clamp(qs->value(QStringLiteral("proxy/port"), 0).toInt(), 0, 65535);
    settings.proxy.username = qs->value(QStringLiteral("proxy/username")).toString();
    settings.proxy.password = readSecretOrEmpty(QString::fromLatin1(kProxyPasswordSecret));

    settings.tmdbApiKey = readSecretOrEmpty(QString::fromLatin1(kTmdbApiKeySecret));
    settings.omdbApiKey = readSecretOrEmpty(QString::fromLatin1(kOmdbApiKeySecret));

    QList<SiteConfig> builtInSites = defaultSiteConfigs();
    qs->beginGroup(QStringLiteral("sites"));
    if (qs->childGroups().contains(QStringLiteral("annas_archive"))) {
        qs->remove(QStringLiteral("annas_archive"));
    }
    for (SiteConfig& site : builtInSites) {
        qs->beginGroup(site.id);
        QString savedBaseUrl = qs->value(QStringLiteral("baseUrl"), site.defaultBaseUrl).toString().trimmed();
        if (site.id == QLatin1String("yts") && !savedBaseUrl.isEmpty()) {
            const QString host = QUrl(savedBaseUrl).host().toLower();
            if (host == QLatin1String("yts.mx") || host == QLatin1String("www.yts.mx")) {
                savedBaseUrl = site.defaultBaseUrl;
                qs->setValue(QStringLiteral("baseUrl"), savedBaseUrl);
            }
        }
        site.baseUrl = savedBaseUrl.isEmpty() ? site.defaultBaseUrl : savedBaseUrl;
        site.enabled = qs->value(QStringLiteral("enabled"), site.enabled).toBool();
        site.useProxyOverride = qs->value(QStringLiteral("useProxyOverride"), false).toBool();
        site.proxyEnabled = qs->value(QStringLiteral("proxyEnabled"), true).toBool();

        qs->beginGroup(QStringLiteral("customHeaders"));
        const QStringList headerKeys = qs->childKeys();
        for (const QString& headerKey : headerKeys) {
            site.customHeaders.insert(headerKey, qs->value(headerKey).toString());
        }
        qs->endGroup();

        qs->endGroup();
    }
    qs->endGroup();
    settings.sites = std::move(builtInSites);

    const int torznabCount = qs->beginReadArray(QStringLiteral("torznab"));
    settings.torznabSites.reserve(torznabCount);
    for (int i = 0; i < torznabCount; ++i) {
        qs->setArrayIndex(i);
        SiteConfig torznab;
        torznab.id = qs->value(QStringLiteral("id")).toString().trimmed();
        torznab.displayName = qs->value(QStringLiteral("displayName")).toString().trimmed();
        torznab.baseUrl = qs->value(QStringLiteral("baseUrl")).toString().trimmed();
        torznab.defaultBaseUrl = torznab.baseUrl;
        torznab.enabled = qs->value(QStringLiteral("enabled"), true).toBool();
        torznab.requiresAuth = false;
        torznab.useProxyOverride = qs->value(QStringLiteral("useProxyOverride"), false).toBool();
        torznab.proxyEnabled = qs->value(QStringLiteral("proxyEnabled"), true).toBool();
        torznab.isTorznab = true;
        if (!torznab.id.isEmpty()) {
            torznab.apiKey = readSecretOrEmpty(torznabApiKeySecret(torznab.id));
            settings.torznabSites.append(std::move(torznab));
        }
    }
    qs->endArray();

    m_current = std::move(settings);
    return m_current;
}

void SettingsService::save(const AppSettings& settings) {
    AppSettings normalized = settings;
    normalized.maxResultsPerProvider = std::clamp(normalized.maxResultsPerProvider, 10, 200);
    normalized.requestTimeoutMs = std::clamp(normalized.requestTimeoutMs, 1000, 120000);
    normalized.proxy.port = std::clamp(normalized.proxy.port, 0, 65535);
    normalized.proxy.host = normalized.proxy.host.trimmed();

    QSet<QString> previousTorznabIds;
    for (const SiteConfig& oldSite : m_current.torznabSites) {
        if (!oldSite.id.isEmpty()) {
            previousTorznabIds.insert(oldSite.id);
        }
    }

    auto qs = makeQSettings(m_customIniPath);

    qs->setValue(QStringLiteral("general/language"), normalized.language);
    qs->setValue(QStringLiteral("general/theme"), normalized.theme);
    qs->setValue(QStringLiteral("general/maxResultsPerProvider"), normalized.maxResultsPerProvider);
    qs->setValue(QStringLiteral("general/requestTimeoutMs"), normalized.requestTimeoutMs);

    qs->setValue(QStringLiteral("disclaimer/acceptedVersion"), normalized.disclaimerAcceptedVersion);
    if (normalized.disclaimerAcceptedAt.isValid()) {
        qs->setValue(QStringLiteral("disclaimer/acceptedAt"),
                     normalized.disclaimerAcceptedAt.toUTC().toString(Qt::ISODate));
    } else {
        qs->remove(QStringLiteral("disclaimer/acceptedAt"));
    }

    qs->setValue(QStringLiteral("proxy/enabled"), normalized.proxy.enabled);
    qs->setValue(QStringLiteral("proxy/type"),
                 normalized.proxy.type == ProxyType::Socks5 ? QStringLiteral("socks5") : QStringLiteral("http"));
    qs->setValue(QStringLiteral("proxy/host"), normalized.proxy.host);
    qs->setValue(QStringLiteral("proxy/port"), normalized.proxy.port);
    qs->setValue(QStringLiteral("proxy/username"), normalized.proxy.username);
    writeOrDeleteSecret(QString::fromLatin1(kProxyPasswordSecret), normalized.proxy.password);

    writeOrDeleteSecret(QString::fromLatin1(kTmdbApiKeySecret), normalized.tmdbApiKey);
    writeOrDeleteSecret(QString::fromLatin1(kOmdbApiKeySecret), normalized.omdbApiKey);

    qs->beginGroup(QStringLiteral("sites"));
    for (const SiteConfig& site : normalized.sites) {
        if (site.id.trimmed().isEmpty()) {
            continue;
        }
        qs->beginGroup(site.id);
        qs->setValue(QStringLiteral("baseUrl"), site.effectiveBaseUrl());
        qs->setValue(QStringLiteral("enabled"), site.enabled);
        qs->setValue(QStringLiteral("useProxyOverride"), site.useProxyOverride);
        qs->setValue(QStringLiteral("proxyEnabled"), site.proxyEnabled);

        qs->remove(QStringLiteral("customHeaders"));
        if (!site.customHeaders.isEmpty()) {
            qs->beginGroup(QStringLiteral("customHeaders"));
            for (auto it = site.customHeaders.cbegin(); it != site.customHeaders.cend(); ++it) {
                qs->setValue(it.key(), it.value());
            }
            qs->endGroup();
        }

        qs->endGroup();
    }
    qs->endGroup();

    qs->remove(QStringLiteral("torznab"));
    qs->beginWriteArray(QStringLiteral("torznab"), static_cast<int>(normalized.torznabSites.size()));
    QSet<QString> currentTorznabIds;
    for (qsizetype i = 0; i < normalized.torznabSites.size(); ++i) {
        const SiteConfig& torznab = normalized.torznabSites.at(i);
        qs->setArrayIndex(static_cast<int>(i));
        qs->setValue(QStringLiteral("id"), torznab.id);
        qs->setValue(QStringLiteral("displayName"), torznab.displayName);
        qs->setValue(QStringLiteral("baseUrl"), torznab.baseUrl.trimmed());
        qs->setValue(QStringLiteral("enabled"), torznab.enabled);
        qs->setValue(QStringLiteral("useProxyOverride"), torznab.useProxyOverride);
        qs->setValue(QStringLiteral("proxyEnabled"), torznab.proxyEnabled);

        if (!torznab.id.isEmpty()) {
            currentTorznabIds.insert(torznab.id);
            writeOrDeleteSecret(torznabApiKeySecret(torznab.id), torznab.apiKey);
        }
    }
    qs->endArray();

    for (const QString& removedId : previousTorznabIds) {
        if (!currentTorznabIds.contains(removedId)) {
            if (const auto res = m_credentials.deleteSecret(torznabApiKeySecret(removedId)); !res.has_value()) {
                // Best-effort cleanup of removed Torznab API key.
            }
        }
    }

    qs->sync();

    m_current = std::move(normalized);
    emit settingsChanged(m_current);
}

AppSettings SettingsService::current() const {
    return m_current;
}

void SettingsService::applyProxy(HttpClient& http) const {
    http.setGlobalProxy(m_current.proxy);

    if (m_current.proxy.enabled && !m_current.proxy.host.trimmed().isEmpty() && m_current.proxy.port > 0) {
        QNetworkProxyFactory::setUseSystemConfiguration(false);
        const auto type =
            (m_current.proxy.type == ProxyType::Socks5) ? QNetworkProxy::Socks5Proxy : QNetworkProxy::HttpProxy;
        const auto port = static_cast<quint16>(std::clamp(m_current.proxy.port, 0, 65535));
        QNetworkProxy appProxy(type, m_current.proxy.host.trimmed(), port, m_current.proxy.username,
                               m_current.proxy.password);
        QNetworkProxy::setApplicationProxy(appProxy);
    } else {
        QNetworkProxyFactory::setUseSystemConfiguration(true);
        QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::DefaultProxy));
    }
}

SiteCredentials SettingsService::loadRuTrackerCredentials() const {
    SiteCredentials creds;
    creds.username = readSecretOrEmpty(QString::fromLatin1(kRuTrackerUsernameSecret));
    creds.password = readSecretOrEmpty(QString::fromLatin1(kRuTrackerPasswordSecret));
    return creds;
}

std::expected<void, QString> SettingsService::saveRuTrackerCredentials(const QString& username,
                                                                       const QString& password) {
    const QString trimmedUser = username.trimmed();
    if (trimmedUser.isEmpty()) {
        if (auto res = m_credentials.deleteSecret(QString::fromLatin1(kRuTrackerUsernameSecret)); !res.has_value()) {
            return res;
        }
    } else {
        if (auto res = m_credentials.writeSecret(QString::fromLatin1(kRuTrackerUsernameSecret), trimmedUser);
            !res.has_value()) {
            return res;
        }
    }

    if (password.isEmpty()) {
        if (auto res = m_credentials.deleteSecret(QString::fromLatin1(kRuTrackerPasswordSecret)); !res.has_value()) {
            return res;
        }
    } else {
        if (auto res = m_credentials.writeSecret(QString::fromLatin1(kRuTrackerPasswordSecret), password);
            !res.has_value()) {
            return res;
        }
    }

    return {};
}

std::expected<void, QString> SettingsService::clearRuTrackerCredentials() {
    auto userRes = m_credentials.deleteSecret(QString::fromLatin1(kRuTrackerUsernameSecret));
    auto passRes = m_credentials.deleteSecret(QString::fromLatin1(kRuTrackerPasswordSecret));
    if (!userRes.has_value()) {
        return userRes;
    }
    return passRes;
}

} // namespace btsearcher
