// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QHash>
#include <QMutex>
#include <QUrl>

#include <memory>

namespace btsearcher {

class Provider1337x final : public ISiteProvider {
public:
    Provider1337x();
    ~Provider1337x() override = default;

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
    [[nodiscard]] static std::expected<QList<TorrentResult>, QString> parseSearchHtml(const QByteArray& html,
                                                                                      const QString& baseUrl);
    [[nodiscard]] static QString parseDetailMagnetHtml(const QByteArray& html);

private:
    struct MagnetCache {
        QMutex mutex;
        QHash<QString, QString> byDetailUrl;
    };

    std::shared_ptr<MagnetCache> m_magnetCache;
};

} // namespace btsearcher
