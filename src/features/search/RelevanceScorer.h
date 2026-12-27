// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/SearchQuery.h"
#include "shared/domain/TorrentResult.h"

namespace btsearcher {

struct RelevanceMatch {
    bool relevant = false;
    double score = 0.0;
};

class RelevanceScorer {
public:
    [[nodiscard]] static RelevanceMatch evaluate(const TorrentResult& item, const SearchQuery& query);
};

} // namespace btsearcher
