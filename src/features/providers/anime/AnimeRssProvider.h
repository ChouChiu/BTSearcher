// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

#include <expected>

namespace btsearcher {

struct AnimeRssSpec {
    QString id;
    QString displayName;
    QString defaultBaseUrl;
    QString searchPathTemplate;
    QList<Category> categories;
};

class AnimeRssProvider final : public ISiteProvider {
public:
    explicit AnimeRssProvider(AnimeRssSpec spec);

    [[nodiscard]] static AnimeRssSpec dmhySpec();
    [[nodiscard]] static AnimeRssSpec acgnxSpec();
    [[nodiscard]] static AnimeRssSpec animeGardenSpec();

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] bool requiresAuth() const override;

    void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                SearchCallback callback) override;

    void resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http, QObject* context,
                        DetailCallback callback) override;

    [[nodiscard]] static QUrl buildSearchUrl(const SearchQuery& query, const QString& baseUrl,
                                             const QString& searchPathTemplate);

    [[nodiscard]] static std::expected<QList<TorrentResult>, QString>
    parseRssXml(const QByteArray& xml, const QString& providerId, const QString& providerName, const QString& baseUrl);

private:
    AnimeRssSpec m_spec;
};

} // namespace btsearcher
