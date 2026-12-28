// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/SearchResultsMenuBuilder.h"

#include <QAction>
#include <QCoreApplication>
#include <QHeaderView>
#include <QMenu>

#include <ElaMenu.h>

namespace btsearcher::search_menus {

void populateColumnsMenu(QMenu& menu, QHeaderView* header) {
    menu.clear();
    if (header == nullptr || header->model() == nullptr) {
        return;
    }
    const int count = header->count();
    for (int col = 1; col < count; ++col) {
        const QString title = header->model()->headerData(col, Qt::Horizontal).toString();
        QAction* act = menu.addAction(title);
        act->setCheckable(true);
        act->setChecked(!header->isSectionHidden(col));
        QObject::connect(act, &QAction::toggled, header,
                         [header, col](bool checked) { header->setSectionHidden(col, !checked); });
    }
}

void populateItemContextMenu(QMenu& menu, QObject* receiver, const TorrentResult& item, bool isFavorite,
                             const SearchItemMenuActions& actions) {
    auto* elaMenu = dynamic_cast<ElaMenu*>(&menu);
    auto addActionWithIcon = [&menu, elaMenu](ElaIconType::IconName icon, const QString& text) {
        return elaMenu != nullptr ? elaMenu->addElaIconAction(icon, text) : menu.addAction(text);
    };

    const bool hasMagnet = !item.magnetUri.trimmed().isEmpty() || !item.infoHash.trimmed().isEmpty();

    QAction* copyAct = addActionWithIcon(
        ElaIconType::Magnet, QCoreApplication::translate("btsearcher::SearchWorkspaceWidget", "Copy Magnet"));
    copyAct->setEnabled(hasMagnet);
    if (actions.onCopyMagnet) {
        QObject::connect(copyAct, &QAction::triggered, receiver, [cb = actions.onCopyMagnet, item]() { cb(item); });
    }

    QAction* openAct =
        addActionWithIcon(ElaIconType::ArrowUpRightFromSquare,
                          QCoreApplication::translate("btsearcher::SearchWorkspaceWidget", "Open in BT Client"));
    openAct->setEnabled(hasMagnet);
    if (actions.onOpenClient) {
        QObject::connect(openAct, &QAction::triggered, receiver, [cb = actions.onOpenClient, item]() { cb(item); });
    }

    if (!item.torrentDownloadUrl.trimmed().isEmpty()) {
        QAction* dlAct = addActionWithIcon(
            ElaIconType::ArrowDownToLine,
            item.isDirectDownload
                ? QCoreApplication::translate("btsearcher::SearchWorkspaceWidget", "Open Download Link")
                : QCoreApplication::translate("btsearcher::SearchWorkspaceWidget", "Download .torrent"));
        if (actions.onDownloadTorrent) {
            QObject::connect(dlAct, &QAction::triggered, receiver,
                             [cb = actions.onDownloadTorrent, item]() { cb(item); });
        }
    }

    if (!item.detailUrl.trimmed().isEmpty()) {
        QAction* webAct =
            addActionWithIcon(ElaIconType::Globe,
                              QCoreApplication::translate("btsearcher::SearchWorkspaceWidget", "Open Source Webpage"));
        if (actions.onOpenDetailUrl) {
            QObject::connect(webAct, &QAction::triggered, receiver,
                             [cb = actions.onOpenDetailUrl, item]() { cb(item); });
        }
    }

    menu.addSeparator();
    QAction* favAct = addActionWithIcon(
        ElaIconType::Star,
        isFavorite ? QCoreApplication::translate("btsearcher::SearchWorkspaceWidget", "Remove from Favorites")
                   : QCoreApplication::translate("btsearcher::SearchWorkspaceWidget", "Add to Favorites"));
    if (actions.onToggleFavorite) {
        QObject::connect(favAct, &QAction::triggered, receiver, [cb = actions.onToggleFavorite, item]() { cb(item); });
    }
}

} // namespace btsearcher::search_menus
