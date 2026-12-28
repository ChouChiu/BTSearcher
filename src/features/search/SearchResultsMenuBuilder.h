// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/TorrentResult.h"

#include <QList>
#include <QString>

#include <functional>

class QHeaderView;
class QMenu;
class QObject;

namespace btsearcher {

struct SearchItemMenuActions {
    std::function<void(const TorrentResult&)> onCopyMagnet;
    std::function<void(const TorrentResult&)> onOpenClient;
    std::function<void(const TorrentResult&)> onDownloadTorrent;
    std::function<void(const TorrentResult&)> onOpenDetailUrl;
    std::function<void(const TorrentResult&)> onToggleFavorite;
};

namespace search_menus {

void populateColumnsMenu(QMenu& menu, QHeaderView* header);
void populateItemContextMenu(QMenu& menu, QObject* receiver, const TorrentResult& item, bool isFavorite,
                             const SearchItemMenuActions& actions);

} // namespace search_menus

} // namespace btsearcher
