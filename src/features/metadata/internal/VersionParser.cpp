// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/metadata/internal/VersionParser.h"

#include <array>
#include <memory>
#include <re2/re2.h>
#include <string>
#include <vector>

namespace btsearcher::detail {
namespace {

void appendUnique(QStringList& list, const QString& value) {
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    for (const QString& existing : list) {
        if (existing.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    list.append(trimmed);
}

struct CompiledRule {
    std::unique_ptr<RE2> regex;
    QString label;
};

const std::vector<CompiledRule>& compiledEditionRules() {
    static const std::vector<CompiledRule> kRules = []() {
        struct RawRule {
            const char* pattern;
            const char* label;
        };
        static constexpr std::array<RawRule, 31> kRaw = {{
            // Movie editions
            {R"((?i)(?:^|[^A-Za-z0-9])director'?s[\s._-]*cut(?:$|[^A-Za-z0-9]))", "Director's Cut"},
            {R"((?i)(?:^|[^A-Za-z0-9])extended(?:[\s._-]*(?:cut|edition))?(?:$|[^A-Za-z0-9]))", "Extended"},
            {R"((?i)(?:^|[^A-Za-z0-9])imax(?:$|[^A-Za-z0-9]))", "IMAX"},
            {R"((?i)(?:^|[^A-Za-z0-9])unrated(?:$|[^A-Za-z0-9]))", "Unrated"},
            {R"((?i)(?:^|[^A-Za-z0-9])theatrical(?:[\s._-]*(?:cut|edition))?(?:$|[^A-Za-z0-9]))", "Theatrical"},
            {R"((?i)(?:^|[^A-Za-z0-9])remastered(?:$|[^A-Za-z0-9]))", "Remastered"},
            {R"((?i)(?:^|[^A-Za-z0-9])criterion(?:[\s._-]*collection)?(?:$|[^A-Za-z0-9]))", "Criterion"},
            {R"((?i)(?:^|[^A-Za-z0-9])collector'?s[\s._-]*edition(?:$|[^A-Za-z0-9]))", "Collector's Edition"},
            {R"((?i)(?:^|[^A-Za-z0-9])open[\s._-]*matte(?:$|[^A-Za-z0-9]))", "Open Matte"},
            {R"((?i)(?:^|[^A-Za-z0-9])ultimate[\s._-]*(?:edition|cut)(?:$|[^A-Za-z0-9]))", "Ultimate Edition"},
            {R"((?i)(?:^|[^A-Za-z0-9])3d(?:$|[^A-Za-z0-9]))", "3D"},
            // Game editions, repacks & scene groups
            {R"((?i)(?:^|[^A-Za-z0-9])(?:goty|game[\s._-]*of[\s._-]*the[\s._-]*year)(?:$|[^A-Za-z0-9]))", "GOTY"},
            {R"((?i)(?:^|[^A-Za-z0-9])deluxe(?:[\s._-]*edition)?(?:$|[^A-Za-z0-9]))", "Deluxe"},
            {R"((?i)(?:^|[^A-Za-z0-9])complete[\s._-]*edition(?:$|[^A-Za-z0-9]))", "Complete Edition"},
            {R"((?i)(?:^|[^A-Za-z0-9])fitgirl(?:[\s._-]*repack)?(?:$|[^A-Za-z0-9]))", "FitGirl Repack"},
            {R"((?i)(?:^|[^A-Za-z0-9])dodi(?:[\s._-]*repack)?(?:$|[^A-Za-z0-9]))", "DODI Repack"},
            {R"((?i)(?:^|[^A-Za-z0-9])gog(?:$|[^A-Za-z0-9]))", "GOG"},
            {R"((?i)(?:^|[^A-Za-z0-9])rune(?:$|[^A-Za-z0-9]))", "RUNE"},
            {R"((?i)(?:^|[^A-Za-z0-9])codex(?:$|[^A-Za-z0-9]))", "CODEX"},
            {R"((?i)(?:^|[^A-Za-z0-9])flt(?:$|[^A-Za-z0-9]))", "FLT"},
            {R"((?i)(?:^|[^A-Za-z0-9])tenoke(?:$|[^A-Za-z0-9]))", "TENOKE"},
            {R"((?i)(?:^|[^A-Za-z0-9])empress(?:$|[^A-Za-z0-9]))", "EMPRESS"},
            // Book formats
            {R"((?i)(?:^|[^A-Za-z0-9])epub(?:$|[^A-Za-z0-9]))", "EPUB"},
            {R"((?i)(?:^|[^A-Za-z0-9])pdf(?:$|[^A-Za-z0-9]))", "PDF"},
            {R"((?i)(?:^|[^A-Za-z0-9])azw3(?:$|[^A-Za-z0-9]))", "AZW3"},
            {R"((?i)(?:^|[^A-Za-z0-9])mobi(?:$|[^A-Za-z0-9]))", "MOBI"},
            {R"((?i)(?:^|[^A-Za-z0-9])djvu(?:$|[^A-Za-z0-9]))", "DJVU"},
            {R"((?i)(?:^|[^A-Za-z0-9])fb2(?:$|[^A-Za-z0-9]))", "FB2"},
            {R"((?i)(?:^|[^A-Za-z0-9])cbz(?:$|[^A-Za-z0-9]))", "CBZ"},
            {R"((?i)(?:^|[^A-Za-z0-9])cbr(?:$|[^A-Za-z0-9]))", "CBR"},
            {R"((?i)(?:^|[^A-Za-z0-9])(?:audiobook|audio[\s._-]*book|m4b)(?:$|[^A-Za-z0-9]))", "Audiobook"},
        }};

        std::vector<CompiledRule> out;
        out.reserve(kRaw.size());
        for (const auto& r : kRaw) {
            out.push_back(CompiledRule{std::make_unique<RE2>(r.pattern), QString::fromLatin1(r.label)});
        }
        return out;
    }();
    return kRules;
}

} // namespace

QString buildVersionSortKey(const QString& version) {
    QString normalized = version.trimmed().toLower();
    if (normalized.isEmpty()) {
        return {};
    }

    std::string utf8 = normalized.toStdString();
    static const RE2 kWhitespaceRe(R"(\s+)");
    RE2::GlobalReplace(&utf8, kWhitespaceRe, " ");

    static const RE2 kLeadingVerPrefixRe(R"(^(?:version|ver\.?|v)\s*([0-9]))");
    RE2::Replace(&utf8, kLeadingVerPrefixRe, R"(\1)");

    normalized = QString::fromStdString(utf8);

    QString result;
    result.reserve(normalized.size() + 32);

    qsizetype i = 0;
    const qsizetype n = normalized.size();
    while (i < n) {
        if (normalized.at(i).isDigit()) {
            const qsizetype start = i;
            while (i < n && normalized.at(i).isDigit()) {
                ++i;
            }
            const qsizetype digitLen = i - start;
            if (digitLen < 12) {
                result.append(QString(12 - digitLen, QLatin1Char('0')));
            }
            result.append(normalized.mid(start, digitLen));
        } else {
            result.append(normalized.at(i));
            ++i;
        }
    }

    return result;
}

QString extractEmbeddedImdbId(const QString& title) {
    static const RE2 kImdbRe(R"((?i)(?:^|[^A-Za-z0-9])(tt\d{7,10})(?:$|[^A-Za-z0-9]))");
    std::string cap;
    if (RE2::PartialMatch(title.toStdString(), kImdbRe, &cap)) {
        return QString::fromStdString(cap).toLower();
    }
    return {};
}

VersionExtractResult extractVersionAndTags(const QString& title) {
    VersionExtractResult out;
    const std::string utf8 = title.toStdString();
    QStringList versionParts;

    static const RE2 kSemVerRe(
        R"((?i)(?:^|[^A-Za-z0-9])(?:v|ver\.?|version[\s._-]+)(\d+(?:\.\d+){1,4}[a-z]?)(?:$|[^A-Za-z0-9]))");
    std::string cap;
    if (RE2::PartialMatch(utf8, kSemVerRe, &cap)) {
        appendUnique(versionParts, QStringLiteral("v") + QString::fromStdString(cap));
    }

    static const RE2 kBuildRe(R"((?i)(?:^|[^A-Za-z0-9])build[\s._#-]*(\d{3,10})(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kBuildRe, &cap)) {
        appendUnique(versionParts, QStringLiteral("Build ") + QString::fromStdString(cap));
    }

    static const RE2 kOrdinalEditionRe(
        R"((?i)(?:^|[^A-Za-z0-9])(\d+(?:st|nd|rd|th))[\s._-]+(?:edition|ed\.?)(?:$|[^A-Za-z0-9]))");
    if (RE2::PartialMatch(utf8, kOrdinalEditionRe, &cap)) {
        const QString label = QString::fromStdString(cap).toLower() + QStringLiteral(" Edition");
        appendUnique(versionParts, label);
        appendUnique(out.tags, label);
    }

    for (const CompiledRule& rule : compiledEditionRules()) {
        if (RE2::PartialMatch(utf8, *rule.regex)) {
            appendUnique(versionParts, rule.label);
            appendUnique(out.tags, rule.label);
        }
    }

    if (!versionParts.isEmpty()) {
        out.version = versionParts.join(QLatin1Char(' '));
    }
    return out;
}

} // namespace btsearcher::detail
