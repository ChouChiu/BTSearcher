// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/domain/Category.h"

#include <QCoreApplication>

namespace btsearcher {

QString categoryToId(Category category) {
    switch (category) {
    case Category::All:
        return QStringLiteral("all");
    case Category::Movies:
        return QStringLiteral("movies");
    case Category::TV:
        return QStringLiteral("tv");
    case Category::Anime:
        return QStringLiteral("anime");
    case Category::Games:
        return QStringLiteral("games");
    case Category::Books:
        return QStringLiteral("books");
    case Category::Comics:
        return QStringLiteral("comics");
    case Category::Audiobooks:
        return QStringLiteral("audiobooks");
    case Category::Music:
        return QStringLiteral("music");
    case Category::Software:
        return QStringLiteral("software");
    case Category::Datasets:
        return QStringLiteral("datasets");
    case Category::Other:
        return QStringLiteral("other");
    }
    return QStringLiteral("other");
}

Category categoryFromId(const QString& id) {
    const QString normalized = id.trimmed().toLower();
    if (normalized == QLatin1String("all") || normalized.isEmpty()) {
        return Category::All;
    }
    if (normalized == QLatin1String("movies") || normalized == QLatin1String("movie") ||
        normalized == QLatin1String("film")) {
        return Category::Movies;
    }
    if (normalized == QLatin1String("tv") || normalized == QLatin1String("series") ||
        normalized == QLatin1String("shows")) {
        return Category::TV;
    }
    if (normalized == QLatin1String("anime")) {
        return Category::Anime;
    }
    if (normalized == QLatin1String("games") || normalized == QLatin1String("game")) {
        return Category::Games;
    }
    if (normalized == QLatin1String("books") || normalized == QLatin1String("book") ||
        normalized == QLatin1String("ebooks") || normalized == QLatin1String("ebook")) {
        return Category::Books;
    }
    if (normalized == QLatin1String("comics") || normalized == QLatin1String("comic") ||
        normalized == QLatin1String("manga")) {
        return Category::Comics;
    }
    if (normalized == QLatin1String("audiobooks") || normalized == QLatin1String("audiobook")) {
        return Category::Audiobooks;
    }
    if (normalized == QLatin1String("music") || normalized == QLatin1String("audio")) {
        return Category::Music;
    }
    if (normalized == QLatin1String("software") || normalized == QLatin1String("apps") ||
        normalized == QLatin1String("app")) {
        return Category::Software;
    }
    if (normalized == QLatin1String("datasets") || normalized == QLatin1String("dataset")) {
        return Category::Datasets;
    }
    return Category::Other;
}

QString categoryDisplayName(Category category) {
    switch (category) {
    case Category::All:
        return QCoreApplication::translate("Category", "All");
    case Category::Movies:
        return QCoreApplication::translate("Category", "Movies");
    case Category::TV:
        return QCoreApplication::translate("Category", "TV");
    case Category::Anime:
        return QCoreApplication::translate("Category", "Anime");
    case Category::Games:
        return QCoreApplication::translate("Category", "Games");
    case Category::Books:
        return QCoreApplication::translate("Category", "Books");
    case Category::Comics:
        return QCoreApplication::translate("Category", "Comics");
    case Category::Audiobooks:
        return QCoreApplication::translate("Category", "Audiobooks");
    case Category::Music:
        return QCoreApplication::translate("Category", "Music");
    case Category::Software:
        return QCoreApplication::translate("Category", "Software");
    case Category::Datasets:
        return QCoreApplication::translate("Category", "Datasets");
    case Category::Other:
        return QCoreApplication::translate("Category", "Other");
    }
    return QCoreApplication::translate("Category", "Other");
}

QList<Category> allCategories(bool includeAll) {
    QList<Category> list;
    if (includeAll) {
        list.append(Category::All);
    }
    list.append(Category::Movies);
    list.append(Category::TV);
    list.append(Category::Anime);
    list.append(Category::Games);
    list.append(Category::Books);
    list.append(Category::Comics);
    list.append(Category::Audiobooks);
    list.append(Category::Music);
    list.append(Category::Software);
    list.append(Category::Datasets);
    list.append(Category::Other);
    return list;
}

} // namespace btsearcher
