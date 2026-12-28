// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include <QList>
#include <QMetaType>
#include <QString>

namespace btsearcher {

enum class Category { All, Movies, TV, Anime, Games, Books, Comics, Audiobooks, Music, Software, Datasets, Other };

[[nodiscard]] QString categoryToId(Category category);
[[nodiscard]] Category categoryFromId(const QString& id);
[[nodiscard]] QString categoryDisplayName(Category category);
[[nodiscard]] QList<Category> allCategories(bool includeAll = true);

} // namespace btsearcher

Q_DECLARE_METATYPE(btsearcher::Category)
