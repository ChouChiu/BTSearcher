// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/SettingsDialog.h"

#include "features/auth/CaptchaDialog.h"
#include "features/auth/WebLoginDialog.h"
#include "shared/net/SiteCookieJar.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStyle>
#include <QTableWidget>
#include <QTabWidget>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>

namespace btsearcher {
namespace {

constexpr int kProxyModeGlobal = 0;
constexpr int kProxyModeProxy = 1;
constexpr int kProxyModeDirect = 2;

enum class StatusTone {
    Neutral,
    Success,
    Error
};

QIcon themedIcon(const QString& name, QStyle::StandardPixmap fallback, const QWidget* widget) {
    QIcon icon = QIcon::fromTheme(name);
    if (icon.isNull() && widget && widget->style()) {
        icon = widget->style()->standardIcon(fallback);
    }
    return icon;
}

QIcon themedIconOptional(const QString& name) {
    return QIcon::fromTheme(name);
}

void applyStatusPalette(QFrame* frame, QLabel* label, StatusTone tone) {
    if (!frame || !label) {
        return;
    }

    const QPalette base = frame->parentWidget()
        ? frame->parentWidget()->palette()
        : QApplication::palette();
    const bool isDark = base.color(QPalette::Window).lightnessF() < 0.5;

    QPalette pal = base;
    if (tone == StatusTone::Success) {
        const QColor bg = isDark
            ? QColor::fromHslF(135.0 / 360.0, 0.42, 0.24)
            : QColor::fromHslF(135.0 / 360.0, 0.48, 0.88);
        const QColor fg = isDark
            ? QColor::fromHslF(135.0 / 360.0, 0.55, 0.86)
            : QColor::fromHslF(135.0 / 360.0, 0.58, 0.22);
        pal.setColor(QPalette::Window, bg);
        pal.setColor(QPalette::WindowText, fg);
        pal.setColor(QPalette::Mid, fg);
    } else if (tone == StatusTone::Error) {
        const QColor bg = isDark
            ? QColor::fromHslF(0.0, 0.45, 0.25)
            : QColor::fromHslF(0.0, 0.65, 0.91);
        const QColor fg = isDark
            ? QColor::fromHslF(0.0, 0.70, 0.88)
            : QColor::fromHslF(0.0, 0.65, 0.30);
        pal.setColor(QPalette::Window, bg);
        pal.setColor(QPalette::WindowText, fg);
        pal.setColor(QPalette::Mid, fg);
    } else {
        pal.setColor(QPalette::Window, base.color(QPalette::AlternateBase));
        pal.setColor(QPalette::WindowText, base.color(QPalette::WindowText));
    }

    frame->setAutoFillBackground(true);
    frame->setPalette(pal);
    label->setPalette(pal);
}

QWidget* makeSecretFieldRow(
    QLineEdit* edit,
    const QString& showLabel,
    const QString& hideLabel,
    QWidget* parent
) {
    auto* container = new QWidget(parent);
    auto* layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    edit->setEchoMode(QLineEdit::Password);
    auto* toggleBtn = new QToolButton(container);
    toggleBtn->setCheckable(true);
    toggleBtn->setText(showLabel);
    toggleBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    const QIcon showIcon = themedIconOptional(QStringLiteral("view-visible"));
    const QIcon hideIcon = themedIconOptional(QStringLiteral("view-hidden"));
    if (!showIcon.isNull()) {
        toggleBtn->setIcon(showIcon);
    }
    QObject::connect(
        toggleBtn,
        &QToolButton::toggled,
        edit,
        [edit, toggleBtn, showLabel, hideLabel, showIcon, hideIcon](bool checked) {
            edit->setEchoMode(checked ? QLineEdit::Normal : QLineEdit::Password);
            toggleBtn->setText(checked ? hideLabel : showLabel);
            const QIcon& icon = checked ? hideIcon : showIcon;
            if (!icon.isNull()) {
                toggleBtn->setIcon(icon);
            }
        }
    );

    layout->addWidget(edit, 1);
    layout->addWidget(toggleBtn);
    return container;
}

int proxyModeFromSite(const SiteConfig& site) {
    if (!site.useProxyOverride) {
        return kProxyModeGlobal;
    }
    return site.proxyEnabled ? kProxyModeProxy : kProxyModeDirect;
}

void applyProxyModeToSite(SiteConfig& site, int mode) {
    if (mode == kProxyModeProxy) {
        site.useProxyOverride = true;
        site.proxyEnabled = true;
    } else if (mode == kProxyModeDirect) {
        site.useProxyOverride = true;
        site.proxyEnabled = false;
    } else {
        site.useProxyOverride = false;
        site.proxyEnabled = true;
    }
}

class TorznabEditorDialog : public QDialog {
public:
    explicit TorznabEditorDialog(const SiteConfig* existing, QWidget* parent = nullptr)
        : QDialog(parent) {
        setWindowTitle(
            existing
                ? SettingsDialog::tr("Edit Torznab Indexer")
                : SettingsDialog::tr("Add Torznab Indexer")
        );
        setModal(true);
        setMinimumWidth(480);

        auto* layout = new QVBoxLayout(this);
        auto* form = new QFormLayout();

        m_nameEdit = new QLineEdit(this);
        m_nameEdit->setPlaceholderText(SettingsDialog::tr("e.g. Jackett All / Prowlarr"));

        m_urlEdit = new QLineEdit(this);
        m_urlEdit->setPlaceholderText(
            SettingsDialog::tr("http://127.0.0.1:9117/api/v2.0/indexers/all/results/torznab")
        );

        m_apiKeyEdit = new QLineEdit(this);
        m_apiKeyEdit->setPlaceholderText(SettingsDialog::tr("Torznab API key"));

        m_enabledCheck = new QCheckBox(SettingsDialog::tr("Enable this indexer"), this);
        m_enabledCheck->setChecked(true);

        m_proxyCombo = new QComboBox(this);
        m_proxyCombo->addItem(SettingsDialog::tr("Global"), kProxyModeGlobal);
        m_proxyCombo->addItem(SettingsDialog::tr("Use Proxy"), kProxyModeProxy);
        m_proxyCombo->addItem(SettingsDialog::tr("Direct"), kProxyModeDirect);

        if (existing) {
            m_existingId = existing->id;
            m_nameEdit->setText(existing->displayName);
            m_urlEdit->setText(existing->baseUrl);
            m_apiKeyEdit->setText(existing->apiKey);
            m_enabledCheck->setChecked(existing->enabled);
            const int idx = m_proxyCombo->findData(proxyModeFromSite(*existing));
            if (idx >= 0) {
                m_proxyCombo->setCurrentIndex(idx);
            }
        }

        form->addRow(SettingsDialog::tr("Name:"), m_nameEdit);
        form->addRow(SettingsDialog::tr("Base URL:"), m_urlEdit);
        form->addRow(
            SettingsDialog::tr("API Key:"),
            makeSecretFieldRow(
                m_apiKeyEdit,
                SettingsDialog::tr("Show"),
                SettingsDialog::tr("Hide"),
                this
            )
        );
        form->addRow(SettingsDialog::tr("Proxy:"), m_proxyCombo);
        form->addRow(QString(), m_enabledCheck);
        layout->addLayout(form);

        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        m_okButton = buttons->button(QDialogButtonBox::Ok);
        layout->addWidget(buttons);

        auto updateValid = [this]() {
            const bool valid = !m_nameEdit->text().trimmed().isEmpty()
                && !m_urlEdit->text().trimmed().isEmpty();
            if (m_okButton) {
                m_okButton->setEnabled(valid);
            }
        };
        connect(m_nameEdit, &QLineEdit::textChanged, this, updateValid);
        connect(m_urlEdit, &QLineEdit::textChanged, this, updateValid);
        connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

        updateValid();
    }

    [[nodiscard]] SiteConfig toSiteConfig() const {
        SiteConfig site;
        site.id = m_existingId.isEmpty()
            ? QStringLiteral("torznab_%1")
                  .arg(QUuid::createUuid().toString(QUuid::Id128).left(12))
            : m_existingId;
        site.displayName = m_nameEdit->text().trimmed();
        site.baseUrl = m_urlEdit->text().trimmed();
        site.defaultBaseUrl = site.baseUrl;
        site.apiKey = m_apiKeyEdit->text().trimmed();
        site.enabled = m_enabledCheck->isChecked();
        site.requiresAuth = false;
        site.isTorznab = true;
        applyProxyModeToSite(site, m_proxyCombo->currentData().toInt());
        return site;
    }

private:
    QString m_existingId;
    QLineEdit* m_nameEdit = nullptr;
    QLineEdit* m_urlEdit = nullptr;
    QLineEdit* m_apiKeyEdit = nullptr;
    QCheckBox* m_enabledCheck = nullptr;
    QComboBox* m_proxyCombo = nullptr;
    QPushButton* m_okButton = nullptr;
};

} // namespace

SettingsDialog::SettingsDialog(
    SettingsService& settingsService,
    AuthService& authService,
    HttpClient& httpClient,
    QWidget* parent
)
    : QDialog(parent)
    , m_settingsService(settingsService)
    , m_authService(authService)
    , m_httpClient(httpClient) {
    setWindowTitle(tr("Settings"));
    setWindowIcon(themedIcon(QStringLiteral("configure"), QStyle::SP_FileDialogDetailedView, this));
    setModal(true);
    resize(860, 680);

    auto* rootLayout = new QVBoxLayout(this);

    m_tabs = new QTabWidget(this);
    m_tabs->addTab(
        buildSitesAndAuthTab(),
        themedIconOptional(QStringLiteral("network-server")),
        tr("Sites & Auth")
    );
    m_tabs->addTab(
        buildMetadataTab(),
        themedIconOptional(QStringLiteral("document-properties")),
        tr("Metadata APIs")
    );
    m_tabs->addTab(
        buildNetworkTab(),
        themedIconOptional(QStringLiteral("preferences-system-network")),
        tr("Network & Proxy")
    );
    m_tabs->addTab(
        buildAppearanceTab(),
        themedIconOptional(QStringLiteral("preferences-desktop-theme")),
        tr("Appearance & General")
    );
    rootLayout->addWidget(m_tabs, 1);

    m_buttonBox = new QDialogButtonBox(
        QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel,
        this
    );
    rootLayout->addWidget(m_buttonBox);

    connect(m_buttonBox, &QDialogButtonBox::accepted, this, [this]() {
        applySettings();
        accept();
    });
    connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    if (QPushButton* applyBtn = m_buttonBox->button(QDialogButtonBox::Apply)) {
        connect(applyBtn, &QPushButton::clicked, this, &SettingsDialog::applySettings);
    }

    loadSettingsToUi(m_settingsService.current());
}

void SettingsDialog::changeEvent(QEvent* event) {
    QDialog::changeEvent(event);
    if (!event) {
        return;
    }
    const auto type = event->type();
    if (type == QEvent::PaletteChange
        || type == QEvent::ApplicationPaletteChange
        || type == QEvent::StyleChange) {
        refreshRuTrackerStatus(m_rtStatusOverrideMessage, m_rtStatusIsError);
    }
}

QWidget* SettingsDialog::buildSitesAndAuthTab() {
    auto* scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    auto* container = new QWidget(scrollArea);
    auto* layout = new QVBoxLayout(container);

    // 1. Built-in sites table
    auto* sitesGroup = new QGroupBox(tr("Built-in Search Sites"), container);
    auto* sitesLayout = new QVBoxLayout(sitesGroup);

    m_sitesTable = new QTableWidget(0, 5, sitesGroup);
    m_sitesTable->setHorizontalHeaderLabels({
        tr("Enabled"),
        tr("Site"),
        tr("Base URL / Mirror"),
        tr("Proxy"),
        tr("Action"),
    });
    m_sitesTable->verticalHeader()->setVisible(false);
    m_sitesTable->verticalHeader()->setDefaultSectionSize(38);
    m_sitesTable->setAlternatingRowColors(true);
    m_sitesTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_sitesTable->setMinimumHeight(300);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    sitesLayout->addWidget(m_sitesTable);
    layout->addWidget(sitesGroup);

    // 2. RuTracker Authentication group
    auto* rtGroup = new QGroupBox(tr("RuTracker Authentication"), container);
    auto* rtLayout = new QVBoxLayout(rtGroup);

    m_rtStatusFrame = new QFrame(rtGroup);
    m_rtStatusFrame->setFrameStyle(QFrame::StyledPanel | QFrame::Plain);
    auto* rtStatusLayout = new QHBoxLayout(m_rtStatusFrame);
    rtStatusLayout->setContentsMargins(8, 6, 8, 6);

    m_rtStatusIconLabel = new QLabel(m_rtStatusFrame);
    m_rtStatusLabel = new QLabel(m_rtStatusFrame);
    m_rtStatusLabel->setWordWrap(true);
    rtStatusLayout->addWidget(m_rtStatusIconLabel, 0, Qt::AlignVCenter);
    rtStatusLayout->addWidget(m_rtStatusLabel, 1);
    rtLayout->addWidget(m_rtStatusFrame);

    auto* credForm = new QFormLayout();
    m_rtUsernameEdit = new QLineEdit(rtGroup);
    m_rtUsernameEdit->setPlaceholderText(tr("RuTracker username"));
    m_rtPasswordEdit = new QLineEdit(rtGroup);
    m_rtPasswordEdit->setPlaceholderText(tr("RuTracker password"));
    credForm->addRow(tr("Username:"), m_rtUsernameEdit);
    credForm->addRow(
        tr("Password:"),
        makeSecretFieldRow(m_rtPasswordEdit, tr("Show"), tr("Hide"), rtGroup)
    );
    rtLayout->addLayout(credForm);

    auto* actionRow = new QHBoxLayout();
    m_rtLoginButton = new QPushButton(
        themedIconOptional(QStringLiteral("dialog-password")),
        tr("Login with Credentials"),
        rtGroup
    );
    m_rtWebLoginButton = new QPushButton(
        themedIcon(QStringLiteral("internet-web-browser"), QStyle::SP_DriveNetIcon, this),
        tr("Browser Login (WebEngine)"),
        rtGroup
    );
    m_rtTestButton = new QPushButton(
        themedIcon(QStringLiteral("network-connect"), QStyle::SP_DialogApplyButton, this),
        tr("Test Session"),
        rtGroup
    );
    m_rtClearButton = new QPushButton(
        themedIcon(QStringLiteral("edit-clear"), QStyle::SP_DialogResetButton, this),
        tr("Clear Session"),
        rtGroup
    );
    actionRow->addWidget(m_rtLoginButton);
    actionRow->addWidget(m_rtWebLoginButton);
    actionRow->addWidget(m_rtTestButton);
    actionRow->addWidget(m_rtClearButton);
    actionRow->addStretch();
    rtLayout->addLayout(actionRow);

    auto* cookieRow = new QHBoxLayout();
    m_rtCookieImportEdit = new QLineEdit(rtGroup);
    m_rtCookieImportEdit->setPlaceholderText(tr("Paste Cookie header (e.g. bb_session=...)"));
    m_rtCookieImportButton = new QPushButton(
        themedIconOptional(QStringLiteral("document-import")),
        tr("Import Cookie"),
        rtGroup
    );
    cookieRow->addWidget(m_rtCookieImportEdit, 1);
    cookieRow->addWidget(m_rtCookieImportButton);
    rtLayout->addLayout(cookieRow);

    layout->addWidget(rtGroup);

    connect(m_rtLoginButton, &QPushButton::clicked, this, &SettingsDialog::onRuTrackerCredentialLogin);
    connect(m_rtWebLoginButton, &QPushButton::clicked, this, &SettingsDialog::onRuTrackerWebLogin);
    connect(m_rtTestButton, &QPushButton::clicked, this, &SettingsDialog::onRuTrackerTestSession);
    connect(m_rtClearButton, &QPushButton::clicked, this, &SettingsDialog::onRuTrackerClearSession);
    connect(m_rtCookieImportButton, &QPushButton::clicked, this, &SettingsDialog::onRuTrackerImportCookie);

    // 3. Torznab Indexers group
    auto* torznabGroup = new QGroupBox(tr("Torznab Indexers (Jackett / Prowlarr)"), container);
    auto* torznabLayout = new QVBoxLayout(torznabGroup);

    m_torznabTable = new QTableWidget(0, 4, torznabGroup);
    m_torznabTable->setHorizontalHeaderLabels({
        tr("Enabled"),
        tr("Name"),
        tr("Base URL"),
        tr("API Key"),
    });
    m_torznabTable->verticalHeader()->setVisible(false);
    m_torznabTable->verticalHeader()->setDefaultSectionSize(32);
    m_torznabTable->setAlternatingRowColors(true);
    m_torznabTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_torznabTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_torznabTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_torznabTable->setMinimumHeight(140);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    torznabLayout->addWidget(m_torznabTable);

    auto* torznabButtons = new QHBoxLayout();
    m_torznabAddButton = new QPushButton(themedIconOptional(QStringLiteral("list-add")), tr("Add..."), torznabGroup);
    m_torznabEditButton = new QPushButton(themedIconOptional(QStringLiteral("document-edit")), tr("Edit..."), torznabGroup);
    m_torznabRemoveButton = new QPushButton(themedIconOptional(QStringLiteral("list-remove")), tr("Remove"), torznabGroup);
    torznabButtons->addWidget(m_torznabAddButton);
    torznabButtons->addWidget(m_torznabEditButton);
    torznabButtons->addWidget(m_torznabRemoveButton);
    torznabButtons->addStretch();
    torznabLayout->addLayout(torznabButtons);

    layout->addWidget(torznabGroup);
    layout->addStretch();

    connect(m_torznabAddButton, &QPushButton::clicked, this, &SettingsDialog::onAddTorznab);
    connect(m_torznabEditButton, &QPushButton::clicked, this, &SettingsDialog::onEditTorznab);
    connect(m_torznabRemoveButton, &QPushButton::clicked, this, &SettingsDialog::onRemoveTorznab);
    connect(m_torznabTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) {
        onEditTorznab();
    });

    scrollArea->setWidget(container);
    return scrollArea;
}

QWidget* SettingsDialog::buildMetadataTab() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* noteLabel = new QLabel(
        tr("API keys are optional. Keyless metadata sources (TVmaze, Open Library, Steam, Jikan, iTunes) work out of the box. Adding TMDb or OMDb keys enables richer movie/TV posters, ratings, and localized synopses."),
        page
    );
    noteLabel->setWordWrap(true);
    layout->addWidget(noteLabel);

    auto* keysGroup = new QGroupBox(tr("API Credentials"), page);
    auto* form = new QFormLayout(keysGroup);

    m_tmdbKeyEdit = new QLineEdit(keysGroup);
    m_tmdbKeyEdit->setPlaceholderText(tr("TMDb v3 API key or v4 Bearer token"));

    m_omdbKeyEdit = new QLineEdit(keysGroup);
    m_omdbKeyEdit->setPlaceholderText(tr("OMDb API key"));

    form->addRow(
        tr("TMDb API Key / Bearer Token:"),
        makeSecretFieldRow(m_tmdbKeyEdit, tr("Show"), tr("Hide"), keysGroup)
    );
    form->addRow(
        tr("OMDb API Key:"),
        makeSecretFieldRow(m_omdbKeyEdit, tr("Show"), tr("Hide"), keysGroup)
    );
    layout->addWidget(keysGroup);

    auto* cacheGroup = new QGroupBox(tr("Metadata Cache"), page);
    auto* cacheLayout = new QHBoxLayout(cacheGroup);
    m_clearCacheButton = new QPushButton(
        themedIcon(QStringLiteral("edit-clear-all"), QStyle::SP_TrashIcon, this),
        tr("Clear Metadata Cache"),
        cacheGroup
    );
    m_cacheFeedbackLabel = new QLabel(cacheGroup);
    cacheLayout->addWidget(m_clearCacheButton);
    cacheLayout->addWidget(m_cacheFeedbackLabel, 1);
    layout->addWidget(cacheGroup);

    connect(m_clearCacheButton, &QPushButton::clicked, this, [this]() {
        emit clearMetadataCacheRequested();
        if (m_cacheFeedbackLabel) {
            m_cacheFeedbackLabel->setText(tr("Metadata cache clear requested."));
        }
    });

    layout->addStretch();
    return page;
}

QWidget* SettingsDialog::buildNetworkTab() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* proxyGroup = new QGroupBox(tr("Global Proxy"), page);
    auto* proxyLayout = new QVBoxLayout(proxyGroup);

    m_proxyEnabledCheck = new QCheckBox(tr("Enable Global Proxy"), proxyGroup);
    proxyLayout->addWidget(m_proxyEnabledCheck);

    auto* systemProxyHintLabel = new QLabel(
        tr("When disabled, BTSearcher automatically uses the system and environment proxy settings."),
        proxyGroup
    );
    systemProxyHintLabel->setWordWrap(true);
    systemProxyHintLabel->setEnabled(false);
    proxyLayout->addWidget(systemProxyHintLabel);

    auto* form = new QFormLayout();
    m_proxyTypeCombo = new QComboBox(proxyGroup);
    m_proxyTypeCombo->addItem(tr("HTTP"), static_cast<int>(ProxyType::Http));
    m_proxyTypeCombo->addItem(tr("SOCKS5"), static_cast<int>(ProxyType::Socks5));

    m_proxyHostEdit = new QLineEdit(proxyGroup);
    m_proxyHostEdit->setPlaceholderText(tr("127.0.0.1"));

    m_proxyPortSpin = new QSpinBox(proxyGroup);
    m_proxyPortSpin->setRange(0, 65535);
    m_proxyPortSpin->setValue(7890);

    m_proxyUserEdit = new QLineEdit(proxyGroup);
    m_proxyUserEdit->setPlaceholderText(tr("Optional"));

    m_proxyPassEdit = new QLineEdit(proxyGroup);
    m_proxyPassEdit->setPlaceholderText(tr("Optional"));

    form->addRow(tr("Proxy Type:"), m_proxyTypeCombo);
    form->addRow(tr("Host:"), m_proxyHostEdit);
    form->addRow(tr("Port:"), m_proxyPortSpin);
    form->addRow(tr("Username:"), m_proxyUserEdit);
    form->addRow(
        tr("Password:"),
        makeSecretFieldRow(m_proxyPassEdit, tr("Show"), tr("Hide"), proxyGroup)
    );
    proxyLayout->addLayout(form);
    layout->addWidget(proxyGroup);

    auto* connGroup = new QGroupBox(tr("Connection"), page);
    auto* connForm = new QFormLayout(connGroup);
    m_timeoutSecondsSpin = new QSpinBox(connGroup);
    m_timeoutSecondsSpin->setRange(3, 120);
    m_timeoutSecondsSpin->setSuffix(tr(" s"));
    m_timeoutSecondsSpin->setValue(15);
    connForm->addRow(tr("Request Timeout:"), m_timeoutSecondsSpin);
    layout->addWidget(connGroup);

    connect(m_proxyEnabledCheck, &QCheckBox::toggled, this, &SettingsDialog::updateProxyFieldsEnabled);

    layout->addStretch();
    return page;
}

QWidget* SettingsDialog::buildAppearanceTab() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* generalGroup = new QGroupBox(tr("Interface & Search"), page);
    auto* form = new QFormLayout(generalGroup);

    m_languageCombo = new QComboBox(generalGroup);
    m_languageCombo->addItem(tr("简体中文 (zh_CN)"), QStringLiteral("zh_CN"));
    m_languageCombo->addItem(tr("English (en_US)"), QStringLiteral("en_US"));

    m_themeCombo = new QComboBox(generalGroup);
    m_themeCombo->addItem(tr("System"), QStringLiteral("system"));
    m_themeCombo->addItem(tr("Light"), QStringLiteral("light"));
    m_themeCombo->addItem(tr("Dark"), QStringLiteral("dark"));

    m_maxResultsSpin = new QSpinBox(generalGroup);
    m_maxResultsSpin->setRange(10, 200);
    m_maxResultsSpin->setValue(50);

    form->addRow(tr("Language:"), m_languageCombo);
    form->addRow(tr("Theme:"), m_themeCombo);
    form->addRow(tr("Max Results per Provider:"), m_maxResultsSpin);
    layout->addWidget(generalGroup);

    auto* maintenanceGroup = new QGroupBox(tr("Privacy & Maintenance"), page);
    auto* maintenanceLayout = new QVBoxLayout(maintenanceGroup);
    auto* btnRow = new QHBoxLayout();

    m_resetDisclaimerButton = new QPushButton(
        themedIcon(QStringLiteral("edit-undo"), QStyle::SP_DialogResetButton, this),
        tr("Reset Legal Disclaimer"),
        maintenanceGroup
    );
    m_clearHistoryButton = new QPushButton(
        themedIcon(QStringLiteral("edit-clear-history"), QStyle::SP_TrashIcon, this),
        tr("Clear Search History"),
        maintenanceGroup
    );
    btnRow->addWidget(m_resetDisclaimerButton);
    btnRow->addWidget(m_clearHistoryButton);
    btnRow->addStretch();
    maintenanceLayout->addLayout(btnRow);

    m_maintenanceFeedbackLabel = new QLabel(maintenanceGroup);
    maintenanceLayout->addWidget(m_maintenanceFeedbackLabel);
    layout->addWidget(maintenanceGroup);

    connect(m_resetDisclaimerButton, &QPushButton::clicked, this, [this]() {
        emit resetDisclaimerRequested();
        if (m_maintenanceFeedbackLabel) {
            m_maintenanceFeedbackLabel->setText(tr("Legal disclaimer reset requested."));
        }
    });
    connect(m_clearHistoryButton, &QPushButton::clicked, this, [this]() {
        emit clearHistoryRequested();
        if (m_maintenanceFeedbackLabel) {
            m_maintenanceFeedbackLabel->setText(tr("Search history clear requested."));
        }
    });

    layout->addStretch();
    return page;
}

void SettingsDialog::loadSettingsToUi(const AppSettings& settings) {
    m_builtInSites = settings.sites.isEmpty() ? SettingsService::defaultSiteConfigs() : settings.sites;
    m_torznabSites = settings.torznabSites;

    populateBuiltInSitesTable(m_builtInSites);
    refreshTorznabTable();

    const SiteCredentials rtCreds = m_settingsService.loadRuTrackerCredentials();
    m_rtUsernameEdit->setText(rtCreds.username);
    m_rtPasswordEdit->setText(rtCreds.password);
    refreshRuTrackerStatus();

    m_tmdbKeyEdit->setText(settings.tmdbApiKey);
    m_omdbKeyEdit->setText(settings.omdbApiKey);

    m_proxyEnabledCheck->setChecked(settings.proxy.enabled);
    const int proxyTypeIdx = m_proxyTypeCombo->findData(static_cast<int>(settings.proxy.type));
    if (proxyTypeIdx >= 0) {
        m_proxyTypeCombo->setCurrentIndex(proxyTypeIdx);
    }
    m_proxyHostEdit->setText(settings.proxy.host);
    m_proxyPortSpin->setValue(settings.proxy.port);
    m_proxyUserEdit->setText(settings.proxy.username);
    m_proxyPassEdit->setText(settings.proxy.password);
    updateProxyFieldsEnabled();

    const int timeoutSecs = std::clamp(settings.requestTimeoutMs / 1000, 3, 120);
    m_timeoutSecondsSpin->setValue(timeoutSecs);

    const int langIdx = m_languageCombo->findData(settings.language);
    if (langIdx >= 0) {
        m_languageCombo->setCurrentIndex(langIdx);
    }

    const int themeIdx = m_themeCombo->findData(settings.theme);
    if (themeIdx >= 0) {
        m_themeCombo->setCurrentIndex(themeIdx);
    }

    m_maxResultsSpin->setValue(std::clamp(settings.maxResultsPerProvider, 10, 200));
}

void SettingsDialog::populateBuiltInSitesTable(const QList<SiteConfig>& sites) {
    m_sitesTable->setRowCount(static_cast<int>(sites.size()));

    int rowHeight = 36;

    for (int row = 0; row < sites.size(); ++row) {
        const SiteConfig& site = sites.at(row);

        auto* enableWidget = new QWidget(m_sitesTable);
        auto* enableLayout = new QHBoxLayout(enableWidget);
        enableLayout->setContentsMargins(6, 2, 6, 2);
        enableLayout->setAlignment(Qt::AlignCenter);
        auto* enableCheck = new QCheckBox(enableWidget);
        enableCheck->setChecked(site.enabled);
        enableLayout->addWidget(enableCheck);
        m_sitesTable->setCellWidget(row, 0, enableWidget);

        const QString label = site.requiresAuth
            ? tr("%1 (Auth)").arg(site.displayName)
            : site.displayName;
        auto* nameItem = new QTableWidgetItem(label);
        nameItem->setFlags(nameItem->flags() & ~Qt::ItemIsEditable);
        nameItem->setData(Qt::UserRole, site.id);
        m_sitesTable->setItem(row, 1, nameItem);

        auto* urlContainer = new QWidget(m_sitesTable);
        auto* urlLayout = new QHBoxLayout(urlContainer);
        urlLayout->setContentsMargins(4, 3, 4, 3);
        auto* urlEdit = new QLineEdit(site.effectiveBaseUrl(), urlContainer);
        urlEdit->setPlaceholderText(site.defaultBaseUrl);
        urlLayout->addWidget(urlEdit);
        m_sitesTable->setCellWidget(row, 2, urlContainer);

        auto* proxyContainer = new QWidget(m_sitesTable);
        auto* proxyLayout = new QHBoxLayout(proxyContainer);
        proxyLayout->setContentsMargins(4, 3, 4, 3);
        auto* proxyCombo = new QComboBox(proxyContainer);
        proxyCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        proxyCombo->addItem(tr("Global"), kProxyModeGlobal);
        proxyCombo->addItem(tr("Use Proxy"), kProxyModeProxy);
        proxyCombo->addItem(tr("Direct"), kProxyModeDirect);
        const int proxyIdx = proxyCombo->findData(proxyModeFromSite(site));
        if (proxyIdx >= 0) {
            proxyCombo->setCurrentIndex(proxyIdx);
        }
        proxyCombo->setMinimumWidth(proxyCombo->sizeHint().width() + 14);
        proxyLayout->addWidget(proxyCombo);
        m_sitesTable->setCellWidget(row, 3, proxyContainer);

        auto* resetContainer = new QWidget(m_sitesTable);
        auto* resetLayout = new QHBoxLayout(resetContainer);
        resetLayout->setContentsMargins(4, 3, 4, 3);
        auto* resetBtn = new QPushButton(
            themedIcon(QStringLiteral("edit-undo"), QStyle::SP_BrowserReload, this),
            tr("Reset URL"),
            resetContainer
        );
        const QString defaultUrl = site.defaultBaseUrl;
        connect(resetBtn, &QPushButton::clicked, urlEdit, [urlEdit, defaultUrl]() {
            urlEdit->setText(defaultUrl);
        });
        resetLayout->addWidget(resetBtn);
        m_sitesTable->setCellWidget(row, 4, resetContainer);

        rowHeight = std::max({
            rowHeight,
            urlEdit->sizeHint().height() + 8,
            proxyCombo->sizeHint().height() + 8,
            resetBtn->sizeHint().height() + 8,
        });
    }

    m_sitesTable->verticalHeader()->setDefaultSectionSize(rowHeight);
    m_sitesTable->verticalHeader()->setMinimumSectionSize(rowHeight);
    m_sitesTable->resizeRowsToContents();

    const int headerHeight = m_sitesTable->horizontalHeader()->sizeHint().height();
    const int visibleRows = std::clamp(static_cast<int>(sites.size()), 4, 7);
    m_sitesTable->setMinimumHeight(headerHeight + rowHeight * visibleRows + 12);
}

void SettingsDialog::refreshTorznabTable() {
    m_torznabTable->setRowCount(static_cast<int>(m_torznabSites.size()));

    for (int row = 0; row < m_torznabSites.size(); ++row) {
        const SiteConfig& site = m_torznabSites.at(row);

        auto* enabledItem = new QTableWidgetItem(site.enabled ? tr("Yes") : tr("No"));
        enabledItem->setTextAlignment(Qt::AlignCenter);
        m_torznabTable->setItem(row, 0, enabledItem);

        m_torznabTable->setItem(row, 1, new QTableWidgetItem(site.displayName));
        m_torznabTable->setItem(row, 2, new QTableWidgetItem(site.baseUrl));

        const QString maskedKey = site.apiKey.isEmpty()
            ? tr("(none)")
            : QStringLiteral("••••••••");
        m_torznabTable->setItem(row, 3, new QTableWidgetItem(maskedKey));
    }

    m_torznabTable->resizeRowsToContents();
}

SiteConfig SettingsDialog::currentRuTrackerConfig() const {
    for (int row = 0; row < m_builtInSites.size() && row < m_sitesTable->rowCount(); ++row) {
        if (m_builtInSites.at(row).id == QLatin1String("rutracker")) {
            SiteConfig site = m_builtInSites.at(row);
            if (QWidget* urlCell = m_sitesTable->cellWidget(row, 2)) {
                if (auto* urlEdit = urlCell->findChild<QLineEdit*>()) {
                    const QString edited = urlEdit->text().trimmed();
                    site.baseUrl = edited.isEmpty() ? site.defaultBaseUrl : edited;
                }
            }
            if (QWidget* proxyCell = m_sitesTable->cellWidget(row, 3)) {
                if (auto* proxyCombo = proxyCell->findChild<QComboBox*>()) {
                    applyProxyModeToSite(site, proxyCombo->currentData().toInt());
                }
            }
            return site;
        }
    }

    SiteConfig fallback;
    fallback.id = QStringLiteral("rutracker");
    fallback.displayName = QStringLiteral("RuTracker");
    fallback.baseUrl = QStringLiteral("https://rutracker.org");
    fallback.defaultBaseUrl = fallback.baseUrl;
    fallback.requiresAuth = true;
    return fallback;
}

AppSettings SettingsDialog::collectSettingsFromUi() const {
    AppSettings settings = m_settingsService.current();

    QList<SiteConfig> updatedBuiltIns = m_builtInSites;
    for (int row = 0; row < updatedBuiltIns.size() && row < m_sitesTable->rowCount(); ++row) {
        SiteConfig& site = updatedBuiltIns[row];

        if (QWidget* cell = m_sitesTable->cellWidget(row, 0)) {
            if (auto* check = cell->findChild<QCheckBox*>()) {
                site.enabled = check->isChecked();
            }
        }
        if (QWidget* urlCell = m_sitesTable->cellWidget(row, 2)) {
            if (auto* urlEdit = urlCell->findChild<QLineEdit*>()) {
                const QString edited = urlEdit->text().trimmed();
                site.baseUrl = edited.isEmpty() ? site.defaultBaseUrl : edited;
            }
        }
        if (QWidget* proxyCell = m_sitesTable->cellWidget(row, 3)) {
            if (auto* proxyCombo = proxyCell->findChild<QComboBox*>()) {
                applyProxyModeToSite(site, proxyCombo->currentData().toInt());
            }
        }
    }
    settings.sites = std::move(updatedBuiltIns);
    settings.torznabSites = m_torznabSites;

    settings.tmdbApiKey = m_tmdbKeyEdit->text().trimmed();
    settings.omdbApiKey = m_omdbKeyEdit->text().trimmed();

    settings.proxy.enabled = m_proxyEnabledCheck->isChecked();
    settings.proxy.type = static_cast<ProxyType>(m_proxyTypeCombo->currentData().toInt());
    settings.proxy.host = m_proxyHostEdit->text().trimmed();
    settings.proxy.port = m_proxyPortSpin->value();
    settings.proxy.username = m_proxyUserEdit->text();
    settings.proxy.password = m_proxyPassEdit->text();
    settings.requestTimeoutMs = m_timeoutSecondsSpin->value() * 1000;

    settings.language = m_languageCombo->currentData().toString();
    settings.theme = m_themeCombo->currentData().toString();
    settings.maxResultsPerProvider = m_maxResultsSpin->value();

    return settings;
}

void SettingsDialog::applySettings() {
    const AppSettings updated = collectSettingsFromUi();
    m_settingsService.save(updated);
    m_settingsService.applyProxy(m_httpClient);
    (void)m_settingsService.saveRuTrackerCredentials(
        m_rtUsernameEdit->text().trimmed(),
        m_rtPasswordEdit->text()
    );
    m_builtInSites = updated.sites;
    refreshRuTrackerStatus();
    emit settingsApplied(updated);
}

void SettingsDialog::refreshRuTrackerStatus(const QString& overrideMessage, bool isError) {
    m_rtStatusOverrideMessage = overrideMessage;
    m_rtStatusIsError = isError;

    if (!m_rtStatusLabel || !m_rtStatusFrame) {
        return;
    }

    const SiteConfig rtSite = currentRuTrackerConfig();
    const bool hasCookie = m_authService.hasSessionCookie(rtSite.id, rtSite.effectiveBaseUrl());

    QString text;
    if (!overrideMessage.isEmpty()) {
        text = overrideMessage;
    } else if (hasCookie) {
        text = tr("Status: Session cookie present (bb_session).");
    } else {
        text = tr("Status: Not authenticated.");
    }
    m_rtStatusLabel->setText(text);

    StatusTone tone = StatusTone::Neutral;
    QIcon statusIcon = themedIcon(QStringLiteral("dialog-information"), QStyle::SP_MessageBoxInformation, this);
    if (isError) {
        tone = StatusTone::Error;
        statusIcon = themedIcon(QStringLiteral("dialog-error"), QStyle::SP_MessageBoxCritical, this);
    } else if (hasCookie) {
        tone = StatusTone::Success;
        statusIcon = themedIcon(QStringLiteral("emblem-checked"), QStyle::SP_DialogApplyButton, this);
    }

    if (m_rtStatusIconLabel) {
        m_rtStatusIconLabel->setPixmap(statusIcon.pixmap(16, 16));
    }
    applyStatusPalette(m_rtStatusFrame, m_rtStatusLabel, tone);
}

void SettingsDialog::setRuTrackerAuthBusy(bool busy) {
    m_rtLoginButton->setEnabled(!busy);
    m_rtWebLoginButton->setEnabled(!busy);
    m_rtTestButton->setEnabled(!busy);
    m_rtClearButton->setEnabled(!busy);
    m_rtCookieImportButton->setEnabled(!busy);
}

void SettingsDialog::onRuTrackerCredentialLogin() {
    const QString username = m_rtUsernameEdit->text().trimmed();
    const QString password = m_rtPasswordEdit->text();
    if (username.isEmpty() || password.isEmpty()) {
        refreshRuTrackerStatus(tr("Please enter both RuTracker username and password."), true);
        return;
    }

    const SiteConfig rtSite = currentRuTrackerConfig();
    (void)m_settingsService.saveRuTrackerCredentials(username, password);

    setRuTrackerAuthBusy(true);
    refreshRuTrackerStatus(tr("Signing in to RuTracker..."));

    m_authService.loginRuTracker(
        rtSite,
        username,
        password,
        std::nullopt,
        QString(),
        this,
        [this, rtSite, username, password](std::expected<LoginResult, QString> result) {
            handleRuTrackerLoginResponse(rtSite, username, password, std::move(result));
        }
    );
}

void SettingsDialog::handleRuTrackerLoginResponse(
    const SiteConfig& site,
    const QString& username,
    const QString& password,
    std::expected<LoginResult, QString> result
) {
    if (!result.has_value()) {
        setRuTrackerAuthBusy(false);
        refreshRuTrackerStatus(tr("Login failed: %1").arg(result.error()), true);
        return;
    }

    if (result->authenticated) {
        setRuTrackerAuthBusy(false);
        refreshRuTrackerStatus(tr("Authenticated with RuTracker successfully."), false);
        return;
    }

    if (result->captcha.has_value()) {
        const CaptchaChallenge challenge = *result->captcha;
        if (!challenge.imageUrl.isValid()) {
            setRuTrackerAuthBusy(false);
            refreshRuTrackerStatus(
                tr("RuTracker requested a CAPTCHA, but the image URL could not be resolved. Please try Browser Login."),
                true
            );
            return;
        }

        refreshRuTrackerStatus(tr("Downloading CAPTCHA image..."));
        RequestOptions imgOpts;
        imgOpts.proxyOverride = site.proxyOverrideOption();
        imgOpts.headers.insert("Referer", (site.effectiveBaseUrl() + QStringLiteral("/forum/login.php")).toUtf8());

        m_httpClient.get(
            challenge.imageUrl,
            imgOpts,
            this,
            [this, site, username, password, challenge](std::expected<HttpResponse, QString> imgResp) {
                if (!imgResp.has_value() || imgResp->body.isEmpty()) {
                    setRuTrackerAuthBusy(false);
                    const QString reason = imgResp.has_value()
                        ? tr("Empty CAPTCHA image response")
                        : imgResp.error();
                    refreshRuTrackerStatus(tr("Failed to load CAPTCHA image: %1").arg(reason), true);
                    return;
                }

                const auto code = CaptchaDialog::prompt(imgResp->body, site.displayName, this);
                if (!code.has_value()) {
                    setRuTrackerAuthBusy(false);
                    refreshRuTrackerStatus(tr("Login cancelled."));
                    return;
                }

                refreshRuTrackerStatus(tr("Submitting verification code..."));
                m_authService.loginRuTracker(
                    site,
                    username,
                    password,
                    challenge,
                    *code,
                    this,
                    [this, site, username, password](std::expected<LoginResult, QString> retryResult) {
                        handleRuTrackerLoginResponse(site, username, password, std::move(retryResult));
                    }
                );
            }
        );
        return;
    }

    setRuTrackerAuthBusy(false);
    refreshRuTrackerStatus(
        result->message.isEmpty() ? tr("Authentication failed.") : result->message,
        true
    );
}

void SettingsDialog::onRuTrackerWebLogin() {
    const SiteConfig rtSite = currentRuTrackerConfig();
    QString baseUrl = rtSite.effectiveBaseUrl();
    while (baseUrl.endsWith(QLatin1Char('/'))) {
        baseUrl.chop(1);
    }

    const QUrl loginUrl(baseUrl + QStringLiteral("/forum/login.php"));
    const QString domain = SiteCookieJar::normalizeDomain(baseUrl);

    WebLoginDialog dialog(loginUrl, domain, QStringLiteral("bb_session"), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const auto saved = m_authService.saveWebCookies(
        rtSite.id,
        baseUrl,
        dialog.capturedCookies(),
        dialog.capturedUserAgent()
    );
    if (!saved.has_value()) {
        refreshRuTrackerStatus(tr("Failed to save captured cookies: %1").arg(saved.error()), true);
        return;
    }

    refreshRuTrackerStatus(tr("Browser session cookies saved successfully."), false);
}

void SettingsDialog::onRuTrackerImportCookie() {
    const QString rawHeader = m_rtCookieImportEdit->text().trimmed();
    if (rawHeader.isEmpty()) {
        refreshRuTrackerStatus(tr("Please paste a Cookie header first."), true);
        return;
    }

    const SiteConfig rtSite = currentRuTrackerConfig();
    const auto saved = m_authService.saveManualCookies(rtSite.id, rtSite.effectiveBaseUrl(), rawHeader);
    if (!saved.has_value()) {
        refreshRuTrackerStatus(tr("Cookie import failed: %1").arg(saved.error()), true);
        return;
    }

    m_rtCookieImportEdit->clear();
    refreshRuTrackerStatus(tr("Cookies imported and saved successfully."), false);
}

void SettingsDialog::onRuTrackerTestSession() {
    const SiteConfig rtSite = currentRuTrackerConfig();
    setRuTrackerAuthBusy(true);
    refreshRuTrackerStatus(tr("Verifying RuTracker session..."));

    m_authService.verifyRuTrackerSession(
        rtSite,
        this,
        [this](std::expected<bool, QString> result) {
            setRuTrackerAuthBusy(false);
            if (!result.has_value()) {
                refreshRuTrackerStatus(tr("Session test error: %1").arg(result.error()), true);
                return;
            }
            if (*result) {
                refreshRuTrackerStatus(tr("Session verified: logged in to RuTracker."), false);
            } else {
                refreshRuTrackerStatus(tr("Session is not logged in or has expired."), true);
            }
        }
    );
}

void SettingsDialog::onRuTrackerClearSession() {
    const SiteConfig rtSite = currentRuTrackerConfig();
    const auto cleared = m_authService.clearSession(rtSite.id, rtSite.effectiveBaseUrl());
    if (!cleared.has_value()) {
        refreshRuTrackerStatus(tr("Failed to clear session: %1").arg(cleared.error()), true);
        return;
    }
    refreshRuTrackerStatus(tr("RuTracker session cleared."), false);
}

void SettingsDialog::onAddTorznab() {
    TorznabEditorDialog dialog(nullptr, this);
    if (dialog.exec() == QDialog::Accepted) {
        m_torznabSites.append(dialog.toSiteConfig());
        refreshTorznabTable();
    }
}

void SettingsDialog::onEditTorznab() {
    const int row = m_torznabTable->currentRow();
    if (row < 0 || row >= m_torznabSites.size()) {
        return;
    }

    TorznabEditorDialog dialog(&m_torznabSites.at(row), this);
    if (dialog.exec() == QDialog::Accepted) {
        m_torznabSites[row] = dialog.toSiteConfig();
        refreshTorznabTable();
    }
}

void SettingsDialog::onRemoveTorznab() {
    const int row = m_torznabTable->currentRow();
    if (row < 0 || row >= m_torznabSites.size()) {
        return;
    }

    m_torznabSites.removeAt(row);
    refreshTorznabTable();
}

void SettingsDialog::updateProxyFieldsEnabled() {
    const bool enabled = m_proxyEnabledCheck && m_proxyEnabledCheck->isChecked();
    m_proxyTypeCombo->setEnabled(enabled);
    m_proxyHostEdit->setEnabled(enabled);
    m_proxyPortSpin->setEnabled(enabled);
    m_proxyUserEdit->setEnabled(enabled);
    m_proxyPassEdit->setEnabled(enabled);
}

} // namespace btsearcher
