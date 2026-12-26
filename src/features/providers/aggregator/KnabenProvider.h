// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <expected>

namespace btsearcher {

class KnabenProvider final : public ISiteProvider {
public:
    static constexpr const char* kId = "knaben";
    static constexpr const char* kDisplayName = "Knaben";
    static constexpr const char* kDefaultBaseUrl = "https://api.knaben.org";

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] bool requiresAuth() const override;
    [[nodiscard]] bool supportsImdbDirect() const override;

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

    [[nodiscard]] static std::expected<QList<TorrentResult>, QString> parseSearchJson(
        const QByteArray& json,
        const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl)
    );
};

} // namespace btsearcher
