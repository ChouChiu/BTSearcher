// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/DetailPanelWidget.h"

#include "shared/domain/Category.h"

#include <QApplication>
#include <QColor>
#include <QDesktopServices>
#include <QEvent>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPaintEvent>
#include <QPainter>
#include <QPalette>
#include <QPen>
#include <QPushButton>
#include <QRectF>
#include <QScrollArea>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace btsearcher {
namespace {

constexpr int kPosterWidth = 96;
constexpr int kPosterHeight = 140;
constexpr int kMaxPosterCacheEntries = 64;

QString emDash() {
    return QStringLiteral("\u2014");
}

bool hasMagnetOrHash(const TorrentResult& item) {
    return !item.magnetUri.trimmed().isEmpty() || !item.infoHash.trimmed().isEmpty();
}

QColor blendColors(const QColor& base, const QColor& tint, qreal alpha) {
    const qreal inv = 1.0 - alpha;
    return QColor::fromRgbF(static_cast<float>(base.redF() * inv + tint.redF() * alpha),
                            static_cast<float>(base.greenF() * inv + tint.greenF() * alpha),
                            static_cast<float>(base.blueF() * inv + tint.blueF() * alpha));
}

QColor mutedWindowTextColor(const QPalette& pal) {
    return blendColors(pal.color(QPalette::Window), pal.color(QPalette::WindowText), 0.60);
}

void applyMutedPalette(QLabel* label, const QPalette& basePal, const QColor& mutedColor) {
    if (label == nullptr) {
        return;
    }
    QPalette pal = basePal;
    pal.setColor(QPalette::WindowText, mutedColor);
    label->setPalette(pal);
}

class DetailCardFrame final : public QFrame {
public:
    explicit DetailCardFrame(QWidget* parent = nullptr) : QFrame(parent) {
        setFrameShape(QFrame::NoFrame);
        setAttribute(Qt::WA_StyledBackground, false);
    }

protected:
    void paintEvent(QPaintEvent* event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QPalette pal = palette();
        const QColor windowColor = pal.color(QPalette::Window);
        const QColor surfaceColor = pal.color(QPalette::Base);
        const bool dark = windowColor.lightness() < 128;
        const QColor cardFill =
            dark ? blendColors(windowColor, surfaceColor, 0.55) : blendColors(windowColor, surfaceColor, 0.72);
        const QColor borderColor = blendColors(windowColor, pal.color(QPalette::Mid), dark ? 0.55 : 0.45);

        const QRectF cardRect = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setBrush(cardFill);
        painter.setPen(QPen(borderColor, 1.0));
        painter.drawRoundedRect(cardRect, 8.0, 8.0);
    }
};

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
    setMinimumWidth(280);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    auto* panelFrame = new DetailCardFrame(this);
    panelFrame->setObjectName(QStringLiteral("detailPanel"));
    auto* panelLayout = new QVBoxLayout(panelFrame);
    panelLayout->setContentsMargins(1, 1, 1, 1);
    panelLayout->setSpacing(0);

    m_scrollArea = new QScrollArea(panelFrame);
    m_scrollArea->setWidgetResizable(true);
    m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scrollArea->setFrameShape(QFrame::NoFrame);
    m_scrollArea->viewport()->setAutoFillBackground(false);

    auto* scrollHost = new QWidget(m_scrollArea);
    scrollHost->setAutoFillBackground(false);
    scrollHost->setMinimumWidth(0);
    auto* hostLayout = new QVBoxLayout(scrollHost);
    hostLayout->setContentsMargins(12, 10, 12, 12);
    hostLayout->setSpacing(10);

    // Empty state
    m_emptyStateWidget = new QWidget(scrollHost);
    auto* emptyLayout = new QVBoxLayout(m_emptyStateWidget);
    emptyLayout->setContentsMargins(16, 48, 16, 48);
    m_emptyStateLabel = new QLabel(m_emptyStateWidget);
    m_emptyStateLabel->setAlignment(Qt::AlignCenter);
    m_emptyStateLabel->setWordWrap(true);
    emptyLayout->addWidget(m_emptyStateLabel);
    hostLayout->addWidget(m_emptyStateWidget);

    // Detail content
    m_contentWidget = new QWidget(scrollHost);
    auto* contentLayout = new QVBoxLayout(m_contentWidget);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(10);

    // Header: Optional Poster (hidden when absent) + Title + Subtitle + Inline stats strip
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

    // Badges row (hidden completely when no rating or external ID is present)
    m_badgesContainer = new QWidget(m_contentWidget);
    m_badgesContainer->setVisible(false);
    auto* badgesLayout = new QHBoxLayout(m_badgesContainer);
    badgesLayout->setContentsMargins(0, 0, 0, 0);
    badgesLayout->setSpacing(6);

    m_ratingBadge = new QLabel(m_badgesContainer);
    m_ratingBadge->setObjectName(QStringLiteral("ratingBadge"));
    m_ratingBadge->setVisible(false);
    badgesLayout->addWidget(m_ratingBadge);

    auto makeLinkButton = [this]() {
        auto* btn = new QPushButton(m_badgesContainer);
        btn->setFlat(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setVisible(false);
        return btn;
    };

    m_imdbBadgeButton = makeLinkButton();
    badgesLayout->addWidget(m_imdbBadgeButton);

    m_tmdbBadgeButton = makeLinkButton();
    badgesLayout->addWidget(m_tmdbBadgeButton);

    m_bangumiBadgeButton = makeLinkButton();
    badgesLayout->addWidget(m_bangumiBadgeButton);

    m_anilistBadgeButton = makeLinkButton();
    badgesLayout->addWidget(m_anilistBadgeButton);

    m_vndbBadgeButton = makeLinkButton();
    badgesLayout->addWidget(m_vndbBadgeButton);

    badgesLayout->addStretch(1);
    contentLayout->addWidget(m_badgesContainer);

    // Overview
    m_overviewLabel = new QLabel(m_contentWidget);
    m_overviewLabel->setWordWrap(true);
    m_overviewLabel->setMinimumWidth(0);
    m_overviewLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_overviewLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_overviewLabel->setVisible(false);
    contentLayout->addWidget(m_overviewLabel);

    // 2-tier Action Area: Primary CTA row + Secondary compact tool row
    auto* actionsBox = new QVBoxLayout();
    actionsBox->setContentsMargins(0, 0, 0, 0);
    actionsBox->setSpacing(6);

    auto* primaryRow = new QHBoxLayout();
    primaryRow->setContentsMargins(0, 0, 0, 0);
    primaryRow->setSpacing(6);

    m_copyMagnetButton = new QPushButton(m_contentWidget);
    m_copyMagnetButton->setMinimumWidth(0);
    m_copyMagnetButton->setAccessibleName(tr("Copy magnet link"));
    primaryRow->addWidget(m_copyMagnetButton, 1);

    m_openClientButton = new QPushButton(m_contentWidget);
    m_openClientButton->setMinimumWidth(0);
    m_openClientButton->setAccessibleName(tr("Open in BitTorrent client"));
    primaryRow->addWidget(m_openClientButton, 1);

    actionsBox->addLayout(primaryRow);

    auto* secondaryRow = new QHBoxLayout();
    secondaryRow->setContentsMargins(0, 0, 0, 0);
    secondaryRow->setSpacing(4);

    m_downloadTorrentButton = new QToolButton(m_contentWidget);
    m_downloadTorrentButton->setAutoRaise(true);
    m_downloadTorrentButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_downloadTorrentButton->setAccessibleName(tr("Download torrent or file"));
    secondaryRow->addWidget(m_downloadTorrentButton);

    m_openDetailButton = new QToolButton(m_contentWidget);
    m_openDetailButton->setAutoRaise(true);
    m_openDetailButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_openDetailButton->setAccessibleName(tr("Open source webpage"));
    secondaryRow->addWidget(m_openDetailButton);

    m_toggleFavoriteButton = new QToolButton(m_contentWidget);
    m_toggleFavoriteButton->setAutoRaise(true);
    m_toggleFavoriteButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_toggleFavoriteButton->setAccessibleName(tr("Toggle favorite"));
    secondaryRow->addWidget(m_toggleFavoriteButton);

    secondaryRow->addStretch(1);
    actionsBox->addLayout(secondaryRow);

    contentLayout->addLayout(actionsBox);

    // Subtle divider + flat dynamic technical metadata layout (no nested sunken box)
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

    auto makeFieldLabel = [metaContainer]() { return new QLabel(metaContainer); };

    m_siteFieldLabel = makeFieldLabel();
    m_siteValueLabel = makeValueLabel(metaContainer);
    m_metaForm->addRow(m_siteFieldLabel, m_siteValueLabel);

    m_categoryFieldLabel = makeFieldLabel();
    m_categoryValueLabel = makeValueLabel(metaContainer);
    m_metaForm->addRow(m_categoryFieldLabel, m_categoryValueLabel);

    m_versionFieldLabel = makeFieldLabel();
    m_versionValueLabel = makeValueLabel(metaContainer);
    m_metaForm->addRow(m_versionFieldLabel, m_versionValueLabel);

    m_releaseGroupFieldLabel = makeFieldLabel();
    m_releaseGroupValueLabel = makeValueLabel(metaContainer);
    m_metaForm->addRow(m_releaseGroupFieldLabel, m_releaseGroupValueLabel);

    m_episodeFieldLabel = makeFieldLabel();
    m_episodeValueLabel = makeValueLabel(metaContainer);
    m_metaForm->addRow(m_episodeFieldLabel, m_episodeValueLabel);

    m_videoFieldLabel = makeFieldLabel();
    m_videoValueLabel = makeValueLabel(metaContainer);
    m_metaForm->addRow(m_videoFieldLabel, m_videoValueLabel);

    m_audioFieldLabel = makeFieldLabel();
    m_audioValueLabel = makeValueLabel(metaContainer);
    m_metaForm->addRow(m_audioFieldLabel, m_audioValueLabel);

    m_sizeFieldLabel = makeFieldLabel();
    m_sizeValueLabel = makeValueLabel(metaContainer);
    m_metaForm->addRow(m_sizeFieldLabel, m_sizeValueLabel);

    m_peersFieldLabel = makeFieldLabel();
    m_peersValueLabel = makeValueLabel(metaContainer);
    m_metaForm->addRow(m_peersFieldLabel, m_peersValueLabel);

    m_uploadTimeFieldLabel = makeFieldLabel();
    m_uploadTimeValueLabel = makeValueLabel(metaContainer);
    m_metaForm->addRow(m_uploadTimeFieldLabel, m_uploadTimeValueLabel);

    m_infoHashFieldLabel = makeFieldLabel();
    m_infoHashValueLabel = makeValueLabel(metaContainer, true);
    m_metaForm->addRow(m_infoHashFieldLabel, m_infoHashValueLabel);

    m_tagsFieldLabel = makeFieldLabel();
    m_tagsValueLabel = makeValueLabel(metaContainer);
    m_metaForm->addRow(m_tagsFieldLabel, m_tagsValueLabel);

    contentLayout->addWidget(metaContainer);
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

    updateThemeStyling();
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
    m_openDetailButton->setText(tr("Webpage"));
    m_openDetailButton->setToolTip(tr("Open source webpage"));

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

    // Compact inline stats strip (Site · Size · Seeders/Leechers · Date)
    const QString primarySiteName = !item.providerName.isEmpty() ? item.providerName : item.providerId;
    const QString compactSiteName =
        item.mergedProviders.size() > 1
            ? QStringLiteral("%1 (+%2)").arg(primarySiteName).arg(item.mergedProviders.size() - 1)
            : primarySiteName;
    const QString fullSiteNames =
        item.mergedProviders.size() > 1 ? item.mergedProviders.join(QStringLiteral(", ")) : primarySiteName;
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

    // Badges row (Rating + concise external ID links)
    bool anyBadgeVisible = false;

    double effectiveRating = item.rating;
    if (effectiveRating < 0.0 && m_metadataContext.has_value()) {
        effectiveRating = m_metadataContext->rating;
    }
    if (effectiveRating >= 0.0) {
        m_ratingBadge->setText(QStringLiteral("\u2605 %1").arg(QString::number(effectiveRating, 'f', 1)));
        m_ratingBadge->setVisible(true);
        anyBadgeVisible = true;
    } else {
        m_ratingBadge->setVisible(false);
    }

    QString imdbId = item.imdbId;
    if (imdbId.isEmpty() && m_metadataContext.has_value()) {
        imdbId = m_metadataContext->imdbId;
    }
    if (!imdbId.isEmpty()) {
        m_imdbBadgeButton->setText(QStringLiteral("IMDb"));
        m_imdbBadgeButton->setProperty("imdbId", imdbId);
        m_imdbBadgeButton->setToolTip(tr("Open %1 on IMDb").arg(imdbId));
        m_imdbBadgeButton->setVisible(true);
        anyBadgeVisible = true;
    } else {
        m_imdbBadgeButton->setVisible(false);
    }

    QString tmdbId = item.tmdbId;
    if (tmdbId.isEmpty() && m_metadataContext.has_value()) {
        tmdbId = m_metadataContext->tmdbId;
    }
    if (!tmdbId.isEmpty()) {
        m_tmdbBadgeButton->setText(QStringLiteral("TMDb"));
        m_tmdbBadgeButton->setProperty("tmdbId", tmdbId);
        m_tmdbBadgeButton->setToolTip(tr("Open %1 on TMDb").arg(tmdbId));
        m_tmdbBadgeButton->setVisible(true);
        anyBadgeVisible = true;
    } else {
        m_tmdbBadgeButton->setVisible(false);
    }

    QString bangumiId = item.bangumiId;
    if (bangumiId.isEmpty() && m_metadataContext.has_value()) {
        bangumiId = m_metadataContext->bangumiId;
    }
    if (!bangumiId.isEmpty()) {
        m_bangumiBadgeButton->setText(QStringLiteral("Bangumi"));
        m_bangumiBadgeButton->setProperty("bangumiId", bangumiId);
        m_bangumiBadgeButton->setToolTip(tr("Open %1 on Bangumi").arg(bangumiId));
        m_bangumiBadgeButton->setVisible(true);
        anyBadgeVisible = true;
    } else {
        m_bangumiBadgeButton->setVisible(false);
    }

    QString anilistId = item.anilistId;
    if (anilistId.isEmpty() && m_metadataContext.has_value()) {
        anilistId = m_metadataContext->anilistId;
    }
    if (!anilistId.isEmpty()) {
        m_anilistBadgeButton->setText(QStringLiteral("AniList"));
        m_anilistBadgeButton->setProperty("anilistId", anilistId);
        m_anilistBadgeButton->setToolTip(tr("Open %1 on AniList").arg(anilistId));
        m_anilistBadgeButton->setVisible(true);
        anyBadgeVisible = true;
    } else {
        m_anilistBadgeButton->setVisible(false);
    }

    QString vndbId = item.vndbId;
    if (vndbId.isEmpty() && m_metadataContext.has_value()) {
        vndbId = m_metadataContext->vndbId;
    }
    if (!vndbId.isEmpty()) {
        m_vndbBadgeButton->setText(QStringLiteral("VNDB"));
        m_vndbBadgeButton->setProperty("vndbId", vndbId);
        m_vndbBadgeButton->setToolTip(tr("Open %1 on VNDB").arg(vndbId));
        m_vndbBadgeButton->setVisible(true);
        anyBadgeVisible = true;
    } else {
        m_vndbBadgeButton->setVisible(false);
    }

    m_badgesContainer->setVisible(anyBadgeVisible);

    // Overview
    QString overview = item.overview.trimmed();
    if (overview.isEmpty() && m_metadataContext.has_value()) {
        overview = m_metadataContext->overview.trimmed();
    }
    m_overviewLabel->setText(overview);
    m_overviewLabel->setVisible(!overview.isEmpty());

    // Poster (hidden when empty or load fails)
    QString posterUrl = item.posterUrl.trimmed();
    if (posterUrl.isEmpty() && m_metadataContext.has_value()) {
        posterUrl = m_metadataContext->posterUrl.trimmed();
    }
    loadPosterAsync(posterUrl);

    // Dynamic technical metadata rows (hide empty optional fields)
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
    const QString sText = item.seeders >= 0 ? QString::number(item.seeders) : emDash();
    const QString lText = item.leechers >= 0 ? QString::number(item.leechers) : emDash();
    updateMetaRow(m_peersValueLabel, QStringLiteral("%1 / %2").arg(sText, lText), hasPeers);

    updateMetaRow(m_uploadTimeValueLabel,
                  item.uploadTime.isValid() ? item.uploadTime.toLocalTime().toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                                            : QString(),
                  item.uploadTime.isValid());
    updateMetaRow(m_infoHashValueLabel, makeWrappableHash(item.infoHash), !item.infoHash.isEmpty(), item.infoHash);
    updateMetaRow(m_tagsValueLabel, makeWrappableText(item.extraTags.join(QStringLiteral(", "))),
                  !item.extraTags.isEmpty());

    m_metaDivider->setVisible(visibleMetaRows > 0);

    updateActionStates();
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
    } else {
        m_downloadTorrentButton->setText(tr(".torrent"));
        m_downloadTorrentButton->setToolTip(tr("Download .torrent"));
    }

    m_openDetailButton->setEnabled(hasDetailUrl);
    m_toggleFavoriteButton->setEnabled(hasResult);

    if (m_isFavorite) {
        m_toggleFavoriteButton->setText(tr("Favorited"));
        m_toggleFavoriteButton->setToolTip(tr("Remove Favorite"));
        m_toggleFavoriteButton->setIcon(QIcon::fromTheme(
            QStringLiteral("starred-symbolic"),
            QIcon::fromTheme(QStringLiteral("rating"), QIcon(QStringLiteral(":/icons/star_filled.svg")))));
    } else {
        m_toggleFavoriteButton->setText(tr("Favorite"));
        m_toggleFavoriteButton->setToolTip(tr("Add to Favorites"));
        m_toggleFavoriteButton->setIcon(
            QIcon::fromTheme(QStringLiteral("non-starred-symbolic"),
                             QIcon::fromTheme(QStringLiteral("bookmarks"), QIcon(QStringLiteral(":/icons/star.svg")))));
    }
}

void DetailPanelWidget::updateThemeStyling() {
    if (m_updatingTheme) {
        return;
    }
    m_updatingTheme = true;

    const QPalette pal = QApplication::palette();
    const bool dark = pal.color(QPalette::Window).lightness() < 128;
    const QColor muted = mutedWindowTextColor(pal);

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
        const QColor border = blendColors(pal.color(QPalette::Window), pal.color(QPalette::Mid), 0.75);
        m_posterFrame->setStyleSheet(
            QStringLiteral("QFrame#posterFrame { border: 1px solid %1; border-radius: 4px; }").arg(border.name()));
    }

    if (m_ratingBadge != nullptr) {
        const QColor bg = dark ? QColor(245, 158, 11, 46) : QColor(245, 158, 11, 32);
        const QColor border = dark ? QColor(251, 191, 36, 110) : QColor(217, 119, 6, 95);
        const QColor fg = dark ? QColor(QStringLiteral("#fcd34d")) : QColor(QStringLiteral("#92400e"));
        m_ratingBadge->setStyleSheet(QStringLiteral("background-color: rgba(%1, %2, %3, %4); "
                                                    "border: 1px solid rgba(%5, %6, %7, %8); "
                                                    "color: %9; border-radius: 4px; padding: 1px 6px; "
                                                    "font-weight: 600;")
                                         .arg(bg.red())
                                         .arg(bg.green())
                                         .arg(bg.blue())
                                         .arg(bg.alpha())
                                         .arg(border.red())
                                         .arg(border.green())
                                         .arg(border.blue())
                                         .arg(border.alpha())
                                         .arg(fg.name()));
    }

    const QString linkQss =
        QStringLiteral("color: %1; padding: 1px 5px; font-weight: 600;").arg(pal.color(QPalette::Link).name());
    for (QPushButton* linkBtn :
         {m_imdbBadgeButton, m_tmdbBadgeButton, m_bangumiBadgeButton, m_anilistBadgeButton, m_vndbBadgeButton}) {
        if (linkBtn != nullptr) {
            linkBtn->setStyleSheet(linkQss);
        }
    }

    if (m_metaDivider != nullptr) {
        const QColor dividerColor = blendColors(pal.color(QPalette::Window), pal.color(QPalette::Mid), 0.65);
        m_metaDivider->setStyleSheet(
            QStringLiteral("QFrame#detailMetaDivider { background-color: %1; }").arg(dividerColor.name()));
    }

    if (m_copyMagnetButton != nullptr) {
        m_copyMagnetButton->setIcon(
            QIcon::fromTheme(QStringLiteral("edit-copy"), QIcon(QStringLiteral(":/icons/magnet.svg"))));
    }
    if (m_openClientButton != nullptr) {
        m_openClientButton->setIcon(QIcon::fromTheme(
            QStringLiteral("document-open-remote"),
            QIcon::fromTheme(QStringLiteral("internet-web-browser"), QIcon(QStringLiteral(":/icons/external.svg")))));
    }
    if (m_downloadTorrentButton != nullptr) {
        m_downloadTorrentButton->setIcon(
            QIcon::fromTheme(QStringLiteral("download"), QIcon(QStringLiteral(":/icons/download.svg"))));
    }
    if (m_openDetailButton != nullptr) {
        m_openDetailButton->setIcon(
            QIcon::fromTheme(QStringLiteral("internet-web-browser"), QIcon(QStringLiteral(":/icons/external.svg"))));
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
