// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "app/AppContext.h"
#include "shared/domain/TorrentResult.h"

#include <QList>
#include <QObject>
#include <QString>

class QWidget;

namespace btsearcher {

class TorrentActionController final : public QObject {
    Q_OBJECT

public:
    TorrentActionController(AppContext& context, QWidget* hostWidget, QObject* parent = nullptr);

    [[nodiscard]] static QString resolveMagnetUri(const TorrentResult& item);

    void copyMagnet(const TorrentResult& item);
    void copyMagnetsBatch(const QList<TorrentResult>& items, const QString& groupLabel = {});
    void openInClient(const TorrentResult& item);
    void downloadTorrent(const TorrentResult& item);
    void openDetailUrl(const TorrentResult& item);
    void toggleFavorite(const TorrentResult& item);

signals:
    void statusMessage(const QString& text);
    void resultUpdated(const TorrentResult& updated);
    void favoriteChanged(const QString& itemId, bool isFavorite);

private:
    void executeCopyMagnet(const TorrentResult& item);
    void executeOpenClient(const TorrentResult& item);
    void executeDownloadTorrent(const TorrentResult& item);

    AppContext& m_context;
    QWidget* m_host = nullptr;
};

} // namespace btsearcher
