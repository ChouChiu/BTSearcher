// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <expected>

namespace btsearcher {

class AnnasArchiveProvider final : public ISiteProvider {
public:
    static constexpr const char* kId = "annas_archive";
    static constexpr const char* kDisplayName = "Anna's Archive";
    static constexpr const char* kDefaultBaseUrl = "https://annas-archive.org";

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] bool requiresAuth() const override;
    [[nodiscard]] bool supportsIsbnDirect() const override;

    void search(
        const SearchQuery& query,
        const SiteConfig& config,
        HttpClient& http,
        QObject* context,
        SearchCallback callback
    ) override;

    void resolveDetails(
        const TorrentResult& item,
        const SiteConfig& config,
        HttpClient& http,
        QObject* context,
        DetailCallback callback
    ) override;

    [[nodiscard]] static std::expected<QList<TorrentResult>, QString> parseSearchHtml(
        const QByteArray& html,
        const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl)
    );

    [[nodiscard]] static TorrentResult parseDetailHtml(
        const QByteArray& html,
        const TorrentResult& baseItem,
        const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl)
    );
};

} // namespace btsearcher
