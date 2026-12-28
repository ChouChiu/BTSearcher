// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/common/ProviderUtils.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/domain/JsonUtils.h"
#include "shared/domain/TorrentResult.h"
#include "shared/net/HtmlDocument.h"

#include <QCoreApplication>
#include <QStringDecoder>
#include <QTimeZone>

#pragma push_macro("emit")
#pragma push_macro("slots")
#undef emit
#undef slots
#include <ada.h>
#pragma pop_macro("slots")
#pragma pop_macro("emit")
#include <re2/re2.h>

#include <cmath>
#include <cppcodec/base64_url_unpadded.hpp>
#include <cstdint>
#include <string>
#include <vector>

namespace btsearcher::provider_utils {

QString normalizeBaseUrl(const QString& raw, const QString& fallback) {
    QString base = raw.trimmed();
    if (base.isEmpty()) {
        base = fallback.trimmed();
    }
    if (const auto parsed = ada::parse<ada::url_aggregator>(base.toStdString()); parsed) {
        base = QString::fromStdString(std::string(parsed->get_href()));
    }
    while (base.endsWith(QLatin1Char('/'))) {
        base.chop(1);
    }
    return base;
}

QString resolveUrl(const QString& baseUrl, const QString& href) {
    const QString trimmed = href.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive)) {
        return trimmed;
    }
    if (baseUrl.isEmpty()) {
        if (trimmed.startsWith(QLatin1String("//"))) {
            return QStringLiteral("https:") + trimmed;
        }
        return trimmed;
    }
    const std::string baseStr =
        (baseUrl.endsWith(QLatin1Char('/')) ? baseUrl : baseUrl + QLatin1Char('/')).toStdString();
    if (const auto baseParsed = ada::parse<ada::url_aggregator>(baseStr); baseParsed) {
        if (const auto resolved = ada::parse<ada::url_aggregator>(trimmed.toStdString(), &baseParsed.value());
            resolved) {
            return QString::fromStdString(std::string(resolved->get_href()));
        }
    }
    return trimmed;
}

RequestOptions buildRequestOptions(const SiteConfig& config, const QString& referer) {
    RequestOptions options;
    options.proxyOverride = config.proxyOverrideOption();
    for (auto it = config.customHeaders.cbegin(); it != config.customHeaders.cend(); ++it) {
        options.headers.insert(it.key().toUtf8(), it.value().toUtf8());
    }
    if (!referer.trimmed().isEmpty()) {
        bool hasReferer = false;
        for (auto it = options.headers.cbegin(); it != options.headers.cend(); ++it) {
            if (it.key().compare("Referer", Qt::CaseInsensitive) == 0) {
                hasReferer = true;
                break;
            }
        }
        if (!hasReferer) {
            options.headers.insert("Referer", referer.trimmed().toUtf8());
        }
    }
    return options;
}

QString formatHttpError(const QString& providerName, const HttpResponse& response) {
    if (response.isCloudflareOrBlocked) {
        return QCoreApplication::translate("btsearcher::Providers",
                                           "%1 request blocked or Cloudflare challenge (HTTP %2)")
            .arg(providerName)
            .arg(response.statusCode);
    }
    if (!response.errorString.isEmpty()) {
        return QCoreApplication::translate("btsearcher::Providers", "%1 request failed: %2")
            .arg(providerName, response.errorString);
    }
    return QCoreApplication::translate("btsearcher::Providers", "%1 returned HTTP %2")
        .arg(providerName)
        .arg(response.statusCode);
}

void appendUniqueTag(QStringList& tags, const QString& tag) {
    btsearcher::appendUniqueCaseInsensitive(tags, tag);
}

QString extractInfoHashFromMagnet(const QString& magnet) {
    return btsearcher::extractInfoHashFromMagnet(magnet);
}

QString extractHexHashFromText(const QString& text) {
    static const RE2 kHex40Re(R"((?:^|[^0-9a-fA-F])([0-9a-fA-F]{40})(?:$|[^0-9a-fA-F]))");
    std::string cap;
    if (RE2::PartialMatch(text.toStdString(), kHex40Re, &cap)) {
        return QString::fromStdString(cap).toLower();
    }
    return {};
}

QString extractMagnetFromText(const QString& text) {
    static const RE2 kMagnetRe(R"((?i)(magnet:\?xt=urn:btih:[A-Za-z0-9]{32,40}[^"'\s<>]*))");
    std::string cap;
    if (!RE2::PartialMatch(text.toStdString(), kMagnetRe, &cap)) {
        return {};
    }
    return btsearcher::decodeHtmlEntities(QString::fromStdString(cap));
}

QString decodeBase64Url(const QString& encoded) {
    QString trimmed = encoded.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    while (trimmed.endsWith(QLatin1Char('='))) {
        trimmed.chop(1);
    }
    try {
        const std::vector<std::uint8_t> decoded = cppcodec::base64_url_unpadded::decode(trimmed.toStdString());
        return QString::fromUtf8(reinterpret_cast<const char*>(decoded.data()), static_cast<qsizetype>(decoded.size()))
            .trimmed();
    } catch (const cppcodec::parse_error&) {
        return {};
    }
}

bool hasAsciiAlnum(const QString& text, int minAsciiAlnum) {
    if (minAsciiAlnum <= 0) {
        return true;
    }
    int count = 0;
    for (const QChar ch : text) {
        const ushort u = ch.unicode();
        if ((u >= '0' && u <= '9') || (u >= 'A' && u <= 'Z') || (u >= 'a' && u <= 'z')) {
            ++count;
            if (count >= minAsciiAlnum) {
                return true;
            }
        }
    }
    return false;
}

QString selectAsciiSearchTerm(const SearchQuery& query, int minAsciiAlnum) {
    QString primary = query.queryText().trimmed();
    if (hasAsciiAlnum(primary, minAsciiAlnum)) {
        return primary;
    }
    if (query.metadata.has_value()) {
        if (hasAsciiAlnum(query.metadata->originalTitle, minAsciiAlnum)) {
            return query.metadata->originalTitle.trimmed();
        }
        if (hasAsciiAlnum(query.metadata->title, minAsciiAlnum)) {
            return query.metadata->title.trimmed();
        }
        for (const QString& alias : query.metadata->searchAliases) {
            if (hasAsciiAlnum(alias, minAsciiAlnum)) {
                return alias.trimmed();
            }
        }
    }
    return {};
}

QString htmlFragmentToPlainText(const QString& htmlFragment) {
    return btsearcher::stripHtmlToPlainText(htmlFragment);
}

QString decodeWindows1251OrUtf8(const QByteArray& raw) {
    if (raw.isEmpty()) {
        return {};
    }
    const QByteArray headLower = raw.left(1024).toLower();
    if (headLower.contains("charset=utf-8") || headLower.contains("charset=\"utf-8\"") ||
        headLower.contains("charset='utf-8'")) {
        return QString::fromUtf8(raw);
    }
    QStringDecoder decoder("windows-1251");
    if (decoder.isValid()) {
        return decoder.decode(raw);
    }
    return QString::fromUtf8(raw);
}

QDateTime parseRfc2822OrIsoUtc(const QString& rawDate) {
    const QString trimmed = rawDate.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }

    QDateTime dt = QDateTime::fromString(trimmed, Qt::RFC2822Date);
    if (dt.isValid()) {
        return dt.toUTC();
    }

    if (trimmed.endsWith(QLatin1String("-0000"))) {
        QString normalized = trimmed;
        normalized.replace(normalized.size() - 5, 5, QLatin1String("+0000"));
        dt = QDateTime::fromString(normalized, Qt::RFC2822Date);
        if (dt.isValid()) {
            return dt.toUTC();
        }
    }

    dt = QDateTime::fromString(trimmed, Qt::ISODateWithMs);
    if (!dt.isValid()) {
        dt = QDateTime::fromString(trimmed, Qt::ISODate);
    }
    if (!dt.isValid()) {
        return {};
    }
    if (dt.timeSpec() == Qt::LocalTime) {
        return QDateTime(dt.date(), dt.time(), QTimeZone(0));
    }
    return dt.toUTC();
}

QString jsonString(const nlohmann::json& obj, const char* key) {
    if (key == nullptr) {
        return {};
    }
    return btsearcher::jsonString(obj, key).trimmed();
}

qint64 jsonInt64(const nlohmann::json& obj, const char* key, qint64 fallback) {
    if (key == nullptr) {
        return fallback;
    }
    return btsearcher::jsonInt64(obj, key, fallback);
}

qint64 jsonSizeBytes(const nlohmann::json& value) {
    if (value.is_number_integer()) {
        const qint64 v = value.get<qint64>();
        return v >= 0 ? v : -1;
    }
    if (value.is_number_float()) {
        const double d = value.get<double>();
        return d >= 0.0 ? static_cast<qint64>(std::llround(d)) : -1;
    }
    if (value.is_string()) {
        const QString s = QString::fromStdString(value.get<std::string>()).trimmed();
        if (s.isEmpty()) {
            return -1;
        }
        bool ok = false;
        const qint64 raw = s.toLongLong(&ok);
        if (ok && raw >= 0) {
            return raw;
        }
        return ReleaseMetadataParser::parseSizeToBytes(s);
    }
    return -1;
}

} // namespace btsearcher::provider_utils
