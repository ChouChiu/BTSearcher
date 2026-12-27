// SPDX-License-Identifier: AGPL-3.0-or-later

#pragma once

#include "shared/domain/MetadataInfo.h"
#include "shared/domain/TorrentResult.h"
#include "shared/net/HttpClient.h"

#include <QHash>
#include <QPixmap>
#include <QString>
#include <QWidget>
#include <QtTypes>

#include <optional>

class QEvent;
class QFormLayout;
class QFrame;
class QLabel;
class QPushButton;
class QScrollArea;
class QToolButton;
class QVBoxLayout;

namespace btsearcher {

class DetailPanelWidget : public QWidget {
    Q_OBJECT

public:
    explicit DetailPanelWidget(HttpClient& http, QWidget* parent = nullptr);
    explicit DetailPanelWidget(QWidget* parent = nullptr);

    void setHttpClient(HttpClient* http);
    void setResult(const std::optional<TorrentResult>& result, bool isFavorite);
    void setMetadataContext(const std::optional<MetadataInfo>& info);
    void setFavoriteState(bool isFavorite);
    void retranslateUi();

    [[nodiscard]] QWidget* firstFocusWidget() const noexcept;
    [[nodiscard]] QWidget* lastFocusWidget() const noexcept;

signals:
    void copyMagnetRequested(const TorrentResult& result);
    void openClientRequested(const TorrentResult& result);
    void downloadTorrentRequested(const TorrentResult& result);
    void openDetailUrlRequested(const TorrentResult& result);
    void toggleFavoriteRequested(const TorrentResult& result);

protected:
    void changeEvent(QEvent* event) override;

private:
    void initUi();
    void buildEmptyState(QVBoxLayout* hostLayout);
    void buildHeaderSection(QVBoxLayout* contentLayout);
    void buildBadgesSection(QVBoxLayout* contentLayout);
    void buildActionsSection(QVBoxLayout* contentLayout);
    void buildMetadataSection(QVBoxLayout* contentLayout);
    void connectSignals();

    void refreshDisplay();
    void refreshHeader(const TorrentResult& item);
    void refreshBadges(const TorrentResult& item);
    void refreshMetadataForm(const TorrentResult& item);
    void updateActionStates();
    void updateThemeStyling();
    void loadPosterAsync(const QString& posterUrl);
    void setPosterPlaceholder(const QString& text);

    HttpClient* m_http = nullptr;
    std::optional<TorrentResult> m_currentResult;
    std::optional<MetadataInfo> m_metadataContext;
    bool m_isFavorite = false;
    bool m_updatingTheme = false;
    quint64 m_posterGeneration = 0;
    QString m_activePosterUrl;
    QHash<QString, QPixmap> m_posterCache;

    QScrollArea* m_scrollArea = nullptr;
    QWidget* m_emptyStateWidget = nullptr;
    QLabel* m_emptyStateIcon = nullptr;
    QLabel* m_emptyStateLabel = nullptr;
    QWidget* m_contentWidget = nullptr;

    QFrame* m_posterFrame = nullptr;
    QLabel* m_posterLabel = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_subtitleLabel = nullptr;
    QLabel* m_summaryStatsLabel = nullptr;

    QWidget* m_badgesContainer = nullptr;
    QLabel* m_ratingBadge = nullptr;
    QPushButton* m_imdbBadgeButton = nullptr;
    QPushButton* m_tmdbBadgeButton = nullptr;
    QPushButton* m_bangumiBadgeButton = nullptr;
    QPushButton* m_anilistBadgeButton = nullptr;
    QPushButton* m_vndbBadgeButton = nullptr;
    QLabel* m_overviewLabel = nullptr;

    QPushButton* m_copyMagnetButton = nullptr;
    QPushButton* m_openClientButton = nullptr;
    QToolButton* m_downloadTorrentButton = nullptr;
    QToolButton* m_openDetailButton = nullptr;
    QToolButton* m_toggleFavoriteButton = nullptr;

    QFrame* m_metaDivider = nullptr;
    QFormLayout* m_metaForm = nullptr;
    QLabel* m_siteFieldLabel = nullptr;
    QLabel* m_siteValueLabel = nullptr;
    QLabel* m_categoryFieldLabel = nullptr;
    QLabel* m_categoryValueLabel = nullptr;
    QLabel* m_versionFieldLabel = nullptr;
    QLabel* m_versionValueLabel = nullptr;
    QLabel* m_releaseGroupFieldLabel = nullptr;
    QLabel* m_releaseGroupValueLabel = nullptr;
    QLabel* m_episodeFieldLabel = nullptr;
    QLabel* m_episodeValueLabel = nullptr;
    QLabel* m_videoFieldLabel = nullptr;
    QLabel* m_videoValueLabel = nullptr;
    QLabel* m_audioFieldLabel = nullptr;
    QLabel* m_audioValueLabel = nullptr;
    QLabel* m_sizeFieldLabel = nullptr;
    QLabel* m_sizeValueLabel = nullptr;
    QLabel* m_peersFieldLabel = nullptr;
    QLabel* m_peersValueLabel = nullptr;
    QLabel* m_uploadTimeFieldLabel = nullptr;
    QLabel* m_uploadTimeValueLabel = nullptr;
    QLabel* m_infoHashFieldLabel = nullptr;
    QLabel* m_infoHashValueLabel = nullptr;
    QLabel* m_tagsFieldLabel = nullptr;
    QLabel* m_tagsValueLabel = nullptr;
};

} // namespace btsearcher
