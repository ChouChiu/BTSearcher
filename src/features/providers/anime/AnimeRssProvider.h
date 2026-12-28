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
    bool preferOriginalOrLatinTitle = false;
    bool defaultEnabled = true;
};

class AnimeRssProvider final : public ISiteProvider {
public:
    explicit AnimeRssProvider(AnimeRssSpec spec);

    [[nodiscard]] static AnimeRssSpec acgnxSpec();
    [[nodiscard]] static AnimeRssSpec acgnxGlobalSpec();
    [[nodiscard]] static AnimeRssSpec animeGardenSpec();
    [[nodiscard]] static AnimeRssSpec acgRipSpec();
    [[nodiscard]] static AnimeRssSpec kissSubSpec();
    [[nodiscard]] static AnimeRssSpec comicatSpec();
    [[nodiscard]] static AnimeRssSpec mioBtSpec();

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] bool defaultEnabled() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] QUrl connectivityCheckUrl(const SiteConfig& config) const override;

    void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                SearchCallback callback) override;

    [[nodiscard]] static QString selectSearchTerm(const SearchQuery& query, bool preferOriginalOrLatin = false);
    [[nodiscard]] static QUrl buildSearchUrl(const SearchQuery& query, const QString& baseUrl,
                                             const QString& searchPathTemplate, bool preferOriginalOrLatin = false);

    [[nodiscard]] static std::expected<QList<TorrentResult>, QString>
    parseRssXml(const QByteArray& xml, const QString& providerId, const QString& providerName, const QString& baseUrl);

private:
    AnimeRssSpec m_spec;
};

} // namespace btsearcher
