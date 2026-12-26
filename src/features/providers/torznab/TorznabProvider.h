// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <expected>

namespace btsearcher {

class TorznabProvider final : public ISiteProvider {
public:
    static constexpr const char* kDefaultId = "torznab";
    static constexpr const char* kDefaultDisplayName = "Torznab";

    explicit TorznabProvider(const SiteConfig& config = {});

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] bool requiresAuth() const override;
    [[nodiscard]] bool supportsImdbDirect() const override;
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

    [[nodiscard]] static std::expected<QList<TorrentResult>, QString> parseTorznabXml(
        const QByteArray& xml,
        const QString& providerId = QString::fromLatin1(kDefaultId),
        const QString& providerName = QString::fromLatin1(kDefaultDisplayName)
    );

private:
    QString m_configId;
    QString m_displayName;
    QString m_defaultBaseUrl;
    QString m_defaultApiKey;
    bool m_requiresAuth = false;
};

} // namespace btsearcher
