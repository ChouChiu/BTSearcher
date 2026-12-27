// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <expected>

namespace btsearcher {

enum class WpLinkStrategy {
    TorrentOrMagnet,
    Base64MagnetOrDirect,
    DirectDownload,
};

struct WordPressPostSpec {
    QString id;
    QString displayName;
    QString defaultBaseUrl;
    QString tagLabel;
    Category category = Category::Games;
    WpLinkStrategy linkStrategy = WpLinkStrategy::TorrentOrMagnet;
    bool directDownloadDefault = false;
};

class WordPressPostProvider final : public ISiteProvider {
public:
    explicit WordPressPostProvider(WordPressPostSpec spec);

    [[nodiscard]] static WordPressPostSpec fitGirlSpec();
    [[nodiscard]] static WordPressPostSpec dodiSpec();
    [[nodiscard]] static WordPressPostSpec freeGogSpec();
    [[nodiscard]] static WordPressPostSpec steamRipSpec();
    [[nodiscard]] static WordPressPostSpec getComicsSpec();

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

    [[nodiscard]] static std::expected<QList<TorrentResult>, QString>
    parseWpPostsJson(const WordPressPostSpec& spec, const QByteArray& raw, const QString& baseUrl);

private:
    WordPressPostSpec m_spec;
};

} // namespace btsearcher
