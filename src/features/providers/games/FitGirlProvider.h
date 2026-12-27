// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/providers/games/WordPressRepackProvider.h"

namespace btsearcher {

class FitGirlProvider final : public WordPressRepackProvider {
public:
    static constexpr const char* kId = "fitgirl";
    static constexpr const char* kDisplayName = "FitGirl Repacks";
    static constexpr const char* kDefaultBaseUrl = "https://fitgirl-repacks.site";

    FitGirlProvider() : WordPressRepackProvider(spec()) {}

    [[nodiscard]] static WordPressRepackSpec spec() {
        return WordPressRepackSpec{
            QString::fromLatin1(kId),
            QString::fromLatin1(kDisplayName),
            QString::fromLatin1(kDefaultBaseUrl),
            QStringLiteral("FitGirl Repack"),
        };
    }

    [[nodiscard]] static std::expected<QList<TorrentResult>, QString>
    parseWpPostsJson(const QByteArray& json, const QString& baseUrl = QString::fromLatin1(kDefaultBaseUrl)) {
        return WordPressRepackProvider::parseWpPostsJson(spec(), json, baseUrl);
    }
};

} // namespace btsearcher
