// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/providers/common/ProviderUtils.h"

#include "features/metadata/ReleaseMetadataParser.h"
#include "shared/domain/TorrentResult.h"
#include "shared/net/HtmlDocument.h"

#include <QTimeZone>
#include <QUrl>

#include <cmath>
#include <re2/re2.h>
#include <string>

namespace btsearcher::provider_utils {

QString normalizeBaseUrl(const QString& raw, const QString& fallback) {
    QString base = raw.trimmed();
    if (base.isEmpty()) {
        base = fallback.trimmed();
    }
    while (base.endsWith(QLatin1Char('/'))) {
        base.chop(1);
    }
    return base;
}

QString resolveUrl(const QString& baseUrl, const QString& href) {
    QString trimmed = href.trimmed();
    if (trimmed.isEmpty()) {
        return {};
    }
    if (trimmed.startsWith(QLatin1String("http://"), Qt::CaseInsensitive) ||
        trimmed.startsWith(QLatin1String("https://"), Qt::CaseInsensitive) ||
        trimmed.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive)) {
        return trimmed;
    }
    if (trimmed.startsWith(QLatin1String("//"))) {
        return QStringLiteral("https:") + trimmed;
    }
    if (baseUrl.isEmpty()) {
        return trimmed;
    }
    return QUrl(baseUrl + QLatin1Char('/')).resolved(QUrl(trimmed)).toString();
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
        return QStringLiteral("%1 request blocked or Cloudflare challenge (HTTP %2)")
            .arg(providerName)
            .arg(response.statusCode);
    }
    if (!response.errorString.isEmpty()) {
        return QStringLiteral("%1 request failed: %2").arg(providerName, response.errorString);
    }
    return QStringLiteral("%1 returned HTTP %2").arg(providerName).arg(response.statusCode);
}

void appendUniqueTag(QStringList& tags, const QString& tag) {
    const QString trimmed = tag.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    for (const QString& existing : tags) {
        if (existing.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    tags.append(trimmed);
}

QString extractInfoHashFromMagnet(const QString& magnet) {
    static const RE2 kBtihRe(R"((?i)xt=urn:btih:([0-9a-fA-F]{40}|[A-Za-z2-7]{32}))");
    std::string cap;
    if (RE2::PartialMatch(magnet.toStdString(), kBtihRe, &cap)) {
        return normalizeInfoHash(QString::fromStdString(cap));
    }
    return {};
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
    QString raw = QString::fromStdString(cap);
    raw.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
    return raw;
}

QString decodeBase64Url(const QString& encoded) {
    QByteArray raw = encoded.trimmed().toLatin1();
    if (raw.isEmpty()) {
        return {};
    }
    raw.replace('-', '+');
    raw.replace('_', '/');
    while ((raw.size() % 4) != 0) {
        raw.append('=');
    }
    const QByteArray decoded = QByteArray::fromBase64(raw);
    return QString::fromUtf8(decoded).trimmed();
}

QString selectAsciiSearchTerm(const SearchQuery& query, int minAsciiAlnum) {
    const auto hasEnoughAscii = [minAsciiAlnum](const QString& text) {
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
    };

    QString primary = query.queryText().trimmed();
    if (hasEnoughAscii(primary)) {
        return primary;
    }
    if (query.metadata.has_value()) {
        if (hasEnoughAscii(query.metadata->originalTitle)) {
            return query.metadata->originalTitle.trimmed();
        }
        if (hasEnoughAscii(query.metadata->title)) {
            return query.metadata->title.trimmed();
        }
        for (const QString& alias : query.metadata->searchAliases) {
            if (hasEnoughAscii(alias)) {
                return alias.trimmed();
            }
        }
    }
    return {};
}

QString htmlFragmentToPlainText(const QString& htmlFragment) {
    if (htmlFragment.isEmpty()) {
        return {};
    }
    const HtmlDocument doc = HtmlDocument::parse(QStringLiteral("<span>") + htmlFragment + QStringLiteral("</span>"));
    if (!doc.isValid()) {
        return htmlFragment.trimmed();
    }
    return doc.root().trimmedText().simplified();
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
        return QDateTime(dt.date(), dt.time(), QTimeZone::UTC);
    }
    return dt.toUTC();
}

QString jsonString(const nlohmann::json& obj, const char* key) {
    if (!obj.is_object()) {
        return {};
    }
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return {};
    }
    if (it->is_string()) {
        return QString::fromStdString(it->get<std::string>()).trimmed();
    }
    if (it->is_number_integer()) {
        return QString::number(it->get<qint64>());
    }
    return {};
}

qint64 jsonInt64(const nlohmann::json& obj, const char* key, qint64 fallback) {
    if (!obj.is_object()) {
        return fallback;
    }
    const auto it = obj.find(key);
    if (it == obj.end() || it->is_null()) {
        return fallback;
    }
    if (it->is_number_integer()) {
        return it->get<qint64>();
    }
    if (it->is_number_float()) {
        return static_cast<qint64>(std::llround(it->get<double>()));
    }
    if (it->is_string()) {
        bool ok = false;
        const qint64 v = QString::fromStdString(it->get<std::string>()).trimmed().toLongLong(&ok);
        return ok ? v : fallback;
    }
    return fallback;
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
