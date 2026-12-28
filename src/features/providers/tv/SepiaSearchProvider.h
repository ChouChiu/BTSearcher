// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

#include <expected>

namespace btsearcher {

class SepiaSearchProvider final : public ISiteProvider {
public:
    static constexpr const char* kId = "peertube";
    static constexpr const char* kDisplayName = "PeerTube (Sepia Search)";
    static constexpr const char* kDefaultBaseUrl = "https://sepiasearch.org";

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] bool defaultEnabled() const override { return false; }
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] QUrl connectivityCheckUrl(const SiteConfig& config) const override;

    void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                SearchCallback callback) override;

    void resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http, QObject* context,
                        DetailCallback callback) override;

    [[nodiscard]] static QUrl buildSearchUrl(const SearchQuery& query,
                                             const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));
    [[nodiscard]] static QUrl buildVideoApiUrl(const QString& watchUrl);

    [[nodiscard]] static std::expected<QList<TorrentResult>, QString> parseSearchJson(const QByteArray& jsonBytes);
    [[nodiscard]] static std::expected<TorrentResult, QString> parseVideoDetailJson(const TorrentResult& baseItem,
                                                                                    const QByteArray& jsonBytes);
};

} // namespace btsearcher
