// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/Category.h"
#include "shared/domain/SearchQuery.h"
#include "shared/domain/SiteConfig.h"
#include "shared/domain/TorrentResult.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

#include <expected>
#include <functional>

namespace btsearcher {

class HttpClient;

using SearchCallback = std::function<void(std::expected<QList<TorrentResult>, QString>)>;
using DetailCallback = std::function<void(std::expected<TorrentResult, QString>)>;

class ISiteProvider {
public:
    virtual ~ISiteProvider() = default;

    [[nodiscard]] virtual QString id() const = 0;
    [[nodiscard]] virtual QString displayName() const = 0;
    [[nodiscard]] virtual QString defaultBaseUrl() const { return {}; }
    [[nodiscard]] virtual bool defaultEnabled() const { return true; }
    [[nodiscard]] virtual bool isNsfw() const { return false; }
    [[nodiscard]] virtual QList<Category> supportedCategories() const = 0;
    [[nodiscard]] virtual bool supportsImdbDirect() const { return false; }
    [[nodiscard]] virtual bool supportsIsbnDirect() const { return false; }

    [[nodiscard]] virtual QUrl connectivityCheckUrl(const SiteConfig& config) const {
        const QString base = !config.effectiveBaseUrl().isEmpty() ? config.effectiveBaseUrl() : defaultBaseUrl();
        return QUrl(base);
    }

    virtual void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                        SearchCallback callback) = 0;

    virtual void resolveDetails(const TorrentResult& item, const SiteConfig& /*config*/, HttpClient& /*http*/,
                                QObject* /*context*/,
                                DetailCallback callback) { // NOLINT(performance-unnecessary-value-param)
        if (!callback) {
            return;
        }
        TorrentResult resolved = item;
        if (resolved.magnetUri.isEmpty() && !resolved.infoHash.isEmpty()) {
            resolved.magnetUri = buildMagnetUri(resolved.infoHash, resolved.title);
        } else if (resolved.infoHash.isEmpty() && !resolved.magnetUri.isEmpty()) {
            resolved.infoHash = extractInfoHashFromMagnet(resolved.magnetUri);
        }
        callback(std::move(resolved));
    }
};

} // namespace btsearcher
