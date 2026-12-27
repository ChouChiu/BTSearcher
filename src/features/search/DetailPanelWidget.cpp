// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/DetailPanelWidget.h"

#include "shared/domain/Category.h"

#include <QDesktopServices>
#include <QEvent>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

namespace btsearcher {
namespace {

constexpr int kPosterWidth = 112;
constexpr int kPosterHeight = 164;
constexpr int kMaxPosterCacheEntries = 64;

QString emDash() {
    return QStringLiteral("\u2014");
}

bool hasMagnetOrHash(const TorrentResult& item) {
    return !item.magnetUri.trimmed().isEmpty() || !item.infoHash.trimmed().isEmpty();
}

QString makeWrappableText(const QString& text) {
    QString out;
    out.reserve(text.size() + text.size() / 6);
    for (const QChar ch : text) {
        out.append(ch);
        if (ch == QLatin1Char('.') || ch == QLatin1Char('_') || ch == QLatin1Char('-') || ch == QLatin1Char('/') ||
            ch == QLatin1Char('+')) {
            out.append(QChar(0x200B));
        }
    }
    return out;
}

QString makeWrappableHash(const QString& hash) {
    if (hash.size() <= 16) {
        return hash;
    }
    QString out;
    out.reserve(hash.size() + 8);
    for (qsizetype i = 0; i < hash.size(); ++i) {
        if (i > 0 && (i % 8) == 0) {
            out.append(QChar(0x200B));
        }
        out.append(hash.at(i));
    }
    return out;
}

QLabel* makeValueLabel(QWidget* parent, bool monospace = false) {
    auto* label = new QLabel(parent);
    label->setWordWrap(true);
    label->setMinimumWidth(0);
    label->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    if (monospace) {
        QFont font = label->font();
        font.setStyleHint(QFont::Monospace);
        font.setFamily(QStringLiteral("monospace"));
        label->setFont(font);
    }
    return label;
}

} // namespace

DetailPanelWidget::DetailPanelWidget(HttpClient& http, QWidget* parent) : QWidget(parent), m_http(&http) {
    initUi();
}

DetailPanelWidget::DetailPanelWidget(QWidget* parent) : QWidget(parent) {
    initUi();
}

void DetailPanelWidget::setHttpClient(HttpClient* http) {
    m_http = http;
}

void DetailPanelWidget::initUi() {
    setMinimumWidth(300);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    auto* panelFrame = new QFrame(this);
    panelFrame->setObjectName(QStringLiteral("detailPanel"));
    panelFrame->setFrameShape(QFrame::StyledPanel);
    panelFrame->setFrameShadow(QFrame::Sunken);
    auto* panelLayout = new QVBoxLayout(panelFrame);
    panelLayout->setContentsMargins(0, 0, 0, 0);
    panelLayout->setSpacing(0);

    m_scrollArea = new QScrollArea(panelFrame);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setFrameShape(QFrame::NoFrame);

    auto* scrollHost = new QWidget(m_scrollArea);
    scrollHost->setMinimumWidth(0);
    auto* hostLayout = new QVBoxLayout(scrollHost);
    hostLayout->setContentsMargins(12, 12, 12, 12);
    hostLayout->setSpacing(10);

    // Empty state
    m_emptyStateWidget = new QWidget(scrollHost);
    auto* emptyLayout = new QVBoxLayout(m_emptyStateWidget);
    emptyLayout->setContentsMargins(16, 48, 16, 48);
    m_emptyStateLabel = new QLabel(m_emptyStateWidget);
    m_emptyStateLabel->setAlignment(Qt::AlignCenter);
    m_emptyStateLabel->setWordWrap(true);
    m_emptyStateLabel->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    emptyLayout->addWidget(m_emptyStateLabel);
    hostLayout->addWidget(m_emptyStateWidget);

    // Detail content
    m_contentWidget = new QWidget(scrollHost);
    auto* contentLayout = new QVBoxLayout(m_contentWidget);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(10);

    // Header: Poster + Title + Badges
    auto* headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(10);

    m_posterFrame = new QFrame(m_contentWidget);
    m_posterFrame->setObjectName(QStringLiteral("posterFrame"));
    m_posterFrame->setFrameShape(QFrame::StyledPanel);
    m_posterFrame->setFrameShadow(QFrame::Sunken);
    m_posterFrame->setFixedSize(kPosterWidth + 4, kPosterHeight + 4);
    auto* posterLayout = new QVBoxLayout(m_posterFrame);
    posterLayout->setContentsMargins(2, 2, 2, 2);
    m_posterLabel = new QLabel(m_posterFrame);
    m_posterLabel->setFixedSize(kPosterWidth, kPosterHeight);
    m_posterLabel->setAlignment(Qt::AlignCenter);
    m_posterLabel->setWordWrap(true);
    m_posterLabel->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    posterLayout->addWidget(m_posterLabel);
    headerLayout->addWidget(m_posterFrame, 0, Qt::AlignTop);

    auto* titleCol = new QVBoxLayout();
    titleCol->setSpacing(6);

    m_titleLabel = new QLabel(m_contentWidget);
    m_titleLabel->setWordWrap(true);
    m_titleLabel->setMinimumWidth(0);
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_titleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont titleFont = m_titleLabel->font();
    titleFont.setBold(true);
    titleFont.setPointSize(titleFont.pointSize() + 1);
    m_titleLabel->setFont(titleFont);
    titleCol->addWidget(m_titleLabel);

    m_subtitleLabel = new QLabel(m_contentWidget);
    m_subtitleLabel->setWordWrap(true);
    m_subtitleLabel->setMinimumWidth(0);
    m_subtitleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_subtitleLabel->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    m_subtitleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    titleCol->addWidget(m_subtitleLabel);
    titleCol->addStretch(1);

    headerLayout->addLayout(titleCol, 1);
    contentLayout->addLayout(headerLayout);

    // Badges row (full width below header so Rating + IMDb + TMDb never clip)
    auto* badgesLayout = new QHBoxLayout();
    badgesLayout->setSpacing(6);

    const QString linkBadgeQss = QStringLiteral("color: palette(link); padding: 2px 6px; font-weight: 600;");

    m_ratingBadge = new QLabel(m_contentWidget);
    m_ratingBadge->setObjectName(QStringLiteral("ratingBadge"));
    m_ratingBadge->setStyleSheet(
        QStringLiteral("border: 1px solid palette(mid); border-radius: 4px; padding: 1px 6px; font-weight: 600;"));
    m_ratingBadge->setVisible(false);
    badgesLayout->addWidget(m_ratingBadge);

    m_imdbBadgeButton = new QPushButton(m_contentWidget);
    m_imdbBadgeButton->setFlat(true);
    m_imdbBadgeButton->setStyleSheet(linkBadgeQss);
    m_imdbBadgeButton->setCursor(Qt::PointingHandCursor);
    m_imdbBadgeButton->setVisible(false);
    badgesLayout->addWidget(m_imdbBadgeButton);

    m_tmdbBadgeButton = new QPushButton(m_contentWidget);
    m_tmdbBadgeButton->setFlat(true);
    m_tmdbBadgeButton->setStyleSheet(linkBadgeQss);
    m_tmdbBadgeButton->setCursor(Qt::PointingHandCursor);
    m_tmdbBadgeButton->setVisible(false);
    badgesLayout->addWidget(m_tmdbBadgeButton);

    m_bangumiBadgeButton = new QPushButton(m_contentWidget);
    m_bangumiBadgeButton->setFlat(true);
    m_bangumiBadgeButton->setStyleSheet(linkBadgeQss);
    m_bangumiBadgeButton->setCursor(Qt::PointingHandCursor);
    m_bangumiBadgeButton->setVisible(false);
    badgesLayout->addWidget(m_bangumiBadgeButton);

    m_anilistBadgeButton = new QPushButton(m_contentWidget);
    m_anilistBadgeButton->setFlat(true);
    m_anilistBadgeButton->setStyleSheet(linkBadgeQss);
    m_anilistBadgeButton->setCursor(Qt::PointingHandCursor);
    m_anilistBadgeButton->setVisible(false);
    badgesLayout->addWidget(m_anilistBadgeButton);

    m_vndbBadgeButton = new QPushButton(m_contentWidget);
    m_vndbBadgeButton->setFlat(true);
    m_vndbBadgeButton->setStyleSheet(linkBadgeQss);
    m_vndbBadgeButton->setCursor(Qt::PointingHandCursor);
    m_vndbBadgeButton->setVisible(false);
    badgesLayout->addWidget(m_vndbBadgeButton);

    badgesLayout->addStretch(1);
    contentLayout->addLayout(badgesLayout);

    // Overview
    m_overviewLabel = new QLabel(m_contentWidget);
    m_overviewLabel->setWordWrap(true);
    m_overviewLabel->setMinimumWidth(0);
    m_overviewLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_overviewLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_overviewLabel->setVisible(false);
    contentLayout->addWidget(m_overviewLabel);

    // Action buttons grid
    auto* actionsGrid = new QGridLayout();
    actionsGrid->setSpacing(6);
    actionsGrid->setColumnStretch(0, 1);
    actionsGrid->setColumnStretch(1, 1);

    m_copyMagnetButton = new QPushButton(m_contentWidget);
    m_copyMagnetButton->setIcon(
        QIcon::fromTheme(QStringLiteral("edit-copy"), QIcon(QStringLiteral(":/icons/magnet.svg"))));
    m_copyMagnetButton->setMinimumWidth(0);
    m_copyMagnetButton->setAccessibleName(tr("Copy magnet link"));

    m_openClientButton = new QPushButton(m_contentWidget);
    m_openClientButton->setIcon(QIcon::fromTheme(
        QStringLiteral("document-open-remote"),
        QIcon::fromTheme(QStringLiteral("internet-web-browser"), QIcon(QStringLiteral(":/icons/external.svg")))));
    m_openClientButton->setMinimumWidth(0);
    m_openClientButton->setAccessibleName(tr("Open in BitTorrent client"));

    m_downloadTorrentButton = new QPushButton(m_contentWidget);
    m_downloadTorrentButton->setIcon(
        QIcon::fromTheme(QStringLiteral("download"), QIcon(QStringLiteral(":/icons/download.svg"))));
    m_downloadTorrentButton->setMinimumWidth(0);
    m_downloadTorrentButton->setAccessibleName(tr("Download torrent or file"));

    m_openDetailButton = new QPushButton(m_contentWidget);
    m_openDetailButton->setIcon(
        QIcon::fromTheme(QStringLiteral("internet-web-browser"), QIcon(QStringLiteral(":/icons/external.svg"))));
    m_openDetailButton->setMinimumWidth(0);
    m_openDetailButton->setAccessibleName(tr("Open source webpage"));

    m_toggleFavoriteButton = new QPushButton(m_contentWidget);
    m_toggleFavoriteButton->setIcon(
        QIcon::fromTheme(QStringLiteral("non-starred-symbolic"),
                         QIcon::fromTheme(QStringLiteral("bookmarks"), QIcon(QStringLiteral(":/icons/star.svg")))));
    m_toggleFavoriteButton->setMinimumWidth(0);
    m_toggleFavoriteButton->setAccessibleName(tr("Toggle favorite"));

    actionsGrid->addWidget(m_copyMagnetButton, 0, 0);
    actionsGrid->addWidget(m_openClientButton, 0, 1);
    actionsGrid->addWidget(m_downloadTorrentButton, 1, 0);
    actionsGrid->addWidget(m_openDetailButton, 1, 1);
    actionsGrid->addWidget(m_toggleFavoriteButton, 2, 0, 1, 2);
    contentLayout->addLayout(actionsGrid);

    // Technical metadata card
    auto* metaCard = new QFrame(m_contentWidget);
    metaCard->setObjectName(QStringLiteral("detailMetaCard"));
    metaCard->setFrameShape(QFrame::StyledPanel);
    metaCard->setFrameShadow(QFrame::Sunken);
    auto* form = new QFormLayout(metaCard);
    form->setContentsMargins(10, 10, 10, 10);
    form->setSpacing(6);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    const QString mutedQss = QStringLiteral("color: palette(placeholder-text);");
    auto makeFieldLabel = [metaCard, &mutedQss]() {
        auto* label = new QLabel(metaCard);
        label->setStyleSheet(mutedQss);
        return label;
    };

    m_siteFieldLabel = makeFieldLabel();
    m_siteValueLabel = makeValueLabel(metaCard);
    form->addRow(m_siteFieldLabel, m_siteValueLabel);

    m_categoryFieldLabel = makeFieldLabel();
    m_categoryValueLabel = makeValueLabel(metaCard);
    form->addRow(m_categoryFieldLabel, m_categoryValueLabel);

    m_versionFieldLabel = makeFieldLabel();
    m_versionValueLabel = makeValueLabel(metaCard);
    form->addRow(m_versionFieldLabel, m_versionValueLabel);

    m_releaseGroupFieldLabel = makeFieldLabel();
    m_releaseGroupValueLabel = makeValueLabel(metaCard);
    form->addRow(m_releaseGroupFieldLabel, m_releaseGroupValueLabel);

    m_episodeFieldLabel = makeFieldLabel();
    m_episodeValueLabel = makeValueLabel(metaCard);
    form->addRow(m_episodeFieldLabel, m_episodeValueLabel);

    m_videoFieldLabel = makeFieldLabel();
    m_videoValueLabel = makeValueLabel(metaCard);
    form->addRow(m_videoFieldLabel, m_videoValueLabel);

    m_audioFieldLabel = makeFieldLabel();
    m_audioValueLabel = makeValueLabel(metaCard);
    form->addRow(m_audioFieldLabel, m_audioValueLabel);

    m_sizeFieldLabel = makeFieldLabel();
    m_sizeValueLabel = makeValueLabel(metaCard);
    form->addRow(m_sizeFieldLabel, m_sizeValueLabel);

    m_peersFieldLabel = makeFieldLabel();
    m_peersValueLabel = makeValueLabel(metaCard);
    form->addRow(m_peersFieldLabel, m_peersValueLabel);

    m_uploadTimeFieldLabel = makeFieldLabel();
    m_uploadTimeValueLabel = makeValueLabel(metaCard);
    form->addRow(m_uploadTimeFieldLabel, m_uploadTimeValueLabel);

    m_infoHashFieldLabel = makeFieldLabel();
    m_infoHashValueLabel = makeValueLabel(metaCard, true);
    form->addRow(m_infoHashFieldLabel, m_infoHashValueLabel);

    m_tagsFieldLabel = makeFieldLabel();
    m_tagsValueLabel = makeValueLabel(metaCard);
    form->addRow(m_tagsFieldLabel, m_tagsValueLabel);

    contentLayout->addWidget(metaCard);
    contentLayout->addStretch(1);

    hostLayout->addWidget(m_contentWidget);
    hostLayout->addStretch(1);

    m_scrollArea->setWidget(scrollHost);
    panelLayout->addWidget(m_scrollArea, 1);
    outerLayout->addWidget(panelFrame, 1);

    // Connections
    connect(m_copyMagnetButton, &QPushButton::clicked, this, [this]() {
        if (m_currentResult.has_value()) {
            emit copyMagnetRequested(*m_currentResult);
        }
    });
    connect(m_openClientButton, &QPushButton::clicked, this, [this]() {
        if (m_currentResult.has_value()) {
            emit openClientRequested(*m_currentResult);
        }
    });
    connect(m_downloadTorrentButton, &QPushButton::clicked, this, [this]() {
        if (m_currentResult.has_value()) {
            emit downloadTorrentRequested(*m_currentResult);
        }
    });
    connect(m_openDetailButton, &QPushButton::clicked, this, [this]() {
        if (m_currentResult.has_value()) {
            emit openDetailUrlRequested(*m_currentResult);
        }
    });
    connect(m_toggleFavoriteButton, &QPushButton::clicked, this, [this]() {
        if (m_currentResult.has_value()) {
            emit toggleFavoriteRequested(*m_currentResult);
        }
    });

    connect(m_imdbBadgeButton, &QPushButton::clicked, this, [this]() {
        const QString imdbId = m_imdbBadgeButton->property("imdbId").toString();
        if (!imdbId.isEmpty()) {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.imdb.com/title/%1/").arg(imdbId)));
        }
    });
    connect(m_tmdbBadgeButton, &QPushButton::clicked, this, [this]() {
        const QString tmdbId = m_tmdbBadgeButton->property("tmdbId").toString();
        if (!tmdbId.isEmpty()) {
            const QString mediaType =
                (m_metadataContext.has_value() && m_metadataContext->idType == MetadataIdType::TmdbTv)
                    ? QStringLiteral("tv")
                    : QStringLiteral("movie");
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://www.themoviedb.org/%1/%2").arg(mediaType, tmdbId)));
        }
    });
    connect(m_bangumiBadgeButton, &QPushButton::clicked, this, [this]() {
        const QString bangumiId = m_bangumiBadgeButton->property("bangumiId").toString();
        if (!bangumiId.isEmpty()) {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://bgm.tv/subject/%1").arg(bangumiId)));
        }
    });
    connect(m_anilistBadgeButton, &QPushButton::clicked, this, [this]() {
        const QString anilistId = m_anilistBadgeButton->property("anilistId").toString();
        if (!anilistId.isEmpty()) {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://anilist.co/anime/%1").arg(anilistId)));
        }
    });
    connect(m_vndbBadgeButton, &QPushButton::clicked, this, [this]() {
        const QString vndbId = m_vndbBadgeButton->property("vndbId").toString();
        if (!vndbId.isEmpty()) {
            QDesktopServices::openUrl(QUrl(QStringLiteral("https://vndb.org/%1").arg(vndbId)));
        }
    });

    retranslateUi();
    refreshDisplay();
}

void DetailPanelWidget::setResult(const std::optional<TorrentResult>& result, bool isFavorite) {
    m_currentResult = result;
    m_isFavorite = isFavorite;
    refreshDisplay();
}

void DetailPanelWidget::setMetadataContext(const std::optional<MetadataInfo>& info) {
    m_metadataContext = info;
    refreshDisplay();
}

void DetailPanelWidget::setFavoriteState(bool isFavorite) {
    m_isFavorite = isFavorite;
    updateActionStates();
}

void DetailPanelWidget::retranslateUi() {
    m_emptyStateLabel->setText(tr("Select a torrent result to view details"));

    m_copyMagnetButton->setText(tr("Copy Magnet"));
    m_openClientButton->setText(tr("Open in BT Client"));
    m_downloadTorrentButton->setText(tr("Download .torrent"));
    m_openDetailButton->setText(tr("Open Webpage"));

    m_siteFieldLabel->setText(tr("Site:"));
    m_categoryFieldLabel->setText(tr("Category:"));
    m_versionFieldLabel->setText(tr("Version:"));
    m_releaseGroupFieldLabel->setText(tr("Release Group:"));
    m_episodeFieldLabel->setText(tr("Episode:"));
    m_videoFieldLabel->setText(tr("Video:"));
    m_audioFieldLabel->setText(tr("Audio:"));
    m_sizeFieldLabel->setText(tr("Size:"));
    m_peersFieldLabel->setText(tr("Seeders / Leechers:"));
    m_uploadTimeFieldLabel->setText(tr("Upload Time:"));
    m_infoHashFieldLabel->setText(tr("InfoHash:"));
    m_tagsFieldLabel->setText(tr("Tags:"));

    refreshDisplay();
}

void DetailPanelWidget::changeEvent(QEvent* event) {
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

void DetailPanelWidget::refreshDisplay() {
    const bool hasResult = m_currentResult.has_value();
    m_emptyStateWidget->setVisible(!hasResult);
    m_contentWidget->setVisible(hasResult);

    if (!hasResult) {
        ++m_posterGeneration;
        m_activePosterUrl.clear();
        setPosterPlaceholder(tr("No Poster"));
        return;
    }

    const TorrentResult& item = *m_currentResult;

    m_titleLabel->setText(makeWrappableText(item.title));
    m_titleLabel->setToolTip(item.title);

    // Original title & Year subtitle from metadata context (if available)
    QStringList subtitleParts;
    if (m_metadataContext.has_value()) {
        const QString orig = m_metadataContext->originalTitle.trimmed();
        const QString metaTitle = m_metadataContext->title.trimmed();
        if (!orig.isEmpty() && orig.compare(item.title, Qt::CaseInsensitive) != 0) {
            subtitleParts.append(orig);
        } else if (!metaTitle.isEmpty() && metaTitle.compare(item.title, Qt::CaseInsensitive) != 0) {
            subtitleParts.append(metaTitle);
        }
        if (m_metadataContext->year > 0) {
            subtitleParts.append(QString::number(m_metadataContext->year));
        }
    }
    const QString subtitle = subtitleParts.join(QStringLiteral(" \u00B7 "));
    m_subtitleLabel->setText(makeWrappableText(subtitle));
    m_subtitleLabel->setVisible(!subtitle.isEmpty());

    // Rating badge
    double effectiveRating = item.rating;
    if (effectiveRating < 0.0 && m_metadataContext.has_value()) {
        effectiveRating = m_metadataContext->rating;
    }
    if (effectiveRating >= 0.0) {
        m_ratingBadge->setText(QStringLiteral("\u2605 %1").arg(QString::number(effectiveRating, 'f', 1)));
        m_ratingBadge->setVisible(true);
    } else {
        m_ratingBadge->setVisible(false);
    }

    // IMDb & TMDb badges
    QString imdbId = item.imdbId;
    if (imdbId.isEmpty() && m_metadataContext.has_value()) {
        imdbId = m_metadataContext->imdbId;
    }
    if (!imdbId.isEmpty()) {
        m_imdbBadgeButton->setText(QStringLiteral("IMDb: %1").arg(imdbId));
        m_imdbBadgeButton->setProperty("imdbId", imdbId);
        m_imdbBadgeButton->setToolTip(tr("Open %1 on IMDb").arg(imdbId));
        m_imdbBadgeButton->setVisible(true);
    } else {
        m_imdbBadgeButton->setVisible(false);
    }

    QString tmdbId = item.tmdbId;
    if (tmdbId.isEmpty() && m_metadataContext.has_value()) {
        tmdbId = m_metadataContext->tmdbId;
    }
    if (!tmdbId.isEmpty()) {
        m_tmdbBadgeButton->setText(QStringLiteral("TMDb: %1").arg(tmdbId));
        m_tmdbBadgeButton->setProperty("tmdbId", tmdbId);
        m_tmdbBadgeButton->setToolTip(tr("Open %1 on TMDb").arg(tmdbId));
        m_tmdbBadgeButton->setVisible(true);
    } else {
        m_tmdbBadgeButton->setVisible(false);
    }

    QString bangumiId = item.bangumiId;
    if (bangumiId.isEmpty() && m_metadataContext.has_value()) {
        bangumiId = m_metadataContext->bangumiId;
    }
    if (!bangumiId.isEmpty()) {
        m_bangumiBadgeButton->setText(QStringLiteral("Bangumi: %1").arg(bangumiId));
        m_bangumiBadgeButton->setProperty("bangumiId", bangumiId);
        m_bangumiBadgeButton->setToolTip(tr("Open %1 on Bangumi").arg(bangumiId));
        m_bangumiBadgeButton->setVisible(true);
    } else {
        m_bangumiBadgeButton->setVisible(false);
    }

    QString anilistId = item.anilistId;
    if (anilistId.isEmpty() && m_metadataContext.has_value()) {
        anilistId = m_metadataContext->anilistId;
    }
    if (!anilistId.isEmpty()) {
        m_anilistBadgeButton->setText(QStringLiteral("AniList: %1").arg(anilistId));
        m_anilistBadgeButton->setProperty("anilistId", anilistId);
        m_anilistBadgeButton->setToolTip(tr("Open %1 on AniList").arg(anilistId));
        m_anilistBadgeButton->setVisible(true);
    } else {
        m_anilistBadgeButton->setVisible(false);
    }

    QString vndbId = item.vndbId;
    if (vndbId.isEmpty() && m_metadataContext.has_value()) {
        vndbId = m_metadataContext->vndbId;
    }
    if (!vndbId.isEmpty()) {
        m_vndbBadgeButton->setText(QStringLiteral("VNDB: %1").arg(vndbId));
        m_vndbBadgeButton->setProperty("vndbId", vndbId);
        m_vndbBadgeButton->setToolTip(tr("Open %1 on VNDB").arg(vndbId));
        m_vndbBadgeButton->setVisible(true);
    } else {
        m_vndbBadgeButton->setVisible(false);
    }

    // Overview
    QString overview = item.overview.trimmed();
    if (overview.isEmpty() && m_metadataContext.has_value()) {
        overview = m_metadataContext->overview.trimmed();
    }
    m_overviewLabel->setText(overview);
    m_overviewLabel->setVisible(!overview.isEmpty());

    // Poster
    QString posterUrl = item.posterUrl.trimmed();
    if (posterUrl.isEmpty() && m_metadataContext.has_value()) {
        posterUrl = m_metadataContext->posterUrl.trimmed();
    }
    loadPosterAsync(posterUrl);

    // Structured technical grid
    const QString siteName = !item.providerName.isEmpty() ? item.providerName : item.providerId;
    m_siteValueLabel->setText(siteName.isEmpty() ? emDash() : siteName);
    m_categoryValueLabel->setText(categoryDisplayName(item.category));
    m_versionValueLabel->setText(item.version.isEmpty() ? emDash() : item.version);
    m_releaseGroupValueLabel->setText(item.releaseGroup.isEmpty() ? emDash() : item.releaseGroup);
    m_episodeValueLabel->setText(item.episodeLabel.isEmpty() ? emDash() : item.episodeLabel);
    m_videoValueLabel->setText(item.videoQuality.isEmpty() ? emDash() : item.videoQuality);
    m_audioValueLabel->setText(item.audioQuality.isEmpty() ? emDash() : item.audioQuality);
    m_sizeValueLabel->setText(item.sizeBytes >= 0 ? formatSizeBytes(item.sizeBytes) : emDash());

    const QString sText = item.seeders >= 0 ? QString::number(item.seeders) : emDash();
    const QString lText = item.leechers >= 0 ? QString::number(item.leechers) : emDash();
    m_peersValueLabel->setText(QStringLiteral("%1 / %2").arg(sText, lText));

    m_uploadTimeValueLabel->setText(item.uploadTime.isValid()
                                        ? item.uploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                                        : emDash());
    m_infoHashValueLabel->setText(item.infoHash.isEmpty() ? emDash() : makeWrappableHash(item.infoHash));
    m_infoHashValueLabel->setToolTip(item.infoHash);
    m_tagsValueLabel->setText(item.extraTags.isEmpty() ? emDash()
                                                       : makeWrappableText(item.extraTags.join(QStringLiteral(", "))));

    updateActionStates();
}

void DetailPanelWidget::updateActionStates() {
    const bool hasResult = m_currentResult.has_value();
    const bool hasMagnet = hasResult && hasMagnetOrHash(*m_currentResult);
    const bool hasTorrentUrl = hasResult && !m_currentResult->torrentDownloadUrl.trimmed().isEmpty();
    const bool hasDetailUrl = hasResult && !m_currentResult->detailUrl.trimmed().isEmpty();

    m_copyMagnetButton->setEnabled(hasMagnet);
    m_openClientButton->setEnabled(hasMagnet);
    m_downloadTorrentButton->setEnabled(hasTorrentUrl);
    m_downloadTorrentButton->setText((hasResult && m_currentResult->isDirectDownload) ? tr("Open Download Link")
                                                                                      : tr("Download .torrent"));
    m_openDetailButton->setEnabled(hasDetailUrl);
    m_toggleFavoriteButton->setEnabled(hasResult);

    if (m_isFavorite) {
        m_toggleFavoriteButton->setText(tr("Remove Favorite"));
        m_toggleFavoriteButton->setIcon(QIcon::fromTheme(
            QStringLiteral("starred-symbolic"),
            QIcon::fromTheme(QStringLiteral("rating"), QIcon(QStringLiteral(":/icons/star_filled.svg")))));
    } else {
        m_toggleFavoriteButton->setText(tr("Add to Favorites"));
        m_toggleFavoriteButton->setIcon(
            QIcon::fromTheme(QStringLiteral("non-starred-symbolic"),
                             QIcon::fromTheme(QStringLiteral("bookmarks"), QIcon(QStringLiteral(":/icons/star.svg")))));
    }
}

void DetailPanelWidget::loadPosterAsync(const QString& posterUrl) {
    if (posterUrl.isEmpty()) {
        ++m_posterGeneration;
        m_activePosterUrl.clear();
        setPosterPlaceholder(tr("No Poster"));
        return;
    }

    if (const auto cached = m_posterCache.constFind(posterUrl); cached != m_posterCache.constEnd()) {
        m_activePosterUrl = posterUrl;
        m_posterLabel->setText(QString());
        m_posterLabel->setPixmap(cached.value());
        return;
    }

    if (posterUrl == m_activePosterUrl) {
        return;
    }

    if (m_http == nullptr) {
        setPosterPlaceholder(tr("No Poster"));
        return;
    }

    const QUrl url(posterUrl);
    if (!url.isValid() || url.scheme().isEmpty()) {
        setPosterPlaceholder(tr("No Poster"));
        return;
    }

    ++m_posterGeneration;
    const quint64 generation = m_posterGeneration;
    m_activePosterUrl = posterUrl;
    setPosterPlaceholder(tr("Loading..."));

    RequestOptions options;
    options.timeoutMs = 10000;
    options.followRedirects = true;

    m_http->get(url, options, this, [this, generation, posterUrl](std::expected<HttpResponse, QString> response) {
        if (generation != m_posterGeneration) {
            return;
        }
        if (!response.has_value() || !response->isSuccess() || response->body.isEmpty()) {
            setPosterPlaceholder(tr("No Poster"));
            return;
        }

        QPixmap pixmap;
        if (!pixmap.loadFromData(response->body)) {
            setPosterPlaceholder(tr("No Poster"));
            return;
        }

        const QPixmap scaled =
            pixmap.scaled(kPosterWidth, kPosterHeight, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (m_posterCache.size() >= kMaxPosterCacheEntries) {
            m_posterCache.clear();
        }
        m_posterCache.insert(posterUrl, scaled);
        m_posterLabel->setText(QString());
        m_posterLabel->setPixmap(scaled);
    });
}

void DetailPanelWidget::setPosterPlaceholder(const QString& text) {
    m_posterLabel->setPixmap(QPixmap());
    m_posterLabel->setText(text);
}

} // namespace btsearcher
