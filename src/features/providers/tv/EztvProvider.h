// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QUrl>

#include <expected>

namespace btsearcher {

class EztvProvider final : public ISiteProvider {
public:
    EztvProvider() = default;
    ~EztvProvider() override = default;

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

    [[nodiscard]] static QUrl buildApiSearchUrl(const QString& imdbId, int limit, const QString& baseUrl);
    [[nodiscard]] static QUrl buildHtmlSearchUrl(const QString& queryText, const QString& baseUrl);
    [[nodiscard]] static std::expected<QList<TorrentResult>, QString> parseApiJson(const QByteArray& json,
                                                                                   const QString& baseUrl);
    [[nodiscard]] static std::expected<QList<TorrentResult>, QString> parseSearchHtml(const QByteArray& html,
                                                                                      const QString& baseUrl);
};

} // namespace btsearcher
