// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <expected>

namespace btsearcher {

struct WordPressRepackSpec {
    QString id;
    QString displayName;
    QString defaultBaseUrl;
    QString tagLabel;
};

class WordPressRepackProvider : public ISiteProvider {
public:
    explicit WordPressRepackProvider(WordPressRepackSpec spec);
    ~WordPressRepackProvider() override = default;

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
    parseWpPostsJson(const WordPressRepackSpec& spec, const QByteArray& raw, const QString& baseUrl);

private:
    WordPressRepackSpec m_spec;
};

} // namespace btsearcher
