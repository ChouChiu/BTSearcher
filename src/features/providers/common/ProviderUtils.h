// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SearchQuery.h"
#include "shared/domain/SiteConfig.h"
#include "shared/net/HttpClient.h"

#include <QDateTime>
#include <QString>
#include <QStringList>
#include <QtTypes>

#include <nlohmann/json.hpp>

namespace btsearcher::provider_utils {

[[nodiscard]] QString normalizeBaseUrl(const QString& raw, const QString& fallback);
[[nodiscard]] QString resolveUrl(const QString& baseUrl, const QString& href);
[[nodiscard]] RequestOptions buildRequestOptions(const SiteConfig& config, const QString& referer = {});
[[nodiscard]] QString formatHttpError(const QString& providerName, const HttpResponse& response);

void appendUniqueTag(QStringList& tags, const QString& tag);

[[nodiscard]] QString extractInfoHashFromMagnet(const QString& magnet);
[[nodiscard]] QString extractHexHashFromText(const QString& text);
[[nodiscard]] QString extractMagnetFromText(const QString& text);
[[nodiscard]] QString decodeBase64Url(const QString& encoded);
[[nodiscard]] bool hasAsciiAlnum(const QString& text, int minAsciiAlnum = 2);
[[nodiscard]] QString selectAsciiSearchTerm(const SearchQuery& query, int minAsciiAlnum = 2);
[[nodiscard]] QString htmlFragmentToPlainText(const QString& htmlFragment);
[[nodiscard]] QString decodeWindows1251OrUtf8(const QByteArray& raw);

[[nodiscard]] QDateTime parseRfc2822OrIsoUtc(const QString& rawDate);

[[nodiscard]] QString jsonString(const nlohmann::json& obj, const char* key);
[[nodiscard]] qint64 jsonInt64(const nlohmann::json& obj, const char* key, qint64 fallback = -1);
[[nodiscard]] qint64 jsonSizeBytes(const nlohmann::json& value);

} // namespace btsearcher::provider_utils
