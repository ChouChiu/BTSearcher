// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QUrl>

namespace btsearcher {

struct NyaaSpec {
    QString id;
    QString displayName;
    QString defaultBaseUrl;
    bool nsfw = false;
};

class NyaaProvider final : public ISiteProvider {
public:
    explicit NyaaProvider(NyaaSpec spec = standardSpec());
    ~NyaaProvider() override = default;

    [[nodiscard]] static NyaaSpec standardSpec();
    [[nodiscard]] static NyaaSpec sukebeiSpec();

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] bool requiresAuth() const override;
    [[nodiscard]] bool isNsfw() const override;
    [[nodiscard]] QUrl connectivityCheckUrl(const SiteConfig& config) const override;

    void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                SearchCallback callback) override;

    void resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http, QObject* context,
                        DetailCallback callback) override;

    [[nodiscard]] static QUrl buildSearchUrl(const SearchQuery& query, const QString& baseUrl,
                                             bool nsfwCategories = false);
    [[nodiscard]] static std::expected<QList<TorrentResult>, QString>
    parseRssXml(const QByteArray& xml, const QString& baseUrl, const QString& providerId = QStringLiteral("nyaa"),
                const QString& providerName = QStringLiteral("Nyaa"));

private:
    NyaaSpec m_spec;
};

} // namespace btsearcher
