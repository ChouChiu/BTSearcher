// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QString>
#include <QUrl>

#include <expected>
#include <memory>

namespace btsearcher {

class MegaPeerProvider final : public ISiteProvider {
public:
    static constexpr const char* kId = "megapeer";
    static constexpr const char* kDisplayName = "MegaPeer";
    static constexpr const char* kDefaultBaseUrl = "https://megapeer.vip";

    MegaPeerProvider();
    ~MegaPeerProvider() override = default;

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] QUrl connectivityCheckUrl(const SiteConfig& config) const override;

    void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                SearchCallback callback) override;

    void resolveDetails(const TorrentResult& item, const SiteConfig& config, HttpClient& http, QObject* context,
                        DetailCallback callback) override;

    [[nodiscard]] static QUrl buildSearchUrl(const SearchQuery& query,
                                             const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));
    [[nodiscard]] static std::expected<QList<TorrentResult>, QString>
    parseSearchHtml(const QByteArray& rawHtml, const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));
    [[nodiscard]] static std::expected<TorrentResult, QString> parseDetailHtml(const TorrentResult& baseItem,
                                                                               const QByteArray& rawHtml);

private:
    struct DetailCache {
        QMutex mutex;
        QHash<QString, TorrentResult> byDetailUrl;
    };

    std::shared_ptr<DetailCache> m_detailCache;
};

} // namespace btsearcher
