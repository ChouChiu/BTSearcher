// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>
#include <QUrl>

#include <expected>

namespace btsearcher {

class YyetsProvider final : public ISiteProvider {
public:
    static constexpr const char* kId = "yyets";
    static constexpr const char* kDisplayName = "YYeTs (\u4eba\u4eba\u5f71\u89c6\u5f52\u6863)";
    static constexpr const char* kDefaultBaseUrl = "https://yyets.click";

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

    [[nodiscard]] static QUrl buildSearchUrl(const SearchQuery& query,
                                             const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));
    [[nodiscard]] static QUrl buildDetailApiUrl(const QString& resourceId,
                                                const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));

    [[nodiscard]] static std::expected<QStringList, QString> parseSearchResourceIds(const QByteArray& jsonBytes,
                                                                                    int maxResources = 3);
    [[nodiscard]] static std::expected<QList<TorrentResult>, QString>
    parseResourceDetailJson(const QByteArray& jsonBytes, const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl));
};

} // namespace btsearcher
