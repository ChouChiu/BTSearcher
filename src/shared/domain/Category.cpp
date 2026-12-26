// SPDX-License-Identifier: AGPL-3.0-or-later

#include "shared/domain/Category.h"

#include <QCoreApplication>

namespace btsearcher {

QString categoryToId(Category category) {
    switch (category) {
    case Category::All:
        return QStringLiteral("all");
    case Category::MoviesTV:
        return QStringLiteral("movies_tv");
    case Category::Books:
        return QStringLiteral("books");
    case Category::Games:
        return QStringLiteral("games");
    case Category::Music:
        return QStringLiteral("music");
    case Category::Software:
        return QStringLiteral("software");
    case Category::Anime:
        return QStringLiteral("anime");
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
    if (normalized == QLatin1String("movies_tv") || normalized == QLatin1String("moviestv")
        || normalized == QLatin1String("movies") || normalized == QLatin1String("tv")
        || normalized == QLatin1String("video")) {
        return Category::MoviesTV;
    }
    if (normalized == QLatin1String("books") || normalized == QLatin1String("book")
        || normalized == QLatin1String("ebooks") || normalized == QLatin1String("ebook")) {
        return Category::Books;
    }
    if (normalized == QLatin1String("games") || normalized == QLatin1String("game")) {
        return Category::Games;
    }
    if (normalized == QLatin1String("music") || normalized == QLatin1String("audio")) {
        return Category::Music;
    }
    if (normalized == QLatin1String("software") || normalized == QLatin1String("apps")
        || normalized == QLatin1String("app")) {
        return Category::Software;
    }
    if (normalized == QLatin1String("anime")) {
        return Category::Anime;
    }
    return Category::Other;
}

QString categoryDisplayName(Category category) {
    switch (category) {
    case Category::All:
        return QCoreApplication::translate("Category", "All");
    case Category::MoviesTV:
        return QCoreApplication::translate("Category", "Movies & TV");
    case Category::Books:
        return QCoreApplication::translate("Category", "Books");
    case Category::Games:
        return QCoreApplication::translate("Category", "Games");
    case Category::Music:
        return QCoreApplication::translate("Category", "Music");
    case Category::Software:
        return QCoreApplication::translate("Category", "Software");
    case Category::Anime:
        return QCoreApplication::translate("Category", "Anime");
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
    list.append(Category::MoviesTV);
    list.append(Category::Books);
    list.append(Category::Games);
    list.append(Category::Music);
    list.append(Category::Software);
    list.append(Category::Anime);
    list.append(Category::Other);
    return list;
}

} // namespace btsearcher
