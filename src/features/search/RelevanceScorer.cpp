// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/RelevanceScorer.h"

#include "features/metadata/MetadataIdParser.h"

#include <QSet>
#include <QStringList>

#include <rapidfuzz/fuzz.hpp>

#include <algorithm>
#include <cmath>
#include <string>

namespace btsearcher {
namespace {

bool isCjkChar(QChar ch) noexcept {
    const ushort code = ch.unicode();
    return (code >= 0x4E00 && code <= 0x9FFF) || (code >= 0x3400 && code <= 0x4DBF) ||
           (code >= 0x3040 && code <= 0x309F) || (code >= 0x30A0 && code <= 0x30FF) ||
           (code >= 0xAC00 && code <= 0xD7AF);
}

QString normalizeText(const QString& text) {
    QString out;
    out.reserve(text.size());
    bool lastWasSpace = true;
    for (const QChar ch : text.toLower()) {
        if (ch.isLetterOrNumber() || isCjkChar(ch)) {
            out.append(ch);
            lastWasSpace = false;
        } else if (!lastWasSpace) {
            out.append(QLatin1Char(' '));
            lastWasSpace = true;
        }
    }
    return out.trimmed();
}

QString extractCjkOnly(const QString& text) {
    QString out;
    out.reserve(text.size());
    for (const QChar ch : text) {
        if (isCjkChar(ch)) {
            out.append(ch);
        }
    }
    return out;
}

std::u32string toU32(const QString& text) {
    const QList<uint> ucs4 = text.toUcs4();
    std::u32string out;
    out.reserve(static_cast<std::size_t>(ucs4.size()));
    for (const uint cp : ucs4) {
        out.push_back(static_cast<char32_t>(cp));
    }
    return out;
}

bool isAsciiLowerAlnum(QChar ch) noexcept {
    const ushort u = ch.unicode();
    return (u >= 'a' && u <= 'z') || (u >= '0' && u <= '9');
}

QStringList extractLatinTokens(const QString& normalizedText) {
    QStringList tokens;
    qsizetype pos = 0;
    const qsizetype len = normalizedText.size();
    while (pos < len) {
        while (pos < len && !isAsciiLowerAlnum(normalizedText.at(pos))) {
            ++pos;
        }
        const qsizetype start = pos;
        while (pos < len && isAsciiLowerAlnum(normalizedText.at(pos))) {
            ++pos;
        }
        if (pos - start >= 2) {
            tokens.append(normalizedText.mid(start, pos - start));
        }
    }
    return tokens;
}

bool isStopWord(const QString& token) {
    static const QSet<QString> kStopWords = {
        QStringLiteral("the"), QStringLiteral("of"), QStringLiteral("in"),   QStringLiteral("to"),
        QStringLiteral("and"), QStringLiteral("or"), QStringLiteral("for"),  QStringLiteral("on"),
        QStringLiteral("at"),  QStringLiteral("by"), QStringLiteral("with"), QStringLiteral("is"),
        QStringLiteral("it"),  QStringLiteral("an"), QStringLiteral("no"),   QStringLiteral("ni"),
        QStringLiteral("wa"),  QStringLiteral("ga"), QStringLiteral("mo"),
    };
    return kStopWords.contains(token);
}

void appendCandidateIfValid(QStringList& candidates, const QString& raw) {
    const QString trimmed = raw.trimmed();
    if (trimmed.isEmpty()) {
        return;
    }
    if (const ParsedMetadataId parsed = MetadataIdParser::parse(trimmed);
        parsed.isValid() && parsed.rawMatch.trimmed().compare(trimmed, Qt::CaseInsensitive) == 0) {
        return;
    }
    for (const QString& existing : candidates) {
        if (existing.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return;
        }
    }
    candidates.append(trimmed);
}

QString stripIsbnDecorators(const QString& text) {
    QString out;
    out.reserve(text.size());
    for (const QChar ch : text.toUpper()) {
        if (ch.isDigit() || ch == QLatin1Char('X')) {
            out.append(ch);
        }
    }
    return out;
}

double scoreCjkCandidate(const QString& candCjk, const QString& titleCjk) {
    if (candCjk.size() < 2 || titleCjk.size() < 2) {
        return 0.0;
    }
    if (titleCjk.contains(candCjk)) {
        return 95.0;
    }
    if (candCjk.size() < 3) {
        return 0.0;
    }
    const double sim = rapidfuzz::fuzz::partial_ratio(toU32(candCjk), toU32(titleCjk), 72.0);
    return sim >= 72.0 ? std::min(90.0, sim) : 0.0;
}

double scoreLatinCandidate(const QString& normCand, const QString& normTitle, const QSet<QString>& titleTokenSet) {
    const QStringList allTokens = extractLatinTokens(normCand);
    if (allTokens.isEmpty()) {
        return 0.0;
    }

    QStringList distinctive;
    distinctive.reserve(allTokens.size());
    for (const QString& tok : allTokens) {
        if (!isStopWord(tok) && !distinctive.contains(tok)) {
            distinctive.append(tok);
        }
    }
    if (distinctive.isEmpty()) {
        distinctive = allTokens;
    }

    double best = 0.0;
    const QString phrase = allTokens.join(QLatin1Char(' '));
    if (allTokens.size() >= 2 && normTitle.contains(phrase)) {
        best = 95.0;
    }

    int matchedCount = 0;
    for (const QString& tok : distinctive) {
        const bool exactMatch = titleTokenSet.contains(tok);
        const bool compoundMatch = !exactMatch && tok.size() >= 4 && normTitle.contains(tok);
        if (exactMatch || compoundMatch) {
            ++matchedCount;
        }
    }

    if (matchedCount == distinctive.size()) {
        best = std::max(best, 85.0);
    } else if (distinctive.size() >= 3) {
        const auto required = static_cast<int>(std::ceil(static_cast<double>(distinctive.size()) * 0.6));
        if (matchedCount >= required) {
            const double ratio = static_cast<double>(matchedCount) / static_cast<double>(distinctive.size());
            best = std::max(best, 60.0 + (20.0 * ratio));
        }
    }

    if (best == 0.0 && phrase.size() >= 6) {
        const std::string candUtf8 = distinctive.join(QLatin1Char(' ')).toStdString();
        const std::string titleUtf8 = normTitle.toStdString();
        const double tokenSet = rapidfuzz::fuzz::token_set_ratio(candUtf8, titleUtf8, 82.0);
        if (tokenSet >= 82.0) {
            best = std::min(84.0, tokenSet * 0.9);
        }
    }

    return best;
}

} // namespace

RelevanceMatch RelevanceScorer::evaluate(const TorrentResult& item, const SearchQuery& query) {
    if (query.metadata.has_value() && !query.metadata->imdbId.trimmed().isEmpty()) {
        const QString expectedImdb = query.metadata->imdbId.trimmed().toLower();
        const QString itemImdb = item.imdbId.trimmed().toLower();
        if (!itemImdb.isEmpty()) {
            return {itemImdb == expectedImdb, itemImdb == expectedImdb ? 100.0 : 0.0};
        }
    }

    if (query.metadata.has_value() && !query.metadata->isbn.trimmed().isEmpty()) {
        const QString normIsbn = stripIsbnDecorators(query.metadata->isbn);
        if (normIsbn.size() >= 10) {
            if (stripIsbnDecorators(item.title).contains(normIsbn)) {
                return {true, 100.0};
            }
            for (const QString& tag : item.extraTags) {
                if (stripIsbnDecorators(tag).contains(normIsbn)) {
                    return {true, 100.0};
                }
            }
        }
    }

    QStringList candidates;
    appendCandidateIfValid(candidates, query.effectiveQuery);
    appendCandidateIfValid(candidates, query.rawQuery);
    if (query.metadata.has_value()) {
        appendCandidateIfValid(candidates, query.metadata->title);
        appendCandidateIfValid(candidates, query.metadata->originalTitle);
        for (const QString& alias : query.metadata->searchAliases) {
            appendCandidateIfValid(candidates, alias);
        }
    }

    if (candidates.isEmpty()) {
        if (query.metadata.has_value() && query.metadata->idType != MetadataIdType::None) {
            if (!item.imdbId.trimmed().isEmpty() && query.metadata->idType != MetadataIdType::Imdb) {
                return {false, 0.0};
            }
            if (!query.metadata->idValue.isEmpty() &&
                item.title.contains(query.metadata->idValue, Qt::CaseInsensitive)) {
                return {true, 80.0};
            }
            if (query.metadata->idType == MetadataIdType::Imdb || query.metadata->idType == MetadataIdType::Isbn) {
                return {true, 75.0};
            }
            return {false, 0.0};
        }
        return {true, 50.0};
    }

    const QString normTitle = normalizeText(item.title);
    if (normTitle.isEmpty()) {
        return {false, 0.0};
    }

    const QString titleCjk = extractCjkOnly(normTitle);
    const QStringList titleLatinTokens = extractLatinTokens(normTitle);
    const QSet<QString> titleTokenSet(titleLatinTokens.cbegin(), titleLatinTokens.cend());

    double bestScore = 0.0;
    bool hadMultiCharTerm = false;

    for (const QString& candidate : candidates) {
        const QString normCand = normalizeText(candidate);
        if (normCand.isEmpty()) {
            continue;
        }

        const QString candCjk = extractCjkOnly(normCand);
        if (candCjk.size() >= 2) {
            hadMultiCharTerm = true;
            bestScore = std::max(bestScore, scoreCjkCandidate(candCjk, titleCjk));
        }

        const QStringList candLatin = extractLatinTokens(normCand);
        if (!candLatin.isEmpty()) {
            hadMultiCharTerm = true;
            bestScore = std::max(bestScore, scoreLatinCandidate(normCand, normTitle, titleTokenSet));
        }
    }

    if (!hadMultiCharTerm) {
        for (const QString& candidate : candidates) {
            const QString normCand = normalizeText(candidate);
            if (!normCand.isEmpty() && normTitle.contains(normCand)) {
                bestScore = std::max(bestScore, 70.0);
            }
        }
    }

    return {bestScore > 0.0, bestScore};
}

} // namespace btsearcher
