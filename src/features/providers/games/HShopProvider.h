// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

#include <expected>

namespace btsearcher {

class HShopProvider final : public ISiteProvider {
public:
    static constexpr const char* kId = "hshop";
    static constexpr const char* kDisplayName = "hShop (3DS)";
    static constexpr const char* kDefaultBaseUrl = "https://hshop.erista.me";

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

    [[nodiscard]] static QUrl buildSearchUrl(const SearchQuery& query,
                                             const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));

    [[nodiscard]] static std::expected<QList<TorrentResult>, QString>
    parseSearchHtml(const QByteArray& html, const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));

    [[nodiscard]] static std::expected<TorrentResult, QString>
    parseDetailHtml(const TorrentResult& baseItem, const QByteArray& html,
                    const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));
};

} // namespace btsearcher
