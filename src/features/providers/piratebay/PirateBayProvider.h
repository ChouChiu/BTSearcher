// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QUrl>

namespace btsearcher {

class PirateBayProvider final : public ISiteProvider {
public:
    PirateBayProvider() = default;
    ~PirateBayProvider() override = default;

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] bool requiresAuth() const override;
    [[nodiscard]] bool supportsImdbDirect() const override;

    void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                SearchCallback callback) override;

    void resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http, QObject* context,
                        DetailCallback callback) override;

    [[nodiscard]] static QString selectSearchTerm(const SearchQuery& query);
    [[nodiscard]] static QUrl buildSearchUrl(const SearchQuery& query, const QString& baseUrl);
    [[nodiscard]] static std::expected<QList<TorrentResult>, QString> parseSearchJson(const QByteArray& json,
                                                                                      const QString& baseUrl);
};

} // namespace btsearcher
