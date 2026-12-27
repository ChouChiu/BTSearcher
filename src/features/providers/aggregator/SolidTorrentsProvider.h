// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/ISiteProvider.h"

#include <QByteArray>
#include <QList>
#include <QString>

#include <expected>

namespace btsearcher {

struct SolidApiSpec {
    QString id;
    QString displayName;
    QString defaultBaseUrl;
};

class SolidTorrentsProvider final : public ISiteProvider {
public:
    static constexpr const char* kId = "solidtorrents";
    static constexpr const char* kDisplayName = "SolidTorrents";
    static constexpr const char* kDefaultBaseUrl = "https://solidtorrents.to";

    explicit SolidTorrentsProvider(SolidApiSpec spec = solidTorrentsSpec());

    [[nodiscard]] static SolidApiSpec solidTorrentsSpec();
    [[nodiscard]] static SolidApiSpec bitSearchSpec();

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
    parseSearchJson(const QByteArray& raw, const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl),
                    const QString& providerId = QString::fromLatin1(kId),
                    const QString& providerName = QString::fromLatin1(kDisplayName));

private:
    SolidApiSpec m_spec;
};

} // namespace btsearcher
