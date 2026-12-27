// SPDX-License-Identifier: AGPL-3.0-or-later

#include "app/AboutDialog.h"

#include "app/ThemeManager.h"
#include "features/disclaimer/DisclaimerService.h"

#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFile>
#include <QFont>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPlainTextEdit>
#include <QTabWidget>
#include <QVBoxLayout>

namespace btsearcher {

AboutDialog::AboutDialog(QWidget* parent) : QDialog(parent) {
    ThemeManager::ensureResourcesInitialized();

    setModal(true);
    setMinimumSize(640, 480);

    auto* rootLayout = new QVBoxLayout(this);

    m_tabWidget = new QTabWidget(this);

    // Tab 1: About
    auto* aboutPage = new QWidget(m_tabWidget);
    auto* aboutLayout = new QVBoxLayout(aboutPage);
    aboutLayout->setSpacing(10);

    auto* headerLayout = new QHBoxLayout();
    headerLayout->setSpacing(12);

    auto* iconLabel = new QLabel(aboutPage);
    iconLabel->setPixmap(
        QIcon::fromTheme(QStringLiteral("help-about"), QIcon(QStringLiteral(":/icons/app.svg"))).pixmap(56, 56));
    iconLabel->setFixedSize(56, 56);
    headerLayout->addWidget(iconLabel, 0, Qt::AlignTop);

    auto* headerTextLayout = new QVBoxLayout();
    headerTextLayout->setSpacing(4);

    m_titleLabel = new QLabel(aboutPage);
    QFont titleFont = m_titleLabel->font();
    titleFont.setBold(true);
    titleFont.setPointSize(titleFont.pointSize() + 5);
    m_titleLabel->setFont(titleFont);
    headerTextLayout->addWidget(m_titleLabel);

    m_versionLabel = new QLabel(aboutPage);
    m_versionLabel->setProperty("muted", true);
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
    m_creditsLabel->setProperty("muted", true);
    aboutLayout->addWidget(m_creditsLabel);

    aboutLayout->addStretch(1);
    m_tabWidget->addTab(aboutPage, QString());

    // Tab 2: Disclaimer
    auto* disclaimerPage = new QWidget(m_tabWidget);
    auto* disclaimerLayout = new QVBoxLayout(disclaimerPage);
    disclaimerLayout->setContentsMargins(12, 12, 12, 12);

    m_disclaimerView = new QPlainTextEdit(disclaimerPage);
    m_disclaimerView->setReadOnly(true);
    disclaimerLayout->addWidget(m_disclaimerView, 1);
    m_tabWidget->addTab(disclaimerPage, QString());

    // Tab 3: License (GNU AGPL v3.0)
    auto* licensePage = new QWidget(m_tabWidget);
    auto* licenseLayout = new QVBoxLayout(licensePage);
    licenseLayout->setContentsMargins(12, 12, 12, 12);

    m_licenseView = new QPlainTextEdit(licensePage);
    m_licenseView->setReadOnly(true);
    QFont monoFont = m_licenseView->font();
    monoFont.setStyleHint(QFont::Monospace);
    monoFont.setFamily(QStringLiteral("monospace"));
    m_licenseView->setFont(monoFont);
    m_licenseView->setPlainText(loadLicenseText());
    licenseLayout->addWidget(m_licenseView, 1);
    m_tabWidget->addTab(licensePage, QString());

    rootLayout->addWidget(m_tabWidget, 1);

    m_buttonBox = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::accept);
    rootLayout->addWidget(m_buttonBox);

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

    m_tabWidget->setTabText(0, tr("About"));
    m_tabWidget->setTabText(1, tr("Disclaimer"));
    m_tabWidget->setTabText(2, tr("License (GNU AGPL v3.0)"));

    const QString version = !QCoreApplication::applicationVersion().isEmpty() ? QCoreApplication::applicationVersion()
                                                                              : QStringLiteral("1.0.0");

    m_titleLabel->setText(QStringLiteral("BTSearcher"));
    m_versionLabel->setText(tr("Version %1 \u2014 Multi-Site BitTorrent Meta-Search Client").arg(version));
    m_descriptionLabel->setText(tr("BTSearcher is a cross-platform C++23 / Qt 6 desktop meta-search client that "
                                   "aggregates public BitTorrent indexers, metadata ID lookups, multi-column quality "
                                   "sorting, and local bookmark/history management."));
    m_featuresLabel->setText(
        tr("<b>Supported Indexers:</b> RuTracker, The Pirate Bay, YTS, 1337x, EZTV, Nyaa, Mikan, DMHY, AcgnX, "
           "AnimeGarden, LibGen, Internet Archive, FitGirl Repacks, ByrutGame, DODI Repacks, Knaben, Torrents-CSV, "
           "SolidTorrents, and custom Torznab (Jackett / Prowlarr).<br>"
           "<b>Metadata Identifiers:</b> IMDb (tt...), TMDb (Movie &amp; TV), Bangumi (bgm:...), ISBN-10/13, and "
           "Steam AppID.<br>"
           "<b>License:</b> Free Software licensed under the GNU Affero General Public License v3.0 "
           "(AGPL-3.0-or-later)."));
    m_creditsLabel->setText(
        tr("Built with C++23, Qt 6 Widgets & WebEngine, gumbo-parser, pugixml, Qt6Keychain, and SQLite."));

    m_disclaimerView->setPlainText(DisclaimerService::fullDisclaimerText());
}

void AboutDialog::changeEvent(QEvent* event) {
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QDialog::changeEvent(event);
}

QString AboutDialog::loadLicenseText() {
    QFile embedded(QStringLiteral(":/legal/LICENSE"));
    if (embedded.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString::fromUtf8(embedded.readAll());
    }

    return QStringLiteral(
        "GNU AFFERO GENERAL PUBLIC LICENSE\n"
        "Version 3, 19 November 2007\n\n"
        "See the LICENSE file distributed with BTSearcher or https://www.gnu.org/licenses/agpl-3.0.html.");
}

} // namespace btsearcher
