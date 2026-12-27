// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/JsonUtils.h"
#include "shared/domain/TorrentResult.h"
#include "shared/net/HtmlDocument.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QString>

#include <nlohmann/json.hpp>
#include <re2/re2.h>

#include <expected>
#include <string>
#include <string_view>

namespace btsearcher::detail {

[[nodiscard]] inline std::expected<nlohmann::json, QString> parseJsonObject(const QByteArray& raw) {
    nlohmann::json doc = nlohmann::json::parse(raw.constData(), raw.constData() + raw.size(), nullptr, false);
    if (doc.is_discarded()) {
        return std::unexpected(
            QCoreApplication::translate("btsearcher::MetadataResolver", "Failed to parse metadata JSON response."));
    }
    if (!doc.is_object()) {
        return std::unexpected(QCoreApplication::translate("btsearcher::MetadataResolver",
                                                           "Metadata response is not a valid JSON object."));
    }
    return doc;
}

[[nodiscard]] inline QString jsonTrimmedString(const nlohmann::json& obj, std::string_view key) {
    return jsonString(obj, key).trimmed();
}

[[nodiscard]] inline int extractYearFromText(const QString& text) {
    static const RE2 kYearRe(R"(\b(1\d{3}|20\d{2})\b)");
    std::string cap;
    if (!RE2::PartialMatch(text.toStdString(), kYearRe, &cap)) {
        return 0;
    }
    bool ok = false;
    const int year = QString::fromStdString(cap).toInt(&ok);
    return ok ? year : 0;
}

[[nodiscard]] inline QString stripMetadataMarkup(const QString& raw) {
    if (raw.trimmed().isEmpty()) {
        return {};
    }
    std::string utf8 = raw.toStdString();
    static const RE2 kBbCodeRe(R"((?i)\[/?(?:b|i|u|s|url(?:=[^\]]+)?|spoiler|quote|raw)\])");
    RE2::GlobalReplace(&utf8, kBbCodeRe, "");
    return stripHtmlToPlainText(QString::fromStdString(utf8));
}

} // namespace btsearcher::detail
