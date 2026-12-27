// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QHash>
#include <QMutex>
#include <QUrl>

#include <expected>
#include <memory>

namespace btsearcher {

class ByrutGameProvider final : public ISiteProvider {
public:
    ByrutGameProvider();
    ~ByrutGameProvider() override = default;

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] bool requiresAuth() const override;

    void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                SearchCallback callback) override;

    void resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http, QObject* context,
                        DetailCallback callback) override;

    [[nodiscard]] static QUrl buildSearchUrl(const SearchQuery& query, const QString& baseUrl);
    [[nodiscard]] static std::expected<QList<TorrentResult>, QString> parseSuggestJson(const QByteArray& json,
                                                                                       const QString& baseUrl);
    [[nodiscard]] static TorrentResult parseDetailHtml(const QByteArray& html, const TorrentResult& baseItem,
                                                       const QString& baseUrl);

private:
    struct DetailCache {
        QMutex mutex;
        QHash<QString, TorrentResult> byDetailUrl;
    };

    std::shared_ptr<DetailCache> m_detailCache;
};

} // namespace btsearcher
