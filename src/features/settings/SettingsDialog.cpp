// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/SettingsDialog.h"

#include "features/providers/ISiteProvider.h"

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <memory>

namespace btsearcher {
namespace {

constexpr int kProxyModeGlobal = 0;
constexpr int kProxyModeProxy = 1;
constexpr int kProxyModeDirect = 2;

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

QWidget* makeSecretFieldRow(QLineEdit* edit, const QString& showLabel, const QString& hideLabel, QWidget* parent) {
    auto* container = new QWidget(parent);
    auto* layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    edit->setEchoMode(QLineEdit::Password);
    auto* toggleBtn = new QToolButton(container);
    toggleBtn->setCheckable(true);
    toggleBtn->setText(showLabel);
    toggleBtn->setAccessibleName(showLabel);
    toggleBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    const QIcon showIcon = themedIconOptional(QStringLiteral("view-visible"));
    const QIcon hideIcon = themedIconOptional(QStringLiteral("view-hidden"));
    if (!showIcon.isNull()) {
        toggleBtn->setIcon(showIcon);
    }
    QObject::connect(toggleBtn, &QToolButton::toggled, edit,
                     [edit, toggleBtn, showLabel, hideLabel, showIcon, hideIcon](bool checked) {
                         edit->setEchoMode(checked ? QLineEdit::Normal : QLineEdit::Password);
                         toggleBtn->setText(checked ? hideLabel : showLabel);
                         toggleBtn->setAccessibleName(checked ? hideLabel : showLabel);
                         const QIcon& icon = checked ? hideIcon : showIcon;
                         if (!icon.isNull()) {
                             toggleBtn->setIcon(icon);
                         }
                     });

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
    explicit TorznabEditorDialog(const SiteConfig* existing, QWidget* parent = nullptr) : QDialog(parent) {
        setWindowTitle(existing ? SettingsDialog::tr("Edit Torznab Indexer")
                                : SettingsDialog::tr("Add Torznab Indexer"));
        setModal(true);
        setMinimumWidth(480);

        auto* layout = new QVBoxLayout(this);
        auto* form = new QFormLayout();

        m_nameEdit = new QLineEdit(this);
        m_nameEdit->setPlaceholderText(SettingsDialog::tr("e.g. Jackett / Prowlarr"));
        m_nameEdit->setAccessibleName(SettingsDialog::tr("Indexer name"));

        m_urlEdit = new QLineEdit(this);
        m_urlEdit->setPlaceholderText(
            SettingsDialog::tr("http://127.0.0.1:9117/api/v2.0/indexers/all/results/torznab"));
        m_urlEdit->setAccessibleName(SettingsDialog::tr("Torznab base URL"));

        m_apiKeyEdit = new QLineEdit(this);
        m_apiKeyEdit->setPlaceholderText(SettingsDialog::tr("Torznab API key"));
        m_apiKeyEdit->setAccessibleName(SettingsDialog::tr("Torznab API key"));

        m_enabledCheck = new QCheckBox(SettingsDialog::tr("&Enable this indexer"), this);
        m_enabledCheck->setChecked(true);

        m_proxyCombo = new QComboBox(this);
        m_proxyCombo->setAccessibleName(SettingsDialog::tr("Indexer proxy mode"));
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

        auto* nameLabel = new QLabel(SettingsDialog::tr("&Name:"), this);
        nameLabel->setBuddy(m_nameEdit);
        auto* urlLabel = new QLabel(SettingsDialog::tr("Base &URL:"), this);
        urlLabel->setBuddy(m_urlEdit);
        auto* keyLabel = new QLabel(SettingsDialog::tr("API &Key:"), this);
        keyLabel->setBuddy(m_apiKeyEdit);
        auto* proxyLabel = new QLabel(SettingsDialog::tr("&Proxy:"), this);
        proxyLabel->setBuddy(m_proxyCombo);

        form->addRow(nameLabel, m_nameEdit);
        form->addRow(urlLabel, m_urlEdit);
        form->addRow(keyLabel,
                     makeSecretFieldRow(m_apiKeyEdit, SettingsDialog::tr("Show"), SettingsDialog::tr("Hide"), this));
        form->addRow(proxyLabel, m_proxyCombo);
        form->addRow(QString(), m_enabledCheck);
        layout->addLayout(form);

        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        m_okButton = buttons->button(QDialogButtonBox::Ok);
        layout->addWidget(buttons);

        setTabOrder(m_nameEdit, m_urlEdit);
        setTabOrder(m_urlEdit, m_apiKeyEdit);
        setTabOrder(m_apiKeyEdit, m_proxyCombo);
        setTabOrder(m_proxyCombo, m_enabledCheck);
        setTabOrder(m_enabledCheck, buttons);

        auto updateValid = [this]() {
            const bool valid = !m_nameEdit->text().trimmed().isEmpty() && !m_urlEdit->text().trimmed().isEmpty();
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
                      ? QStringLiteral("torznab_%1").arg(QUuid::createUuid().toString(QUuid::Id128).left(12))
                      : m_existingId;
        site.displayName = m_nameEdit->text().trimmed();
        site.baseUrl = m_urlEdit->text().trimmed();
        site.defaultBaseUrl = site.baseUrl;
        site.apiKey = m_apiKeyEdit->text().trimmed();
        site.enabled = m_enabledCheck->isChecked();
        site.requiresAuth = false;
        site.isNsfw = false;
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

SettingsDialog::SettingsDialog(SettingsService& settingsService, HttpClient& httpClient,
                               const ProviderRegistry* providerRegistry, QWidget* parent)
    : QDialog(parent), m_settingsService(settingsService), m_httpClient(httpClient),
      m_providerRegistry(providerRegistry) {
    setWindowTitle(tr("Settings"));
    setWindowIcon(themedIcon(QStringLiteral("configure"), QStyle::SP_FileDialogDetailedView, this));
    setAccessibleName(tr("Settings"));
    setModal(true);
    resize(960, 700);

    auto* rootLayout = new QVBoxLayout(this);

    m_tabs = new QTabWidget(this);
    m_tabs->setAccessibleName(tr("Settings sections"));
    m_tabs->addTab(buildSitesTab(), themedIconOptional(QStringLiteral("network-server")), tr("Search Sites"));
    m_tabs->addTab(buildMetadataTab(), themedIconOptional(QStringLiteral("document-properties")), tr("Metadata APIs"));
    m_tabs->addTab(buildNetworkTab(), themedIconOptional(QStringLiteral("preferences-system-network")),
                   tr("Network & Proxy"));
    m_tabs->addTab(buildAppearanceTab(), themedIconOptional(QStringLiteral("preferences-desktop-theme")),
                   tr("Appearance & General"));
    rootLayout->addWidget(m_tabs, 1);

    m_buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Apply | QDialogButtonBox::Cancel, this);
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

QWidget* SettingsDialog::buildSitesTab() {
    auto* scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);

    auto* container = new QWidget(scrollArea);
    auto* layout = new QVBoxLayout(container);

    // 1. Built-in sites table
    auto* sitesGroup = new QGroupBox(tr("Built-in Search Sites"), container);
    auto* sitesLayout = new QVBoxLayout(sitesGroup);

    auto* sitesTopRow = new QHBoxLayout();
    m_testAllSitesButton =
        new QPushButton(themedIcon(QStringLiteral("network-connect"), QStyle::SP_BrowserReload, this),
                        tr("Test All Enabled"), sitesGroup);
    m_testAllSitesButton->setAccessibleName(tr("Test connectivity for all enabled built-in sites"));
    sitesTopRow->addStretch();
    sitesTopRow->addWidget(m_testAllSitesButton);
    sitesLayout->addLayout(sitesTopRow);

    m_sitesTable = new QTableWidget(0, 6, sitesGroup);
    m_sitesTable->setAccessibleName(tr("Built-in search sites"));
    m_sitesTable->setHorizontalHeaderLabels({
        tr("Enabled"),
        tr("Site"),
        tr("Base URL / Mirror"),
        tr("Proxy"),
        tr("Status"),
        tr("Actions"),
    });
    m_sitesTable->verticalHeader()->setVisible(false);
    m_sitesTable->verticalHeader()->setDefaultSectionSize(38);
    m_sitesTable->setAlternatingRowColors(true);
    m_sitesTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_sitesTable->setMinimumHeight(320);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    sitesLayout->addWidget(m_sitesTable);
    layout->addWidget(sitesGroup);

    // 2. Torznab Indexers group
    auto* torznabGroup = new QGroupBox(tr("Torznab Indexers (Jackett / Prowlarr)"), container);
    auto* torznabLayout = new QVBoxLayout(torznabGroup);

    m_torznabTable = new QTableWidget(0, 4, torznabGroup);
    m_torznabTable->setAccessibleName(tr("Custom Torznab indexers"));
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
    m_torznabTable->setMinimumHeight(130);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    torznabLayout->addWidget(m_torznabTable);

    auto* torznabButtons = new QHBoxLayout();
    m_torznabAddButton = new QPushButton(themedIconOptional(QStringLiteral("list-add")), tr("&Add..."), torznabGroup);
    m_torznabEditButton =
        new QPushButton(themedIconOptional(QStringLiteral("document-edit")), tr("&Edit..."), torznabGroup);
    m_torznabRemoveButton =
        new QPushButton(themedIconOptional(QStringLiteral("list-remove")), tr("&Remove"), torznabGroup);
    torznabButtons->addWidget(m_torznabAddButton);
    torznabButtons->addWidget(m_torznabEditButton);
    torznabButtons->addWidget(m_torznabRemoveButton);
    torznabButtons->addStretch();
    torznabLayout->addLayout(torznabButtons);

    layout->addWidget(torznabGroup);
    layout->addStretch();

    connect(m_testAllSitesButton, &QPushButton::clicked, this, &SettingsDialog::testAllEnabledBuiltInSites);
    connect(m_torznabAddButton, &QPushButton::clicked, this, &SettingsDialog::onAddTorznab);
    connect(m_torznabEditButton, &QPushButton::clicked, this, &SettingsDialog::onEditTorznab);
    connect(m_torznabRemoveButton, &QPushButton::clicked, this, &SettingsDialog::onRemoveTorznab);
    connect(m_torznabTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) { onEditTorznab(); });

    scrollArea->setWidget(container);
    return scrollArea;
}

QWidget* SettingsDialog::buildMetadataTab() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);

    auto* noteLabel = new QLabel(
        tr("Keyless sources (IMDb Suggestion, Bangumi, AniList, VNDB, Open Library, Steam) work without an API key. "
           "Optional TMDb or OMDb keys add movie/TV posters, ratings, and synopses."),
        page);
    noteLabel->setWordWrap(true);
    layout->addWidget(noteLabel);

    auto* keysGroup = new QGroupBox(tr("API Credentials"), page);
    auto* form = new QFormLayout(keysGroup);

    m_tmdbKeyEdit = new QLineEdit(keysGroup);
    m_tmdbKeyEdit->setPlaceholderText(tr("TMDb v3 API key or v4 Bearer token"));
    m_tmdbKeyEdit->setAccessibleName(tr("TMDb API key or Bearer token"));

    m_omdbKeyEdit = new QLineEdit(keysGroup);
    m_omdbKeyEdit->setPlaceholderText(tr("OMDb API key"));
    m_omdbKeyEdit->setAccessibleName(tr("OMDb API key"));

    auto* tmdbLabel = new QLabel(tr("&TMDb API Key / Bearer Token:"), keysGroup);
    tmdbLabel->setBuddy(m_tmdbKeyEdit);
    auto* omdbLabel = new QLabel(tr("&OMDb API Key:"), keysGroup);
    omdbLabel->setBuddy(m_omdbKeyEdit);

    form->addRow(tmdbLabel, makeSecretFieldRow(m_tmdbKeyEdit, tr("Show"), tr("Hide"), keysGroup));
    form->addRow(omdbLabel, makeSecretFieldRow(m_omdbKeyEdit, tr("Show"), tr("Hide"), keysGroup));
    layout->addWidget(keysGroup);

    auto* cacheGroup = new QGroupBox(tr("Metadata Cache"), page);
    auto* cacheLayout = new QHBoxLayout(cacheGroup);
    m_clearCacheButton = new QPushButton(themedIcon(QStringLiteral("edit-clear-all"), QStyle::SP_TrashIcon, this),
                                         tr("&Clear Metadata Cache"), cacheGroup);
    m_cacheFeedbackLabel = new QLabel(cacheGroup);
    cacheLayout->addWidget(m_clearCacheButton);
    cacheLayout->addWidget(m_cacheFeedbackLabel, 1);
    layout->addWidget(cacheGroup);

    connect(m_clearCacheButton, &QPushButton::clicked, this, [this]() {
        emit clearMetadataCacheRequested();
        if (m_cacheFeedbackLabel) {
            m_cacheFeedbackLabel->setText(tr("Metadata cache cleared."));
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

    m_proxyEnabledCheck = new QCheckBox(tr("&Enable Global Proxy"), proxyGroup);
    proxyLayout->addWidget(m_proxyEnabledCheck);

    auto* systemProxyHintLabel =
        new QLabel(tr("When disabled, system and environment proxy settings are used automatically."), proxyGroup);
    systemProxyHintLabel->setWordWrap(true);
    systemProxyHintLabel->setStyleSheet(QStringLiteral("color: palette(placeholder-text);"));
    proxyLayout->addWidget(systemProxyHintLabel);

    auto* form = new QFormLayout();
    m_proxyTypeCombo = new QComboBox(proxyGroup);
    m_proxyTypeCombo->setAccessibleName(tr("Proxy type"));
    m_proxyTypeCombo->addItem(tr("HTTP"), static_cast<int>(ProxyType::Http));
    m_proxyTypeCombo->addItem(tr("SOCKS5"), static_cast<int>(ProxyType::Socks5));

    m_proxyHostEdit = new QLineEdit(proxyGroup);
    m_proxyHostEdit->setPlaceholderText(tr("127.0.0.1"));
    m_proxyHostEdit->setAccessibleName(tr("Proxy host"));

    m_proxyPortSpin = new QSpinBox(proxyGroup);
    m_proxyPortSpin->setRange(0, 65535);
    m_proxyPortSpin->setValue(7890);
    m_proxyPortSpin->setAccessibleName(tr("Proxy port"));

    m_proxyUserEdit = new QLineEdit(proxyGroup);
    m_proxyUserEdit->setPlaceholderText(tr("Optional"));
    m_proxyUserEdit->setAccessibleName(tr("Proxy username"));

    m_proxyPassEdit = new QLineEdit(proxyGroup);
    m_proxyPassEdit->setPlaceholderText(tr("Optional"));
    m_proxyPassEdit->setAccessibleName(tr("Proxy password"));

    auto* typeLabel = new QLabel(tr("Proxy &Type:"), proxyGroup);
    typeLabel->setBuddy(m_proxyTypeCombo);
    auto* hostLabel = new QLabel(tr("&Host:"), proxyGroup);
    hostLabel->setBuddy(m_proxyHostEdit);
    auto* portLabel = new QLabel(tr("&Port:"), proxyGroup);
    portLabel->setBuddy(m_proxyPortSpin);
    auto* userLabel = new QLabel(tr("&Username:"), proxyGroup);
    userLabel->setBuddy(m_proxyUserEdit);
    auto* passLabel = new QLabel(tr("Pass&word:"), proxyGroup);
    passLabel->setBuddy(m_proxyPassEdit);

    form->addRow(typeLabel, m_proxyTypeCombo);
    form->addRow(hostLabel, m_proxyHostEdit);
    form->addRow(portLabel, m_proxyPortSpin);
    form->addRow(userLabel, m_proxyUserEdit);
    form->addRow(passLabel, makeSecretFieldRow(m_proxyPassEdit, tr("Show"), tr("Hide"), proxyGroup));
    proxyLayout->addLayout(form);
    layout->addWidget(proxyGroup);

    auto* connGroup = new QGroupBox(tr("Connection"), page);
    auto* connForm = new QFormLayout(connGroup);
    m_timeoutSecondsSpin = new QSpinBox(connGroup);
    m_timeoutSecondsSpin->setRange(3, 120);
    m_timeoutSecondsSpin->setSuffix(tr(" s"));
    m_timeoutSecondsSpin->setValue(15);
    m_timeoutSecondsSpin->setAccessibleName(tr("Request timeout in seconds"));
    auto* timeoutLabel = new QLabel(tr("Request Time&out:"), connGroup);
    timeoutLabel->setBuddy(m_timeoutSecondsSpin);
    connForm->addRow(timeoutLabel, m_timeoutSecondsSpin);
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
    m_languageCombo->setAccessibleName(tr("Interface language"));
    m_languageCombo->addItem(tr("\u7b80\u4f53\u4e2d\u6587 (zh_CN)"), QStringLiteral("zh_CN"));
    m_languageCombo->addItem(tr("English (en_US)"), QStringLiteral("en_US"));

    m_themeCombo = new QComboBox(generalGroup);
    m_themeCombo->setAccessibleName(tr("Color theme"));
    m_themeCombo->addItem(tr("System"), QStringLiteral("system"));
    m_themeCombo->addItem(tr("Light"), QStringLiteral("light"));
    m_themeCombo->addItem(tr("Dark"), QStringLiteral("dark"));

    m_maxResultsSpin = new QSpinBox(generalGroup);
    m_maxResultsSpin->setRange(10, 200);
    m_maxResultsSpin->setValue(50);
    m_maxResultsSpin->setAccessibleName(tr("Maximum results per provider"));

    auto* langLabel = new QLabel(tr("&Language:"), generalGroup);
    langLabel->setBuddy(m_languageCombo);
    auto* themeLabel = new QLabel(tr("&Theme:"), generalGroup);
    themeLabel->setBuddy(m_themeCombo);
    auto* maxLabel = new QLabel(tr("&Max Results per Provider:"), generalGroup);
    maxLabel->setBuddy(m_maxResultsSpin);

    form->addRow(langLabel, m_languageCombo);
    form->addRow(themeLabel, m_themeCombo);
    form->addRow(maxLabel, m_maxResultsSpin);
    layout->addWidget(generalGroup);

    auto* maintenanceGroup = new QGroupBox(tr("Privacy & Maintenance"), page);
    auto* maintenanceLayout = new QVBoxLayout(maintenanceGroup);
    auto* btnRow = new QHBoxLayout();

    m_resetDisclaimerButton =
        new QPushButton(themedIcon(QStringLiteral("edit-undo"), QStyle::SP_DialogResetButton, this),
                        tr("&Reset Legal Disclaimer"), maintenanceGroup);
    m_clearHistoryButton = new QPushButton(themedIcon(QStringLiteral("edit-clear-history"), QStyle::SP_TrashIcon, this),
                                           tr("Clear Search &History"), maintenanceGroup);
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
            m_maintenanceFeedbackLabel->setText(tr("Legal disclaimer reset."));
        }
    });
    connect(m_clearHistoryButton, &QPushButton::clicked, this, [this]() {
        emit clearHistoryRequested();
        if (m_maintenanceFeedbackLabel) {
            m_maintenanceFeedbackLabel->setText(tr("Search history cleared."));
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
        enableCheck->setAccessibleName(tr("Enable %1").arg(site.displayName));
        enableLayout->addWidget(enableCheck);
        m_sitesTable->setCellWidget(row, 0, enableWidget);

        const QString label = site.isNsfw ? tr("%1 [NSFW]").arg(site.displayName) : site.displayName;
        auto* nameItem = new QTableWidgetItem(label);
        nameItem->setFlags(nameItem->flags() & ~Qt::ItemIsEditable);
        nameItem->setData(Qt::UserRole, site.id);
        m_sitesTable->setItem(row, 1, nameItem);

        auto* urlContainer = new QWidget(m_sitesTable);
        auto* urlLayout = new QHBoxLayout(urlContainer);
        urlLayout->setContentsMargins(4, 3, 4, 3);
        auto* urlEdit = new QLineEdit(site.effectiveBaseUrl(), urlContainer);
        urlEdit->setPlaceholderText(site.defaultBaseUrl);
        urlEdit->setAccessibleName(tr("%1 base URL").arg(site.displayName));
        urlLayout->addWidget(urlEdit);
        m_sitesTable->setCellWidget(row, 2, urlContainer);

        auto* proxyContainer = new QWidget(m_sitesTable);
        auto* proxyLayout = new QHBoxLayout(proxyContainer);
        proxyLayout->setContentsMargins(4, 3, 4, 3);
        auto* proxyCombo = new QComboBox(proxyContainer);
        proxyCombo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        proxyCombo->setAccessibleName(tr("%1 proxy mode").arg(site.displayName));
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

        auto* statusItem = new QTableWidgetItem(QStringLiteral("\u2014"));
        statusItem->setFlags(statusItem->flags() & ~Qt::ItemIsEditable);
        statusItem->setTextAlignment(Qt::AlignCenter);
        m_sitesTable->setItem(row, 4, statusItem);

        auto* actionContainer = new QWidget(m_sitesTable);
        auto* actionLayout = new QHBoxLayout(actionContainer);
        actionLayout->setContentsMargins(4, 3, 4, 3);
        actionLayout->setSpacing(4);

        auto* testBtn = new QPushButton(tr("Test"), actionContainer);
        testBtn->setAccessibleName(tr("Test connectivity for %1").arg(site.displayName));
        connect(testBtn, &QPushButton::clicked, this, [this, row]() { testBuiltInSiteRow(row); });

        auto* resetBtn = new QPushButton(themedIcon(QStringLiteral("edit-undo"), QStyle::SP_BrowserReload, this),
                                         tr("Reset"), actionContainer);
        resetBtn->setAccessibleName(tr("Reset URL for %1").arg(site.displayName));
        const QString defaultUrl = site.defaultBaseUrl;
        connect(resetBtn, &QPushButton::clicked, urlEdit, [urlEdit, defaultUrl]() { urlEdit->setText(defaultUrl); });

        actionLayout->addWidget(testBtn);
        actionLayout->addWidget(resetBtn);
        m_sitesTable->setCellWidget(row, 5, actionContainer);

        rowHeight = std::max({
            rowHeight,
            urlEdit->sizeHint().height() + 8,
            proxyCombo->sizeHint().height() + 8,
            testBtn->sizeHint().height() + 8,
            resetBtn->sizeHint().height() + 8,
        });
    }

    m_sitesTable->verticalHeader()->setDefaultSectionSize(rowHeight);
    m_sitesTable->verticalHeader()->setMinimumSectionSize(rowHeight);
    m_sitesTable->resizeRowsToContents();

    const int headerHeight = m_sitesTable->horizontalHeader()->sizeHint().height();
    const int visibleRows = std::clamp(static_cast<int>(sites.size()), 4, 9);
    m_sitesTable->setMinimumHeight(headerHeight + rowHeight * visibleRows + 12);
}

SiteConfig SettingsDialog::siteConfigForRow(int row) const {
    if (row < 0 || row >= m_builtInSites.size()) {
        return {};
    }
    SiteConfig site = m_builtInSites.at(row);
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
    return site;
}

void SettingsDialog::testBuiltInSiteRow(int row) {
    if (row < 0 || row >= m_builtInSites.size() || row >= m_sitesTable->rowCount()) {
        return;
    }

    const SiteConfig site = siteConfigForRow(row);
    QUrl targetUrl(site.effectiveBaseUrl());
    if (m_providerRegistry != nullptr) {
        if (const auto provider = m_providerRegistry->findById(site.id); provider != nullptr) {
            const QUrl checkUrl = provider->connectivityCheckUrl(site);
            if (checkUrl.isValid() && !checkUrl.isEmpty()) {
                targetUrl = checkUrl;
            }
        }
    }

    QTableWidgetItem* statusItem = m_sitesTable->item(row, 4);
    if (statusItem == nullptr) {
        statusItem = new QTableWidgetItem();
        statusItem->setFlags(statusItem->flags() & ~Qt::ItemIsEditable);
        statusItem->setTextAlignment(Qt::AlignCenter);
        m_sitesTable->setItem(row, 4, statusItem);
    }

    if (!targetUrl.isValid() || targetUrl.scheme().isEmpty()) {
        statusItem->setText(tr("Invalid URL"));
        statusItem->setToolTip(site.effectiveBaseUrl());
        return;
    }

    statusItem->setText(tr("Testing..."));
    statusItem->setToolTip(targetUrl.toString());
    statusItem->setForeground(palette().brush(QPalette::PlaceholderText));

    RequestOptions opts;
    opts.timeoutMs = std::clamp(m_timeoutSecondsSpin->value() * 1000, 3000, 120000);
    opts.proxyOverride = site.proxyOverrideOption();
    for (auto it = site.customHeaders.cbegin(); it != site.customHeaders.cend(); ++it) {
        opts.headers.insert(it.key().toUtf8(), it.value().toUtf8());
    }

    auto timer = std::make_shared<QElapsedTimer>();
    timer->start();
    const QPointer<SettingsDialog> guard(this);
    const QString siteId = site.id;

    m_httpClient.get(
        targetUrl, opts, this, [guard, row, siteId, timer, targetUrl](std::expected<HttpResponse, QString> response) {
            if (guard.isNull() || row >= guard->m_sitesTable->rowCount()) {
                return;
            }
            QTableWidgetItem* nameItem = guard->m_sitesTable->item(row, 1);
            if (nameItem == nullptr || nameItem->data(Qt::UserRole).toString() != siteId) {
                return;
            }
            QTableWidgetItem* cell = guard->m_sitesTable->item(row, 4);
            if (cell == nullptr) {
                return;
            }

            const qint64 ms = timer->elapsed();
            const bool dark = guard->palette().color(QPalette::Window).lightness() < 128;
            const QColor okColor = dark ? QColor(QStringLiteral("#4ade80")) : QColor(QStringLiteral("#15803d"));
            const QColor errColor = dark ? QColor(QStringLiteral("#f87171")) : QColor(QStringLiteral("#b91c1c"));

            if (!response.has_value()) {
                cell->setText(tr("Error"));
                cell->setToolTip(response.error());
                cell->setForeground(errColor);
                return;
            }

            if (response->isCloudflareOrBlocked) {
                cell->setText(tr("Blocked (HTTP %1)").arg(response->statusCode));
                cell->setToolTip(tr("Anti-bot / Cloudflare challenge at %1").arg(targetUrl.toString()));
                cell->setForeground(errColor);
                return;
            }

            if (response->isSuccess()) {
                cell->setText(tr("OK (%1 ms)").arg(ms));
                cell->setToolTip(tr("HTTP %1 — %2").arg(response->statusCode).arg(targetUrl.toString()));
                cell->setForeground(okColor);
            } else {
                cell->setText(tr("HTTP %1").arg(response->statusCode));
                cell->setToolTip(!response->errorString.isEmpty() ? response->errorString : targetUrl.toString());
                cell->setForeground(errColor);
            }
        });
}

void SettingsDialog::testAllEnabledBuiltInSites() {
    for (int row = 0; row < m_builtInSites.size() && row < m_sitesTable->rowCount(); ++row) {
        if (siteConfigForRow(row).enabled) {
            testBuiltInSiteRow(row);
        }
    }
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

        const QString maskedKey =
            site.apiKey.isEmpty() ? tr("(none)") : QStringLiteral("\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022");
        m_torznabTable->setItem(row, 3, new QTableWidgetItem(maskedKey));
    }

    m_torznabTable->resizeRowsToContents();
}

AppSettings SettingsDialog::collectSettingsFromUi() const {
    AppSettings settings = m_settingsService.current();

    QList<SiteConfig> updatedBuiltIns;
    updatedBuiltIns.reserve(m_builtInSites.size());
    for (int row = 0; row < m_builtInSites.size() && row < m_sitesTable->rowCount(); ++row) {
        updatedBuiltIns.append(siteConfigForRow(row));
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
    m_builtInSites = updated.sites;
    emit settingsApplied(updated);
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
