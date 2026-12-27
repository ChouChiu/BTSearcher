// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QtTypes>

#include <expected>
#include <memory>

namespace btsearcher {

class ShowRssProvider final : public ISiteProvider {
public:
    static constexpr const char* kId = "showrss";
    static constexpr const char* kDisplayName = "showRSS";
    static constexpr const char* kDefaultBaseUrl = "https://showrss.info";

    struct ShowEntry {
        QString id;
        QString name;
    };

    ShowRssProvider();
    ~ShowRssProvider() override = default;

    [[nodiscard]] QString id() const override;
    [[nodiscard]] QString displayName() const override;
    [[nodiscard]] QString defaultBaseUrl() const override;
    [[nodiscard]] QList<Category> supportedCategories() const override;
    [[nodiscard]] QUrl connectivityCheckUrl(const SiteConfig& config) const override;

    void search(const SearchQuery& query, const SiteConfig& config, HttpClient& http, QObject* context,
                SearchCallback callback) override;

    [[nodiscard]] static QUrl buildBrowseUrl(const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));
    [[nodiscard]] static QUrl buildShowFeedUrl(const QString& showId,
                                               const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));
    [[nodiscard]] static std::expected<QList<ShowEntry>, QString> parseShowIndexHtml(const QByteArray& html);
    [[nodiscard]] static QStringList findMatchingShowIds(const QList<ShowEntry>& shows, const SearchQuery& query,
                                                         int maxShows = 3);
    [[nodiscard]] static std::expected<QList<TorrentResult>, QString>
    parseShowRssXml(const QByteArray& xml, const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));

private:
    struct CachedIndex {
        qint64 fetchedEpochSecs = 0;
        QList<ShowEntry> shows;
    };

    struct ShowIndexCache {
        QMutex mutex;
        QHash<QString, CachedIndex> byBaseUrl;
    };

    std::shared_ptr<ShowIndexCache> m_indexCache;
};

} // namespace btsearcher
