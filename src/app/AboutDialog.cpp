// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/AboutDialog.h"

#include "app/AccessibilityHelper.h"
#include "app/ThemeManager.h"
#include "features/disclaimer/DisclaimerService.h"
#include "shared/ui/FluentUiHelpers.h"

#include <QCoreApplication>
#include <QEvent>
#include <QFile>
#include <QFont>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QTabWidget>
#include <QVBoxLayout>

#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaText.h>

namespace btsearcher {

AboutDialog::AboutDialog(QWidget* parent) : ElaDialog(parent) {
    ThemeManager::ensureResourcesInitialized();

    setModal(true);
    setIsStayTop(false);
    setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    setMinimumSize(620, 460);
    resize(660, 500);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(18, 12, 18, 16);
    rootLayout->setSpacing(12);

    m_tabWidget = new FluentTabWidget(this);

    auto* aboutPage = new QWidget(m_tabWidget);
    auto* aboutLayout = new QVBoxLayout(aboutPage);
    aboutLayout->setContentsMargins(12, 16, 12, 12);
    aboutLayout->setSpacing(12);

    auto* headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(14);

    auto* iconLabel = new QLabel(aboutPage);
    iconLabel->setPixmap(QIcon(QStringLiteral(":/icons/app.svg")).pixmap(52, 52));
    iconLabel->setFixedSize(52, 52);
    headerLayout->addWidget(iconLabel, 0, Qt::AlignTop);

    auto* headerTextLayout = new QVBoxLayout();
    headerTextLayout->setSpacing(4);

    auto* titleText = new ElaText(aboutPage);
    titleText->setTextPixelSize(22);
    titleText->setIsBold(true);
    m_titleLabel = titleText;
    headerTextLayout->addWidget(m_titleLabel);

    m_versionLabel = new QLabel(aboutPage);
    m_versionLabel->setForegroundRole(QPalette::PlaceholderText);
    headerTextLayout->addWidget(m_versionLabel);

    headerLayout->addLayout(headerTextLayout, 1);
    aboutLayout->addLayout(headerLayout);

    m_descriptionLabel = new QLabel(aboutPage);
    m_descriptionLabel->setWordWrap(true);
    aboutLayout->addWidget(m_descriptionLabel);

    m_featuresLabel = new QLabel(aboutPage);
    m_featuresLabel->setWordWrap(true);
    aboutLayout->addWidget(m_featuresLabel);

    m_creditsLabel = new QLabel(aboutPage);
    m_creditsLabel->setWordWrap(true);
    m_creditsLabel->setForegroundRole(QPalette::PlaceholderText);
    aboutLayout->addWidget(m_creditsLabel);

    aboutLayout->addStretch(1);
    m_tabWidget->addTab(aboutPage, QString());

    auto* disclaimerPage = new QWidget(m_tabWidget);
    auto* disclaimerLayout = new QVBoxLayout(disclaimerPage);
    disclaimerLayout->setContentsMargins(8, 12, 8, 8);

    m_disclaimerView = new ElaPlainTextEdit(disclaimerPage);
    m_disclaimerView->setReadOnly(true);
    disclaimerLayout->addWidget(m_disclaimerView, 1);
    m_tabWidget->addTab(disclaimerPage, QString());

    auto* licensePage = new QWidget(m_tabWidget);
    auto* licenseLayout = new QVBoxLayout(licensePage);
    licenseLayout->setContentsMargins(8, 12, 8, 8);

    m_licenseView = new ElaPlainTextEdit(licensePage);
    m_licenseView->setReadOnly(true);
    QFont monoFont = m_licenseView->font();
    monoFont.setStyleHint(QFont::Monospace);
    monoFont.setFamily(QStringLiteral("monospace"));
    m_licenseView->setFont(monoFont);
    m_licenseView->setPlainText(loadLicenseText());
    licenseLayout->addWidget(m_licenseView, 1);
    m_tabWidget->addTab(licensePage, QString());

    rootLayout->addWidget(m_tabWidget, 1);

    auto* footer = new QHBoxLayout();
    footer->addStretch(1);
    auto* closeBtn = new ElaPushButton(this);
    closeBtn->setIsAccent(true);
    closeBtn->setDefault(true);
    m_closeButton = closeBtn;
    connect(m_closeButton, &QPushButton::clicked, this, &QDialog::accept);
    footer->addWidget(m_closeButton);
    rootLayout->addLayout(footer);

    QWidget::setTabOrder(m_tabWidget, m_closeButton);
    AccessibilityHelper::configureAppBarButtons(this);

    retranslateUi();
}

QTabWidget* AboutDialog::tabWidget() const noexcept {
    return m_tabWidget;
}

QPlainTextEdit* AboutDialog::disclaimerTextView() const noexcept {
    return m_disclaimerView;
}

QPlainTextEdit* AboutDialog::licenseTextView() const noexcept {
    return m_licenseView;
}

void AboutDialog::retranslateUi() {
    setWindowTitle(tr("About BTSearcher"));
    setAccessibleName(tr("About BTSearcher"));
    AccessibilityHelper::configureAppBarButtons(this);

    m_tabWidget->setAccessibleName(tr("About sections"));
    m_disclaimerView->setAccessibleName(tr("Legal disclaimer text"));
    m_licenseView->setAccessibleName(tr("GNU AGPL v3.0 license text"));

    m_tabWidget->setTabText(0, tr("About"));
    m_tabWidget->setTabText(1, tr("Disclaimer"));
    m_tabWidget->setTabText(2, tr("License (AGPL v3.0)"));

    const QString version = !QCoreApplication::applicationVersion().isEmpty() ? QCoreApplication::applicationVersion()
                                                                              : QStringLiteral("1.0.0");

    m_titleLabel->setText(QStringLiteral("BTSearcher"));
    m_versionLabel->setText(tr("Version %1").arg(version));
    m_descriptionLabel->setText(tr("Desktop search client for public BitTorrent indexers, open archives, and Torznab "
                                   "endpoints."));
    m_featuresLabel->setText(
        tr("Searches 50 built-in public sources across movies, TV, anime, games, books, and music, resolves "
           "IMDb/TMDb/Bangumi/AniList/VNDB/ISBN/Steam IDs, extracts release metadata, and stores local bookmarks.\n"
           "Licensed under GNU AGPL v3.0 (AGPL-3.0-or-later)."));
    m_creditsLabel->setText(tr("C++23 · Qt 6 Widgets · ElaWidgetTools · lexbor · pugixml · rapidfuzz · RE2 · "
                               "nlohmann/json · spdlog · Qt6Keychain · SQLite"));
    m_closeButton->setText(tr("Close"));

    m_disclaimerView->setPlainText(DisclaimerService::fullDisclaimerText());
}

void AboutDialog::changeEvent(QEvent* event) {
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    ElaDialog::changeEvent(event);
}

QString AboutDialog::loadLicenseText() {
    QFile embedded(QStringLiteral(":/legal/LICENSE"));
    if (embedded.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString::fromUtf8(embedded.readAll());
    }
    return QStringLiteral("GNU AFFERO GENERAL PUBLIC LICENSE Version 3\nhttps://www.gnu.org/licenses/agpl-3.0.html");
}

} // namespace btsearcher
