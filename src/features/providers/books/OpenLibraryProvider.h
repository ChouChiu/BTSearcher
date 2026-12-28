// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

#include <expected>

namespace btsearcher {

class OpenLibraryProvider final : public ISiteProvider {
public:
    static constexpr const char* kId = "openlibrary";
    static constexpr const char* kDisplayName = "Open Library";
    static constexpr const char* kDefaultBaseUrl = "https://openlibrary.org";

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] QUrl connectivityCheckUrl(const SiteConfig& config) const override;

    void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                SearchCallback callback) override;

    [[nodiscard]] static QUrl buildSearchUrl(const SearchQuery& query, const QString& baseUrl);
    [[nodiscard]] static std::expected<QList<TorrentResult>, QString> parseSearchJson(const QByteArray& body,
                                                                                      const QString& baseUrl);
};

} // namespace btsearcher
