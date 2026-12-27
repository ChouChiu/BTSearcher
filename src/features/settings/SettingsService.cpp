// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/SettingsService.h"

#include "shared/logging/Logger.h"

#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QSet>
#include <QSettings>

#include <algorithm>
#include <memory>

namespace btsearcher {
namespace {

constexpr const char* kTmdbApiKeySecret = "api/tmdb";
constexpr const char* kOmdbApiKeySecret = "api/omdb";
constexpr const char* kProxyPasswordSecret = "proxy/password";

std::unique_ptr<QSettings> makeQSettings(const QString& customIniPath) {
    if (!customIniPath.trimmed().isEmpty()) {
        return std::make_unique<QSettings>(customIniPath, QSettings::IniFormat);
    }
    return std::make_unique<QSettings>(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("BTSearcher"),
                                       QStringLiteral("BTSearcher"));
}

SiteConfig makeBuiltInSite(const QString& id, const QString& displayName, const QString& defaultBaseUrl,
                           bool enabledByDefault = true, bool isNsfw = false) {
    SiteConfig site;
    site.id = id;
    site.displayName = displayName;
    site.baseUrl = defaultBaseUrl;
    site.defaultBaseUrl = defaultBaseUrl;
    site.enabled = enabledByDefault;
    site.requiresAuth = false;
    site.isNsfw = isNsfw;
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
        makeBuiltInSite(QStringLiteral("yts"), QStringLiteral("YTS"), QStringLiteral("https://movies-api.accel.li")),
        makeBuiltInSite(QStringLiteral("eztv"), QStringLiteral("EZTV"), QStringLiteral("https://eztvx.to")),
        makeBuiltInSite(QStringLiteral("yyets"), QStringLiteral("YYeTs (\u4eba\u4eba\u5f71\u89c6\u5f52\u6863)"),
                        QStringLiteral("https://yyets.click")),
        makeBuiltInSite(QStringLiteral("peertube"), QStringLiteral("PeerTube (Sepia Search)"),
                        QStringLiteral("https://sepiasearch.org")),
        makeBuiltInSite(QStringLiteral("torrentio"), QStringLiteral("Torrentio (IMDb)"),
                        QStringLiteral("https://torrentio.strem.fun")),

        makeBuiltInSite(QStringLiteral("nyaa"), QStringLiteral("Nyaa"), QStringLiteral("https://nyaa.si")),
        makeBuiltInSite(QStringLiteral("mikan"), QStringLiteral("Mikan"), QStringLiteral("https://mikanani.me")),
        makeBuiltInSite(QStringLiteral("dmhy"), QStringLiteral("DMHY (\u52a8\u6f2b\u82b1\u56ed)"),
                        QStringLiteral("https://dmhy.org")),
        makeBuiltInSite(QStringLiteral("anibt"), QStringLiteral("AniBT"), QStringLiteral("https://anibt.net")),
        makeBuiltInSite(QStringLiteral("ani_rip"), QStringLiteral("ANi (ani.rip)"),
                        QStringLiteral("https://api.ani.rip/ani-download.xml")),
        makeBuiltInSite(QStringLiteral("bangumi_moe"), QStringLiteral("Bangumi.moe (\u840c\u756a\u7ec4)"),
                        QStringLiteral("https://bangumi.moe")),
        makeBuiltInSite(QStringLiteral("animetosho"), QStringLiteral("AnimeTosho"),
                        QStringLiteral("https://animetosho.org")),
        makeBuiltInSite(QStringLiteral("nekobt"), QStringLiteral("NekoBT"), QStringLiteral("https://nekobt.to")),
        makeBuiltInSite(QStringLiteral("tsukihime"), QStringLiteral("Tsukihime"),
                        QStringLiteral("https://tsukihime.org")),
        makeBuiltInSite(QStringLiteral("seadex"), QStringLiteral("SeaDex (releases.moe)"),
                        QStringLiteral("https://releases.moe")),
        makeBuiltInSite(QStringLiteral("acgnx"), QStringLiteral("AcgnX (\u672b\u65e5\u52a8\u6f2b)"),
                        QStringLiteral("https://share.acgnx.se")),
        makeBuiltInSite(QStringLiteral("acgnx_global"), QStringLiteral("AcgnX Global"),
                        QStringLiteral("https://www.acgnx.se")),
        makeBuiltInSite(QStringLiteral("animegarden"), QStringLiteral("AnimeGarden"),
                        QStringLiteral("https://api.animes.garden")),
        makeBuiltInSite(QStringLiteral("acgrip"), QStringLiteral("ACG.RIP"), QStringLiteral("https://acg.rip")),
        makeBuiltInSite(QStringLiteral("kisssub"), QStringLiteral("KissSub (\u7231\u604b\u52a8\u6f2b)"),
                        QStringLiteral("https://www.kisssub.org")),
        makeBuiltInSite(QStringLiteral("subsplease"), QStringLiteral("SubsPlease"),
                        QStringLiteral("https://subsplease.org")),
        makeBuiltInSite(QStringLiteral("tokyotosho"), QStringLiteral("TokyoTosho"),
                        QStringLiteral("https://www.tokyotosho.info")),

        makeBuiltInSite(QStringLiteral("fitgirl"), QStringLiteral("FitGirl Repacks"),
                        QStringLiteral("https://fitgirl-repacks.site")),
        makeBuiltInSite(QStringLiteral("dodi"), QStringLiteral("DODI Repacks"),
                        QStringLiteral("https://dodi-repacks.site")),
        makeBuiltInSite(QStringLiteral("freegog"), QStringLiteral("FreeGOGPCGames"),
                        QStringLiteral("https://freegogpcgames.com")),
        makeBuiltInSite(QStringLiteral("steamrip"), QStringLiteral("SteamRIP"), QStringLiteral("https://steamrip.com")),
        makeBuiltInSite(QStringLiteral("byrutgame"), QStringLiteral("ByrutGame"),
                        QStringLiteral("https://byrutgame.org")),
        makeBuiltInSite(QStringLiteral("byxatab"), QStringLiteral("ByXatab"), QStringLiteral("https://byxatab.com")),
        makeBuiltInSite(QStringLiteral("vimms_lair"), QStringLiteral("Vimm's Lair (ROMs)"),
                        QStringLiteral("https://vimm.net")),
        makeBuiltInSite(QStringLiteral("hshop"), QStringLiteral("hShop (3DS)"),
                        QStringLiteral("https://hshop.erista.me")),

        makeBuiltInSite(QStringLiteral("archive_org"), QStringLiteral("Internet Archive"),
                        QStringLiteral("https://archive.org")),
        makeBuiltInSite(QStringLiteral("gutenberg"), QStringLiteral("Project Gutenberg"),
                        QStringLiteral("https://www.gutenberg.org")),
        makeBuiltInSite(QStringLiteral("librivox"), QStringLiteral("LibriVox"), QStringLiteral("https://librivox.org")),
        makeBuiltInSite(QStringLiteral("audiobookbay"), QStringLiteral("AudiobookBay"),
                        QStringLiteral("https://audiobookbay.lu")),
        makeBuiltInSite(QStringLiteral("libgen"), QStringLiteral("LibGen"), QStringLiteral("https://libgen.bz")),
        makeBuiltInSite(QStringLiteral("standard_ebooks"), QStringLiteral("Standard Ebooks"),
                        QStringLiteral("https://standardebooks.org")),
        makeBuiltInSite(QStringLiteral("arxiv"), QStringLiteral("arXiv"), QStringLiteral("https://export.arxiv.org")),
        makeBuiltInSite(QStringLiteral("getcomics"), QStringLiteral("GetComics"),
                        QStringLiteral("https://getcomics.org")),

        makeBuiltInSite(QStringLiteral("metaltracker"), QStringLiteral("Metal-Tracker"),
                        QStringLiteral("https://en.metal-tracker.com")),
        makeBuiltInSite(QStringLiteral("ccmixter"), QStringLiteral("ccMixter"), QStringLiteral("https://ccmixter.org")),

        makeBuiltInSite(QStringLiteral("piratebay"), QStringLiteral("The Pirate Bay"),
                        QStringLiteral("https://apibay.org")),
        makeBuiltInSite(QStringLiteral("rutor"), QStringLiteral("RuTor"), QStringLiteral("https://rutor.is")),
        makeBuiltInSite(QStringLiteral("therarbg"), QStringLiteral("TheRARBG"), QStringLiteral("https://therarbg.to")),
        makeBuiltInSite(QStringLiteral("torrentdownloads"), QStringLiteral("TorrentDownloads"),
                        QStringLiteral("https://www.torrentdownloads.pro")),
        makeBuiltInSite(QStringLiteral("knaben"), QStringLiteral("Knaben"), QStringLiteral("https://api.knaben.org")),
        makeBuiltInSite(QStringLiteral("torrents_csv"), QStringLiteral("Torrents-CSV"),
                        QStringLiteral("https://torrents-csv.com")),
        makeBuiltInSite(QStringLiteral("solidtorrents"), QStringLiteral("SolidTorrents"),
                        QStringLiteral("https://solidtorrents.to")),
        makeBuiltInSite(QStringLiteral("bt4g"), QStringLiteral("BT4G"), QStringLiteral("https://bt4gprx.com")),
        makeBuiltInSite(QStringLiteral("limetorrents"), QStringLiteral("LimeTorrents"),
                        QStringLiteral("https://www.limetorrents.lol")),

        makeBuiltInSite(QStringLiteral("sukebei"), QStringLiteral("Sukebei Nyaa"),
                        QStringLiteral("https://sukebei.nyaa.si"), false, true),
    };
}

QString SettingsService::torznabApiKeySecret(const QString& siteId) {
    return QStringLiteral("torznab/%1/apiKey").arg(siteId.trimmed());
}

void SettingsService::writeOrDeleteSecret(const QString& key, const QString& value) {
    if (value.isEmpty()) {
        if (const auto res = m_credentials.deleteSecret(key); !res.has_value()) {
            Logger::warn(QStringLiteral("SettingsService"),
                         QStringLiteral("Failed to delete secret '%1': %2").arg(key, res.error()));
        }
    } else {
        if (const auto res = m_credentials.writeSecret(key, value); !res.has_value()) {
            Logger::warn(QStringLiteral("SettingsService"),
                         QStringLiteral("Failed to write secret '%1': %2").arg(key, res.error()));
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
    for (SiteConfig& site : builtInSites) {
        qs->beginGroup(site.id);
        const QString savedBaseUrl = qs->value(QStringLiteral("baseUrl"), site.defaultBaseUrl).toString().trimmed();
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
        torznab.isNsfw = false;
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
                Logger::warn(
                    QStringLiteral("SettingsService"),
                    QStringLiteral("Failed to delete removed Torznab API key '%1': %2").arg(removedId, res.error()));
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
    http.setDefaultTimeoutMs(m_current.requestTimeoutMs);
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

} // namespace btsearcher
