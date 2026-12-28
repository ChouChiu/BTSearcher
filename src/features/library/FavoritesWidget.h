// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "features/library/LibraryRepository.h"
#include "shared/domain/TorrentResult.h"

#include <QHash>
#include <QList>
#include <QPoint>
#include <QString>
#include <QWidget>

#include <optional>

class QAction;
class QEvent;
class QLabel;
class QLineEdit;
class QMenu;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QToolButton;

namespace btsearcher {

class FavoritesWidget : public QWidget {
    Q_OBJECT

public:
    explicit FavoritesWidget(LibraryRepository& repo, QWidget* parent = nullptr);

    void refresh();
    void focusFilterInput();
    void retranslateUi();
    bool eventFilter(QObject* watched, QEvent* event) override;

signals:
    void copyMagnetRequested(const btsearcher::TorrentResult& item);
    void openClientRequested(const btsearcher::TorrentResult& item);
    void downloadTorrentRequested(const btsearcher::TorrentResult& item);
    void openDetailUrlRequested(const btsearcher::TorrentResult& item);
    void favoriteRemoved(const QString& resultId);

protected:
    void changeEvent(QEvent* event) override;

private:
    [[nodiscard]] std::optional<TorrentResult> selectedFavorite() const;
    void activateSelectedFavorite();
    void applyFilter();
    void rebuildColumnsMenu();
    void showHeaderColumnsMenu(const QPoint& pos);
    void updateActionStates();
    void updateCountAndEmptyState();
    void updateIcons();
    void updatePaletteStyles();
    void editSelectedNote();
    void removeSelectedFavorite();
    void showContextMenu(const QPoint& pos);
    void openFocusedContextMenu();

    LibraryRepository& m_repo;
    QList<TorrentResult> m_allFavorites;
    QHash<QString, TorrentResult> m_favoritesById;
    bool m_updatingPalette = false;

    QLineEdit* m_filterEdit = nullptr;
    QAction* m_filterIconAction = nullptr;
    QToolButton* m_copyMagnetButton = nullptr;
    QToolButton* m_openClientButton = nullptr;
    QToolButton* m_moreButton = nullptr;
    QMenu* m_moreMenu = nullptr;
    QAction* m_downloadTorrentAction = nullptr;
    QAction* m_openDetailAction = nullptr;
    QAction* m_editNoteAction = nullptr;
    QToolButton* m_columnsButton = nullptr;
    QMenu* m_columnsMenu = nullptr;
    QToolButton* m_removeButton = nullptr;
    QLabel* m_countLabel = nullptr;
    QStackedWidget* m_contentStack = nullptr;
    QTableWidget* m_table = nullptr;
    QWidget* m_emptyPage = nullptr;
    QLabel* m_emptyIconLabel = nullptr;
    QLabel* m_emptyTitleLabel = nullptr;
    QLabel* m_emptyHintLabel = nullptr;
    QPushButton* m_emptyResetFilterButton = nullptr;
};

} // namespace btsearcher
