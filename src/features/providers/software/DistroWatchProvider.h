// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

#include <expected>

namespace btsearcher {

class DistroWatchProvider final : public ISiteProvider {
public:
    static constexpr const char* kId = "distrowatch";
    static constexpr const char* kDisplayName = "DistroWatch Torrents";
    static constexpr const char* kDefaultBaseUrl = "https://distrowatch.com";

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] bool defaultEnabled() const override { return false; }
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] QUrl connectivityCheckUrl(const SiteConfig& config) const override;

    void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                SearchCallback callback) override;

    [[nodiscard]] static QUrl buildFeedUrl(const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));
    [[nodiscard]] static std::expected<QList<TorrentResult>, QString>
    parseRssXml(const QByteArray& xml, const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));
    [[nodiscard]] static QList<TorrentResult> filterByQuery(const QList<TorrentResult>& items,
                                                            const SearchQuery& query);
};

} // namespace btsearcher
