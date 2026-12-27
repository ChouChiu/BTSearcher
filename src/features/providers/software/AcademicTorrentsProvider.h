// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QString>
#include <QUrl>
#include <QtTypes>

#include <expected>
#include <memory>

namespace btsearcher {

class AcademicTorrentsProvider final : public ISiteProvider {
public:
    static constexpr const char* kId = "academic_torrents";
    static constexpr const char* kDisplayName = "Academic Torrents";
    static constexpr const char* kDefaultBaseUrl = "https://academictorrents.com";

    AcademicTorrentsProvider();
    ~AcademicTorrentsProvider() override = default;

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] QUrl connectivityCheckUrl(const SiteConfig& config) const override;

    void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                SearchCallback callback) override;

    [[nodiscard]] static QUrl buildDatabaseUrl(const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));
    [[nodiscard]] static std::expected<QList<TorrentResult>, QString>
    parseDatabaseXml(const QByteArray& xml, const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));
    [[nodiscard]] static QList<TorrentResult> filterItems(const QList<TorrentResult>& allItems,
                                                          const SearchQuery& query);

private:
    struct CachedFeed {
        qint64 fetchedEpochSecs = 0;
        QList<TorrentResult> items;
    };

    struct FeedCache {
        QMutex mutex;
        QHash<QString, CachedFeed> byBaseUrl;
    };

    std::shared_ptr<FeedCache> m_cache;
};

} // namespace btsearcher
