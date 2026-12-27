// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

#include <expected>

namespace btsearcher {

class TsukihimeProvider final : public ISiteProvider {
public:
    static constexpr const char* kId = "tsukihime";
    static constexpr const char* kDisplayName = "Tsukihime";
    static constexpr const char* kDefaultBaseUrl = "https://tsukihime.org";
    static constexpr const char* kDefaultApiBaseUrl = "https://api.tsukihime.org";

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] bool requiresAuth() const override;
    [[nodiscard]] QUrl connectivityCheckUrl(const SiteConfig& config) const override;

    void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                SearchCallback callback) override;

    void resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http, QObject* context,
                        DetailCallback callback) override;

    [[nodiscard]] static QString selectSearchTerm(const SearchQuery& query);
    [[nodiscard]] static QString resolveApiBaseUrl(const QString& baseUrl);
    [[nodiscard]] static QString resolveWebBaseUrl(const QString& baseUrl);
    [[nodiscard]] static QUrl buildSearchUrl(const SearchQuery& query,
                                             const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));

    [[nodiscard]] static std::expected<QList<TorrentResult>, QString>
    parseSearchJson(const QByteArray& jsonBytes, const QString& webBaseUrl = QString::fromLatin1(kDefaultBaseUrl));
};

} // namespace btsearcher
