// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/DetailPanelWidget.h"

#include "shared/domain/Category.h"
#include "shared/ui/FluentUiHelpers.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QApplication>
#include <QColor>
#include <QDesktopServices>
#include <QEvent>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPalette>
#include <QScrollArea>
#include <QUrl>
#include <QVBoxLayout>

#include <ElaFlowLayout.h>
#include <ElaIcon.h>
#include <ElaPushButton.h>
#include <ElaScrollBar.h>
#include <ElaTheme.h>
#include <ElaToolButton.h>

namespace btsearcher {
namespace {

constexpr int kPosterWidth = 96;
constexpr int kPosterHeight = 140;
constexpr int kMaxPosterCacheEntries = 64;

bool hasMagnetOrHash(const TorrentResult& item) {
    return !item.magnetUri.trimmed().isEmpty() || !item.infoHash.trimmed().isEmpty();
}

void applyMutedPalette(QLabel* label, const QPalette& basePal, const QColor& mutedColor) {
    if (label == nullptr) {
        return;
    }
    QPalette pal = basePal;
    pal.setColor(QPalette::WindowText, mutedColor);
    label->setPalette(pal);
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

void configureExternalChip(QPushButton* button, const char* propName, const QString& idValue, const QString& label,
                           const QString& actionText, bool& anyVisible) {
    if (button == nullptr) {
        return;
    }
    if (!idValue.isEmpty()) {
        button->setText(label);
        button->setProperty(propName, idValue);
        button->setToolTip(actionText);
        button->setAccessibleName(actionText);
        button->setVisible(true);
        anyVisible = true;
    } else {
        button->setVisible(false);
    }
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
    setMinimumWidth(280);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(4, 0, 0, 0);
    outerLayout->setSpacing(0);

    auto* panelFrame = new FluentCardFrame(this, 8, true);
    panelFrame->setObjectName(QStringLiteral("detailPanel"));
    auto* panelLayout = new QVBoxLayout(panelFrame);
    panelLayout->setContentsMargins(1, 1, 1, 1);
    panelLayout->setSpacing(0);

    m_scrollArea = new QScrollArea(panelFrame);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setVerticalScrollBar(new ElaScrollBar(m_scrollArea));
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->viewport()->setAutoFillBackground(false);

    auto* scrollHost = new QWidget(m_scrollArea);
    scrollHost->setAutoFillBackground(false);
    scrollHost->setMinimumWidth(0);
    auto* hostLayout = new QVBoxLayout(scrollHost);
    hostLayout->setContentsMargins(14, 12, 14, 14);
    hostLayout->setSpacing(10);

    buildEmptyState(hostLayout);

    m_contentWidget = new QWidget(scrollHost);
    auto* contentLayout = new QVBoxLayout(m_contentWidget);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(10);

    buildHeaderSection(contentLayout);
    buildBadgesSection(contentLayout);

    m_overviewLabel = new QLabel(m_contentWidget);
    m_overviewLabel->setWordWrap(true);
    m_overviewLabel->setMinimumWidth(0);
    m_overviewLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_overviewLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_overviewLabel->setVisible(false);
    contentLayout->addWidget(m_overviewLabel);

    buildActionsSection(contentLayout);
    buildMetadataSection(contentLayout);
    contentLayout->addStretch(1);

    hostLayout->addWidget(m_contentWidget);
    hostLayout->addStretch(1);

    m_scrollArea->setWidget(scrollHost);
    panelLayout->addWidget(m_scrollArea, 1);
    outerLayout->addWidget(panelFrame, 1);

    QWidget::setTabOrder(m_imdbBadgeButton, m_tmdbBadgeButton);
    QWidget::setTabOrder(m_tmdbBadgeButton, m_bangumiBadgeButton);
    QWidget::setTabOrder(m_bangumiBadgeButton, m_anilistBadgeButton);
    QWidget::setTabOrder(m_anilistBadgeButton, m_vndbBadgeButton);
    QWidget::setTabOrder(m_vndbBadgeButton, m_copyMagnetButton);
    QWidget::setTabOrder(m_copyMagnetButton, m_openClientButton);
    QWidget::setTabOrder(m_openClientButton, m_downloadTorrentButton);
    QWidget::setTabOrder(m_downloadTorrentButton, m_openDetailButton);
    QWidget::setTabOrder(m_openDetailButton, m_toggleFavoriteButton);

    connectSignals();
    updateThemeStyling();
    retranslateUi();
    refreshDisplay();
}

void DetailPanelWidget::buildEmptyState(QVBoxLayout* hostLayout) {
    m_emptyStateWidget = new QWidget(m_scrollArea);
    auto* emptyLayout = new QVBoxLayout(m_emptyStateWidget);
    emptyLayout->setContentsMargins(16, 64, 16, 48);
    emptyLayout->setSpacing(10);
    m_emptyStateIcon = new QLabel(m_emptyStateWidget);
    m_emptyStateIcon->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(m_emptyStateIcon, 0, Qt::AlignCenter);
    m_emptyStateLabel = new QLabel(m_emptyStateWidget);
    m_emptyStateLabel->setAlignment(Qt::AlignCenter);
    m_emptyStateLabel->setWordWrap(true);
    emptyLayout->addWidget(m_emptyStateLabel);
    hostLayout->addWidget(m_emptyStateWidget);
}

void DetailPanelWidget::buildHeaderSection(QVBoxLayout* contentLayout) {
    auto* headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(10);

    m_posterFrame = new QFrame(m_contentWidget);
    m_posterFrame->setObjectName(QStringLiteral("posterFrame"));
    m_posterFrame->setFrameShape(QFrame::NoFrame);
    m_posterFrame->setFixedSize(kPosterWidth + 4, kPosterHeight + 4);
    m_posterFrame->setVisible(false);
    auto* posterLayout = new QVBoxLayout(m_posterFrame);
    posterLayout->setContentsMargins(2, 2, 2, 2);
    m_posterLabel = new QLabel(m_posterFrame);
    m_posterLabel->setFixedSize(kPosterWidth, kPosterHeight);
    m_posterLabel->setAlignment(Qt::AlignCenter);
    m_posterLabel->setWordWrap(true);
    m_posterLabel->setAccessibleName(tr("Poster image"));
    posterLayout->addWidget(m_posterLabel);
    headerLayout->addWidget(m_posterFrame, 0, Qt::AlignTop);

    auto* titleCol = new QVBoxLayout();
    titleCol->setContentsMargins(0, 0, 0, 0);
    titleCol->setSpacing(4);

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
    m_subtitleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_subtitleLabel->setVisible(false);
    titleCol->addWidget(m_subtitleLabel);

    m_summaryStatsLabel = new QLabel(m_contentWidget);
    m_summaryStatsLabel->setWordWrap(true);
    m_summaryStatsLabel->setMinimumWidth(0);
    m_summaryStatsLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_summaryStatsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_summaryStatsLabel->setVisible(false);
    titleCol->addWidget(m_summaryStatsLabel);

    titleCol->addStretch(1);
    headerLayout->addLayout(titleCol, 1);
    contentLayout->addLayout(headerLayout);
}

void DetailPanelWidget::buildBadgesSection(QVBoxLayout* contentLayout) {
    m_badgesContainer = new QWidget(m_contentWidget);
    m_badgesContainer->setVisible(false);
    m_badgesContainer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    auto* badgesLayout = new ElaFlowLayout(m_badgesContainer, 0, 6, 6);
    badgesLayout->setIsAnimation(false);

    m_ratingBadge = new QLabel(m_badgesContainer);
    m_ratingBadge->setObjectName(QStringLiteral("ratingBadge"));
    m_ratingBadge->setVisible(false);
    badgesLayout->addWidget(m_ratingBadge);

    auto makeLinkButton = [this, badgesLayout]() {
        auto* btn = new QPushButton(m_badgesContainer);
        btn->setFlat(true);
        btn->setAutoDefault(false);
        btn->setFocusPolicy(Qt::StrongFocus);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setVisible(false);
        badgesLayout->addWidget(btn);
        return btn;
    };

    m_imdbBadgeButton = makeLinkButton();
    m_tmdbBadgeButton = makeLinkButton();
    m_bangumiBadgeButton = makeLinkButton();
    m_anilistBadgeButton = makeLinkButton();
    m_vndbBadgeButton = makeLinkButton();

    contentLayout->addWidget(m_badgesContainer);
}

void DetailPanelWidget::buildActionsSection(QVBoxLayout* contentLayout) {
    auto* actionsBox = new QVBoxLayout();
    actionsBox->setContentsMargins(0, 0, 0, 0);
    actionsBox->setSpacing(6);

    auto* primaryRow = new QHBoxLayout();
    primaryRow->setContentsMargins(0, 0, 0, 0);
    primaryRow->setSpacing(6);

    auto* copyBtn = new ElaPushButton(m_contentWidget);
    copyBtn->setIsAccent(true);
    copyBtn->setMinimumWidth(0);
    copyBtn->setAccessibleName(tr("Copy magnet link"));
    m_copyMagnetButton = copyBtn;
    primaryRow->addWidget(m_copyMagnetButton, 1);

    auto* openClientBtn = new ElaPushButton(m_contentWidget);
    openClientBtn->setMinimumWidth(0);
    openClientBtn->setAccessibleName(tr("Open in BitTorrent client"));
    m_openClientButton = openClientBtn;
    primaryRow->addWidget(m_openClientButton, 1);

    actionsBox->addLayout(primaryRow);

    auto* secondaryRow = new QHBoxLayout();
    secondaryRow->setContentsMargins(0, 0, 0, 0);
    secondaryRow->setSpacing(4);

    auto* downloadBtn = new ElaToolButton(m_contentWidget);
    downloadBtn->setIsTransparent(true);
    downloadBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    downloadBtn->setAccessibleName(tr("Download torrent or file"));
    m_downloadTorrentButton = downloadBtn;
    secondaryRow->addWidget(m_downloadTorrentButton);

    auto* openDetailBtn = new ElaToolButton(m_contentWidget);
    openDetailBtn->setIsTransparent(true);
    openDetailBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    openDetailBtn->setAccessibleName(tr("Open source webpage"));
    m_openDetailButton = openDetailBtn;
    secondaryRow->addWidget(m_openDetailButton);

    auto* favBtn = new ElaToolButton(m_contentWidget);
    favBtn->setIsTransparent(true);
    favBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    favBtn->setAccessibleName(tr("Toggle favorite"));
    m_toggleFavoriteButton = favBtn;
    secondaryRow->addWidget(m_toggleFavoriteButton);

    secondaryRow->addStretch(1);
    actionsBox->addLayout(secondaryRow);
    contentLayout->addLayout(actionsBox);
}

void DetailPanelWidget::buildMetadataSection(QVBoxLayout* contentLayout) {
    m_metaDivider = new QFrame(m_contentWidget);
    m_metaDivider->setObjectName(QStringLiteral("detailMetaDivider"));
    m_metaDivider->setFrameShape(QFrame::NoFrame);
    m_metaDivider->setFixedHeight(1);
    contentLayout->addWidget(m_metaDivider);

    auto* metaContainer = new QWidget(m_contentWidget);
    m_metaForm = new QFormLayout(metaContainer);
    m_metaForm->setContentsMargins(0, 2, 0, 0);
    m_metaForm->setHorizontalSpacing(10);
    m_metaForm->setVerticalSpacing(5);
    m_metaForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_metaForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    auto addMetaRow = [this, metaContainer](QLabel*& labelWidget, QLabel*& fieldWidget, bool monospace = false) {
        labelWidget = new QLabel(metaContainer);
        fieldWidget = makeValueLabel(metaContainer, monospace);
        m_metaForm->addRow(labelWidget, fieldWidget);
    };

    addMetaRow(m_siteFieldLabel, m_siteValueLabel);
    addMetaRow(m_categoryFieldLabel, m_categoryValueLabel);
    addMetaRow(m_versionFieldLabel, m_versionValueLabel);
    addMetaRow(m_releaseGroupFieldLabel, m_releaseGroupValueLabel);
    addMetaRow(m_episodeFieldLabel, m_episodeValueLabel);
    addMetaRow(m_videoFieldLabel, m_videoValueLabel);
    addMetaRow(m_audioFieldLabel, m_audioValueLabel);
    addMetaRow(m_sizeFieldLabel, m_sizeValueLabel);
    addMetaRow(m_peersFieldLabel, m_peersValueLabel);
    addMetaRow(m_uploadTimeFieldLabel, m_uploadTimeValueLabel);
    addMetaRow(m_infoHashFieldLabel, m_infoHashValueLabel, true);
    addMetaRow(m_tagsFieldLabel, m_tagsValueLabel);

    contentLayout->addWidget(metaContainer);
}

void DetailPanelWidget::connectSignals() {
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](ElaThemeType::ThemeMode) { updateThemeStyling(); });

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
    connect(m_downloadTorrentButton, &QToolButton::clicked, this, [this]() {
        if (m_currentResult.has_value()) {
            emit downloadTorrentRequested(*m_currentResult);
        }
    });
    connect(m_openDetailButton, &QToolButton::clicked, this, [this]() {
        if (m_currentResult.has_value()) {
            emit openDetailUrlRequested(*m_currentResult);
        }
    });
    connect(m_toggleFavoriteButton, &QToolButton::clicked, this, [this]() {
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
    m_copyMagnetButton->setAccessibleName(tr("Copy magnet link"));
    m_openClientButton->setText(tr("Open in BT Client"));
    m_openClientButton->setAccessibleName(tr("Open in BitTorrent client"));
    m_openDetailButton->setText(tr("Webpage"));
    m_openDetailButton->setToolTip(tr("Open source webpage"));
    m_openDetailButton->setAccessibleName(tr("Open source webpage"));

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

QWidget* DetailPanelWidget::firstFocusWidget() const noexcept {
    return m_imdbBadgeButton;
}

QWidget* DetailPanelWidget::lastFocusWidget() const noexcept {
    return m_toggleFavoriteButton;
}

void DetailPanelWidget::changeEvent(QEvent* event) {
    if (event != nullptr) {
        switch (event->type()) {
        case QEvent::LanguageChange:
            retranslateUi();
            break;
        case QEvent::PaletteChange:
        case QEvent::ApplicationPaletteChange:
        case QEvent::StyleChange:
        case QEvent::ThemeChange:
            updateThemeStyling();
            break;
        default:
            break;
        }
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
        m_posterFrame->setVisible(false);
        setPosterPlaceholder(QString());
        return;
    }

    const TorrentResult& item = *m_currentResult;
    refreshHeader(item);
    refreshBadges(item);

    QString overview = item.overview.trimmed();
    if (overview.isEmpty() && m_metadataContext.has_value()) {
        overview = m_metadataContext->overview.trimmed();
    }
    m_overviewLabel->setText(overview);
    m_overviewLabel->setVisible(!overview.isEmpty());

    QString posterUrl = item.posterUrl.trimmed();
    if (posterUrl.isEmpty() && m_metadataContext.has_value()) {
        posterUrl = m_metadataContext->posterUrl.trimmed();
    }
    m_posterLabel->setAccessibleName(tr("Poster for %1").arg(item.title));
    loadPosterAsync(posterUrl);

    refreshMetadataForm(item);
    updateActionStates();
}

void DetailPanelWidget::refreshHeader(const TorrentResult& item) {
    m_titleLabel->setText(makeWrappableText(item.title));
    m_titleLabel->setToolTip(item.title);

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

    const QString primarySiteName = localizedSiteDisplayName(item.providerId, item.providerName);
    const QString compactSiteName =
        item.mergedProviders.size() > 1
            ? QStringLiteral("%1 (+%2)").arg(primarySiteName).arg(item.mergedProviders.size() - 1)
            : primarySiteName;
    QStringList summaryParts;
    if (!compactSiteName.isEmpty()) {
        summaryParts.append(compactSiteName);
    }
    if (item.sizeBytes >= 0) {
        summaryParts.append(formatSizeBytes(item.sizeBytes));
    }
    if (item.seeders >= 0 || item.leechers >= 0) {
        const QString sText = item.seeders >= 0 ? QString::number(item.seeders) : emDash();
        const QString lText = item.leechers >= 0 ? QString::number(item.leechers) : emDash();
        summaryParts.append(QStringLiteral("\u2191%1 / \u2193%2").arg(sText, lText));
    }
    if (item.uploadTime.isValid()) {
        summaryParts.append(item.uploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd")));
    }
    const QString summaryLine = summaryParts.join(QStringLiteral(" \u00B7 "));
    m_summaryStatsLabel->setText(makeWrappableText(summaryLine));
    m_summaryStatsLabel->setVisible(!summaryLine.isEmpty());
}

void DetailPanelWidget::refreshBadges(const TorrentResult& item) {
    bool anyBadgeVisible = false;

    double effectiveRating = item.rating;
    if (effectiveRating < 0.0 && m_metadataContext.has_value()) {
        effectiveRating = m_metadataContext->rating;
    }
    if (effectiveRating >= 0.0) {
        const QString ratingNum = QString::number(effectiveRating, 'f', 1);
        m_ratingBadge->setText(QStringLiteral("\u2605 %1").arg(ratingNum));
        m_ratingBadge->setAccessibleName(tr("Rating %1").arg(ratingNum));
        m_ratingBadge->setVisible(true);
        anyBadgeVisible = true;
    } else {
        m_ratingBadge->setVisible(false);
    }

    auto resolveId = [this](const QString& itemVal, const auto memberPtr) {
        if (!itemVal.isEmpty()) {
            return itemVal;
        }
        return m_metadataContext.has_value() ? (*m_metadataContext).*memberPtr : QString();
    };

    const QString imdbId = resolveId(item.imdbId, &MetadataInfo::imdbId);
    configureExternalChip(m_imdbBadgeButton, "imdbId", imdbId, QStringLiteral("IMDb"),
                          tr("Open %1 on IMDb").arg(imdbId), anyBadgeVisible);

    const QString tmdbId = resolveId(item.tmdbId, &MetadataInfo::tmdbId);
    configureExternalChip(m_tmdbBadgeButton, "tmdbId", tmdbId, QStringLiteral("TMDb"),
                          tr("Open %1 on TMDb").arg(tmdbId), anyBadgeVisible);

    const QString bangumiId = resolveId(item.bangumiId, &MetadataInfo::bangumiId);
    configureExternalChip(m_bangumiBadgeButton, "bangumiId", bangumiId, QStringLiteral("Bangumi"),
                          tr("Open %1 on Bangumi").arg(bangumiId), anyBadgeVisible);

    const QString anilistId = resolveId(item.anilistId, &MetadataInfo::anilistId);
    configureExternalChip(m_anilistBadgeButton, "anilistId", anilistId, QStringLiteral("AniList"),
                          tr("Open %1 on AniList").arg(anilistId), anyBadgeVisible);

    const QString vndbId = resolveId(item.vndbId, &MetadataInfo::vndbId);
    configureExternalChip(m_vndbBadgeButton, "vndbId", vndbId, QStringLiteral("VNDB"),
                          tr("Open %1 on VNDB").arg(vndbId), anyBadgeVisible);

    m_badgesContainer->setVisible(anyBadgeVisible);
    if (anyBadgeVisible && m_badgesContainer->layout() != nullptr) {
        m_badgesContainer->layout()->invalidate();
        m_badgesContainer->updateGeometry();
    }
}

void DetailPanelWidget::refreshMetadataForm(const TorrentResult& item) {
    const QString primarySiteName = localizedSiteDisplayName(item.providerId, item.providerName);
    const QString fullSiteNames = item.mergedProviders.size() > 1
                                      ? localizedSiteNames(item.mergedProviders).join(QStringLiteral(", "))
                                      : primarySiteName;

    int visibleMetaRows = 0;
    auto updateMetaRow = [this, &visibleMetaRows](QLabel* valueLabel, const QString& text, bool show,
                                                  const QString& tooltip = QString()) {
        valueLabel->setText(show ? text : QString());
        valueLabel->setToolTip(show ? tooltip : QString());
        m_metaForm->setRowVisible(valueLabel, show);
        if (show) {
            ++visibleMetaRows;
        }
    };

    updateMetaRow(m_siteValueLabel, makeWrappableText(fullSiteNames), !fullSiteNames.isEmpty(), fullSiteNames);
    updateMetaRow(m_categoryValueLabel, categoryDisplayName(item.category), item.category != Category::All);
    updateMetaRow(m_versionValueLabel, item.version, !item.version.isEmpty());
    updateMetaRow(m_releaseGroupValueLabel, item.releaseGroup, !item.releaseGroup.isEmpty());
    updateMetaRow(m_episodeValueLabel, item.episodeLabel, !item.episodeLabel.isEmpty());
    updateMetaRow(m_videoValueLabel, item.videoQuality, !item.videoQuality.isEmpty());
    updateMetaRow(m_audioValueLabel, item.audioQuality, !item.audioQuality.isEmpty());
    updateMetaRow(m_sizeValueLabel, item.sizeBytes >= 0 ? formatSizeBytes(item.sizeBytes) : QString(),
                  item.sizeBytes >= 0);

    const bool hasPeers = (item.seeders >= 0 || item.leechers >= 0);
    updateMetaRow(m_peersValueLabel, formatSeedersLeechers(item.seeders, item.leechers), hasPeers);

    updateMetaRow(m_uploadTimeValueLabel,
                  item.uploadTime.isValid() ? item.uploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                                            : QString(),
                  item.uploadTime.isValid());
    updateMetaRow(m_infoHashValueLabel, makeWrappableHash(item.infoHash), !item.infoHash.isEmpty(), item.infoHash);
    updateMetaRow(m_tagsValueLabel, makeWrappableText(item.extraTags.join(QStringLiteral(", "))),
                  !item.extraTags.isEmpty());

    m_metaDivider->setVisible(visibleMetaRows > 0);
}

void DetailPanelWidget::updateActionStates() {
    if (m_copyMagnetButton == nullptr || m_openClientButton == nullptr || m_downloadTorrentButton == nullptr ||
        m_openDetailButton == nullptr || m_toggleFavoriteButton == nullptr) {
        return;
    }

    const bool hasResult = m_currentResult.has_value();
    const bool hasMagnet = hasResult && hasMagnetOrHash(*m_currentResult);
    const bool hasTorrentUrl = hasResult && !m_currentResult->torrentDownloadUrl.trimmed().isEmpty();
    const bool hasDetailUrl = hasResult && !m_currentResult->detailUrl.trimmed().isEmpty();

    m_copyMagnetButton->setEnabled(hasMagnet);
    m_openClientButton->setEnabled(hasMagnet);

    m_downloadTorrentButton->setVisible(hasTorrentUrl);
    m_downloadTorrentButton->setEnabled(hasTorrentUrl);
    if (hasResult && m_currentResult->isDirectDownload) {
        m_downloadTorrentButton->setText(tr("Download Link"));
        m_downloadTorrentButton->setToolTip(tr("Open Download Link"));
        m_downloadTorrentButton->setAccessibleName(tr("Open direct download link"));
    } else {
        m_downloadTorrentButton->setText(tr(".torrent"));
        m_downloadTorrentButton->setToolTip(tr("Download .torrent"));
        m_downloadTorrentButton->setAccessibleName(tr("Download .torrent file"));
    }

    m_openDetailButton->setEnabled(hasDetailUrl);
    m_toggleFavoriteButton->setEnabled(hasResult);

    const bool dark = (eTheme->getThemeMode() == ElaThemeType::Dark);
    if (m_isFavorite) {
        m_toggleFavoriteButton->setText(tr("Favorited"));
        m_toggleFavoriteButton->setToolTip(tr("Remove Favorite"));
        m_toggleFavoriteButton->setAccessibleName(tr("Remove from favorites"));
        m_toggleFavoriteButton->setIcon(
            ElaIcon::getInstance()->getElaIcon(ElaIconType::Star, 14, statusWarningColor(dark)));
    } else {
        m_toggleFavoriteButton->setText(tr("Favorite"));
        m_toggleFavoriteButton->setToolTip(tr("Add to Favorites"));
        m_toggleFavoriteButton->setAccessibleName(tr("Add to favorites"));
        m_toggleFavoriteButton->setIcon(
            ElaIcon::getInstance()->getElaIcon(ElaIconType::Star, 14, mutedTableTextColor(dark)));
    }
}

void DetailPanelWidget::updateThemeStyling() {
    if (m_updatingTheme) {
        return;
    }
    m_updatingTheme = true;

    const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
    const bool dark = (mode == ElaThemeType::Dark);
    const QPalette pal = QApplication::palette();
    const QColor muted = mutedTableTextColor(dark);
    const QColor textFg = ElaThemeColor(mode, BasicText);
    const QColor accentFg = ElaThemeColor(mode, BasicTextInvert);

    applyMutedPalette(m_emptyStateLabel, pal, muted);
    applyMutedPalette(m_posterLabel, pal, muted);
    applyMutedPalette(m_subtitleLabel, pal, muted);
    applyMutedPalette(m_summaryStatsLabel, pal, muted);

    for (QLabel* fieldLabel : {m_siteFieldLabel, m_categoryFieldLabel, m_versionFieldLabel, m_releaseGroupFieldLabel,
                               m_episodeFieldLabel, m_videoFieldLabel, m_audioFieldLabel, m_sizeFieldLabel,
                               m_peersFieldLabel, m_uploadTimeFieldLabel, m_infoHashFieldLabel, m_tagsFieldLabel}) {
        applyMutedPalette(fieldLabel, pal, muted);
    }

    if (m_posterFrame != nullptr) {
        m_posterFrame->setStyleSheet(QStringLiteral("QFrame#posterFrame { border: 1px solid %1; border-radius: 6px; }")
                                         .arg(accessibleBorderColor(dark).name()));
    }

    if (m_ratingBadge != nullptr) {
        const QColor bg = dark ? QColor(245, 158, 11, 46) : QColor(245, 158, 11, 32);
        const QColor rBorder = dark ? QColor(251, 191, 36, 130) : QColor(146, 64, 14, 115);
        const QColor fg = ratingAccentColor(dark);
        m_ratingBadge->setStyleSheet(QStringLiteral("background-color: rgba(%1, %2, %3, %4); "
                                                    "border: 1px solid rgba(%5, %6, %7, %8); "
                                                    "color: %9; border-radius: 5px; padding: 1px 6px; "
                                                    "font-weight: 600;")
                                         .arg(bg.red())
                                         .arg(bg.green())
                                         .arg(bg.blue())
                                         .arg(bg.alpha())
                                         .arg(rBorder.red())
                                         .arg(rBorder.green())
                                         .arg(rBorder.blue())
                                         .arg(rBorder.alpha())
                                         .arg(fg.name()));
    }

    if (m_emptyStateIcon != nullptr) {
        m_emptyStateIcon->setPixmap(
            ElaIcon::getInstance()->getElaIcon(ElaIconType::CircleInfo, 28, muted).pixmap(28, 28));
    }

    const QColor accent = ElaThemeColor(mode, PrimaryNormal);
    const QColor chipBg = dark ? QColor(accent.red(), accent.green(), accent.blue(), 34)
                               : QColor(accent.red(), accent.green(), accent.blue(), 22);
    const QColor chipHover = dark ? QColor(accent.red(), accent.green(), accent.blue(), 56)
                                  : QColor(accent.red(), accent.green(), accent.blue(), 38);
    const QColor chipPressed = dark ? QColor(accent.red(), accent.green(), accent.blue(), 82)
                                    : QColor(accent.red(), accent.green(), accent.blue(), 58);
    const QString linkQss =
        QStringLiteral("QPushButton { color: %1; background-color: rgba(%2, %3, %4, %5); "
                       "border: 1px solid transparent; border-radius: 5px; padding: 2px 8px; font-weight: 600; } "
                       "QPushButton:hover { background-color: rgba(%6, %7, %8, %9); } "
                       "QPushButton:pressed { background-color: rgba(%10, %11, %12, %13); } "
                       "QPushButton:focus { border: 1px solid %1; background-color: rgba(%6, %7, %8, %9); "
                       "outline: none; }")
            .arg(accent.name())
            .arg(chipBg.red())
            .arg(chipBg.green())
            .arg(chipBg.blue())
            .arg(chipBg.alpha())
            .arg(chipHover.red())
            .arg(chipHover.green())
            .arg(chipHover.blue())
            .arg(chipHover.alpha())
            .arg(chipPressed.red())
            .arg(chipPressed.green())
            .arg(chipPressed.blue())
            .arg(chipPressed.alpha());
    for (QPushButton* linkBtn :
         {m_imdbBadgeButton, m_tmdbBadgeButton, m_bangumiBadgeButton, m_anilistBadgeButton, m_vndbBadgeButton}) {
        if (linkBtn != nullptr) {
            linkBtn->setStyleSheet(linkQss);
        }
    }

    if (m_metaDivider != nullptr) {
        m_metaDivider->setStyleSheet(QStringLiteral("QFrame#detailMetaDivider { background-color: %1; }")
                                         .arg(accessibleBorderColor(dark).name()));
    }

    if (m_copyMagnetButton != nullptr) {
        m_copyMagnetButton->setIcon(ElaIcon::getInstance()->getElaIcon(ElaIconType::Magnet, 15, accentFg));
    }
    if (m_openClientButton != nullptr) {
        m_openClientButton->setIcon(
            ElaIcon::getInstance()->getElaIcon(ElaIconType::ArrowUpRightFromSquare, 14, textFg));
    }
    if (auto* btn = qobject_cast<ElaToolButton*>(m_downloadTorrentButton)) {
        btn->setElaIcon(ElaIconType::ArrowDownToLine);
    }
    if (auto* btn = qobject_cast<ElaToolButton*>(m_openDetailButton)) {
        btn->setElaIcon(ElaIconType::Globe);
    }
    if (m_toggleFavoriteButton != nullptr) {
        updateActionStates();
    }

    m_updatingTheme = false;
}

void DetailPanelWidget::loadPosterAsync(const QString& posterUrl) {
    if (posterUrl.isEmpty()) {
        ++m_posterGeneration;
        m_activePosterUrl.clear();
        m_posterFrame->setVisible(false);
        setPosterPlaceholder(QString());
        return;
    }

    if (const auto cached = m_posterCache.constFind(posterUrl); cached != m_posterCache.constEnd()) {
        m_activePosterUrl = posterUrl;
        m_posterLabel->setText(QString());
        m_posterLabel->setPixmap(cached.value());
        m_posterFrame->setVisible(true);
        return;
    }

    if (posterUrl == m_activePosterUrl) {
        return;
    }

    if (m_http == nullptr) {
        m_posterFrame->setVisible(false);
        setPosterPlaceholder(QString());
        return;
    }

    const QUrl url(posterUrl);
    if (!url.isValid() || url.scheme().isEmpty()) {
        m_posterFrame->setVisible(false);
        setPosterPlaceholder(QString());
        return;
    }

    ++m_posterGeneration;
    const quint64 generation = m_posterGeneration;
    m_activePosterUrl = posterUrl;
    m_posterFrame->setVisible(true);
    setPosterPlaceholder(tr("Loading..."));

    RequestOptions options;
    options.timeoutMs = 10000;
    options.followRedirects = true;

    m_http->get(url, options, this, [this, generation, posterUrl](std::expected<HttpResponse, QString> response) {
        if (generation != m_posterGeneration) {
            return;
        }
        if (!response.has_value() || !response->isSuccess() || response->body.isEmpty()) {
            m_posterFrame->setVisible(false);
            setPosterPlaceholder(QString());
            return;
        }

        QPixmap pixmap;
        if (!pixmap.loadFromData(response->body)) {
            m_posterFrame->setVisible(false);
            setPosterPlaceholder(QString());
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
        m_posterFrame->setVisible(true);
    });
}

void DetailPanelWidget::setPosterPlaceholder(const QString& text) {
    m_posterLabel->setPixmap(QPixmap());
    m_posterLabel->setText(text);
}

} // namespace btsearcher
