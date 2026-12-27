// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/SettingsDialog.h"

#include "features/providers/ISiteProvider.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QEvent>
#include <QFont>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPointer>
#include <QPushButton>
#include <QRectF>
#include <QSpinBox>
#include <QSplitter>
#include <QSplitterHandle>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <memory>

namespace btsearcher {
namespace {

constexpr int kProxyModeGlobal = 0;
constexpr int kProxyModeProxy = 1;
constexpr int kProxyModeDirect = 2;

QColor blendSplitterColors(const QColor& base, const QColor& tint, qreal alpha) {
    const qreal inv = 1.0 - alpha;
    return QColor::fromRgbF(static_cast<float>(base.redF() * inv + tint.redF() * alpha),
                            static_cast<float>(base.greenF() * inv + tint.greenF() * alpha),
                            static_cast<float>(base.blueF() * inv + tint.blueF() * alpha));
}

class SubtleSplitterHandle final : public QSplitterHandle {
public:
    SubtleSplitterHandle(Qt::Orientation orientation, QSplitter* parent) : QSplitterHandle(orientation, parent) {
        setAttribute(Qt::WA_Hover, true);
    }

protected:
    bool event(QEvent* ev) override {
        if (ev != nullptr) {
            if (ev->type() == QEvent::HoverEnter) {
                m_hovered = true;
                update();
            } else if (ev->type() == QEvent::HoverLeave) {
                m_hovered = false;
                update();
            }
        }
        return QSplitterHandle::event(ev);
    }

    void mousePressEvent(QMouseEvent* ev) override {
        if (ev != nullptr && ev->button() == Qt::LeftButton) {
            m_pressed = true;
            update();
        }
        QSplitterHandle::mousePressEvent(ev);
    }

    void mouseReleaseEvent(QMouseEvent* ev) override {
        if (m_pressed) {
            m_pressed = false;
            update();
        }
        QSplitterHandle::mouseReleaseEvent(ev);
    }

    void paintEvent(QPaintEvent* ev) override {
        Q_UNUSED(ev);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QPalette pal = palette();
        const QColor windowColor = pal.color(QPalette::Window);
        const bool isDark = windowColor.lightness() < 128;

        QColor pillColor;
        if (m_pressed) {
            pillColor = pal.color(QPalette::Highlight);
        } else if (m_hovered) {
            pillColor = blendSplitterColors(windowColor, pal.color(QPalette::Highlight), 0.72);
        } else {
            pillColor = blendSplitterColors(windowColor, pal.color(QPalette::Text), isDark ? 0.22 : 0.18);
        }

        const qreal thickness = m_pressed ? 4.0 : 3.0;
        qreal length = 28.0;
        if (m_pressed) {
            length = 56.0;
        } else if (m_hovered) {
            length = 44.0;
        }
        const QPointF center = QRectF(rect()).center();

        QRectF pillRect;
        if (orientation() == Qt::Horizontal) {
            pillRect = QRectF(center.x() - thickness / 2.0, center.y() - length / 2.0, thickness, length);
        } else {
            pillRect = QRectF(center.x() - length / 2.0, center.y() - thickness / 2.0, length, thickness);
        }

        painter.setPen(Qt::NoPen);
        painter.setBrush(pillColor);
        painter.drawRoundedRect(pillRect, thickness / 2.0, thickness / 2.0);
    }

private:
    bool m_hovered = false;
    bool m_pressed = false;
};

class SubtleSplitter final : public QSplitter {
public:
    explicit SubtleSplitter(Qt::Orientation orientation, QWidget* parent = nullptr) : QSplitter(orientation, parent) {
        setHandleWidth(10);
    }

protected:
    QSplitterHandle* createHandle() override { return new SubtleSplitterHandle(orientation(), this); }
};

constexpr int kMaxSpinWidth = 140;
constexpr int kMaxComboWidth = 220;
constexpr int kMaxLineEditWidth = 400;
constexpr int kMinLineEditWidth = 280;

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

QIcon secretToggleIcon(bool visible, const QWidget* widget) {
    const QString primary = visible ? QStringLiteral("view-hidden") : QStringLiteral("view-visible");
    const QString secondary = visible ? QStringLiteral("hint") : QStringLiteral("visibility");
    QIcon icon = QIcon::fromTheme(primary);
    if (icon.isNull()) {
        icon = QIcon::fromTheme(secondary);
    }
    if (icon.isNull() && widget != nullptr && widget->style() != nullptr) {
        icon = widget->style()->standardIcon(QStyle::SP_FileDialogContentsView);
    }
    return icon;
}

QColor resolveMutedTextColor(const QPalette& pal) {
    const QColor window = pal.color(QPalette::Window);
    const QColor placeholder = pal.color(QPalette::PlaceholderText);
    if (placeholder.isValid() && std::abs(placeholder.lightness() - window.lightness()) >= 35) {
        return placeholder;
    }
    const QColor text = pal.color(QPalette::WindowText);
    return QColor::fromRgbF(static_cast<float>(text.redF() * 0.55 + window.redF() * 0.45),
                            static_cast<float>(text.greenF() * 0.55 + window.greenF() * 0.45),
                            static_cast<float>(text.blueF() * 0.55 + window.blueF() * 0.45));
}

void applyMutedPalette(QLabel* label) {
    if (label == nullptr) {
        return;
    }
    const QPalette appPal = QApplication::palette();
    QPalette pal = label->palette();
    const QColor muted = resolveMutedTextColor(appPal);
    pal.setColor(QPalette::Active, QPalette::WindowText, muted);
    pal.setColor(QPalette::Inactive, QPalette::WindowText, muted);
    pal.setColor(QPalette::Disabled, QPalette::WindowText, appPal.color(QPalette::Disabled, QPalette::WindowText));
    label->setPalette(pal);
}

QLabel* makeSectionHeading(const QString& title, QWidget* parent) {
    auto* label = new QLabel(title, parent);
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}

QFrame* makeSectionDivider(QWidget* parent) {
    auto* line = new QFrame(parent);
    line->setFrameShape(QFrame::HLine);
    line->setFrameShadow(QFrame::Sunken);
    return line;
}

QAction* addSecretToggleAction(QLineEdit* edit, const QString& showTip, const QString& hideTip) {
    edit->setEchoMode(QLineEdit::Password);
    QAction* action = edit->addAction(secretToggleIcon(false, edit), QLineEdit::TrailingPosition);
    action->setCheckable(true);
    action->setToolTip(showTip);
    action->setText(showTip);
    QObject::connect(action, &QAction::toggled, edit, [edit, action, showTip, hideTip](bool checked) {
        edit->setEchoMode(checked ? QLineEdit::Normal : QLineEdit::Password);
        action->setIcon(secretToggleIcon(checked, edit));
        action->setToolTip(checked ? hideTip : showTip);
        action->setText(checked ? hideTip : showTip);
    });
    return action;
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
        layout->setContentsMargins(12, 12, 12, 12);
        layout->setSpacing(10);

        auto* form = new QFormLayout();
        form->setSpacing(8);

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
        addSecretToggleAction(m_apiKeyEdit, SettingsDialog::tr("Show"), SettingsDialog::tr("Hide"));

        m_enabledCheck = new QCheckBox(SettingsDialog::tr("&Enable this indexer"), this);
        m_enabledCheck->setChecked(true);

        m_proxyCombo = new QComboBox(this);
        m_proxyCombo->setMaximumWidth(kMaxComboWidth);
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
        form->addRow(keyLabel, m_apiKeyEdit);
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
    setMinimumSize(740, 520);
    resize(840, 600);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(10, 10, 10, 10);
    rootLayout->setSpacing(10);

    m_tabs = new QTabWidget(this);
    m_tabs->setDocumentMode(true);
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
    updateThemeAssets();
}

void SettingsDialog::changeEvent(QEvent* event) {
    if (event != nullptr) {
        switch (event->type()) {
        case QEvent::PaletteChange:
        case QEvent::ApplicationPaletteChange:
        case QEvent::StyleChange:
        case QEvent::ThemeChange:
            updateThemeAssets();
            break;
        default:
            break;
        }
    }
    QDialog::changeEvent(event);
}

QWidget* SettingsDialog::buildSitesTab() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(4, 10, 4, 4);
    layout->setSpacing(6);

    auto* splitter = new SubtleSplitter(Qt::Vertical, page);
    splitter->setChildrenCollapsible(false);

    // Top pane: Built-in Search Sites
    auto* builtInPane = new QWidget(splitter);
    auto* builtInLayout = new QVBoxLayout(builtInPane);
    builtInLayout->setContentsMargins(0, 0, 0, 0);
    builtInLayout->setSpacing(6);

    auto* sitesHeaderRow = new QHBoxLayout();
    sitesHeaderRow->setContentsMargins(0, 0, 0, 0);
    sitesHeaderRow->setSpacing(6);
    sitesHeaderRow->addWidget(makeSectionHeading(tr("Built-in Search Sites"), builtInPane));
    sitesHeaderRow->addStretch(1);

    m_siteFilterEdit = new QLineEdit(builtInPane);
    m_siteFilterEdit->setClearButtonEnabled(true);
    m_siteFilterEdit->setPlaceholderText(tr("Filter sites..."));
    m_siteFilterEdit->setAccessibleName(tr("Filter built-in sites"));
    m_siteFilterEdit->setMinimumWidth(160);
    m_siteFilterEdit->setMaximumWidth(220);
    m_siteFilterIconAction = m_siteFilterEdit->addAction(
        themedIcon(QStringLiteral("edit-find"), QStyle::SP_FileDialogContentsView, this), QLineEdit::LeadingPosition);
    sitesHeaderRow->addWidget(m_siteFilterEdit);

    m_testAllSitesButton = new QToolButton(builtInPane);
    m_testAllSitesButton->setAutoRaise(true);
    m_testAllSitesButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_testAllSitesButton->setIcon(themedIcon(QStringLiteral("network-connect"), QStyle::SP_BrowserReload, this));
    m_testAllSitesButton->setText(tr("Test All Enabled"));
    m_testAllSitesButton->setAccessibleName(tr("Test connectivity for all enabled built-in sites"));
    sitesHeaderRow->addWidget(m_testAllSitesButton);
    builtInLayout->addLayout(sitesHeaderRow);

    m_sitesTable = new QTableWidget(0, 6, builtInPane);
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
    m_sitesTable->verticalHeader()->setDefaultSectionSize(36);
    m_sitesTable->setAlternatingRowColors(true);
    m_sitesTable->setShowGrid(false);
    m_sitesTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_sitesTable->setMinimumHeight(180);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    builtInLayout->addWidget(m_sitesTable, 1);

    // Bottom pane: Torznab Indexers
    auto* torznabPane = new QWidget(splitter);
    auto* torznabLayout = new QVBoxLayout(torznabPane);
    torznabLayout->setContentsMargins(0, 6, 0, 0);
    torznabLayout->setSpacing(6);

    auto* torznabHeaderRow = new QHBoxLayout();
    torznabHeaderRow->setContentsMargins(0, 0, 0, 0);
    torznabHeaderRow->setSpacing(4);
    torznabHeaderRow->addWidget(makeSectionHeading(tr("Torznab Indexers (Jackett / Prowlarr)"), torznabPane));
    torznabHeaderRow->addStretch(1);

    m_torznabAddButton = new QToolButton(torznabPane);
    m_torznabAddButton->setAutoRaise(true);
    m_torznabAddButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_torznabAddButton->setIcon(themedIconOptional(QStringLiteral("list-add")));
    m_torznabAddButton->setText(tr("&Add..."));

    m_torznabEditButton = new QToolButton(torznabPane);
    m_torznabEditButton->setAutoRaise(true);
    m_torznabEditButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_torznabEditButton->setIcon(themedIconOptional(QStringLiteral("document-edit")));
    m_torznabEditButton->setText(tr("&Edit..."));

    m_torznabRemoveButton = new QToolButton(torznabPane);
    m_torznabRemoveButton->setAutoRaise(true);
    m_torznabRemoveButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_torznabRemoveButton->setIcon(themedIconOptional(QStringLiteral("list-remove")));
    m_torznabRemoveButton->setText(tr("&Remove"));

    torznabHeaderRow->addWidget(m_torznabAddButton);
    torznabHeaderRow->addWidget(m_torznabEditButton);
    torznabHeaderRow->addWidget(m_torznabRemoveButton);
    torznabLayout->addLayout(torznabHeaderRow);

    m_torznabTable = new QTableWidget(0, 4, torznabPane);
    m_torznabTable->setAccessibleName(tr("Custom Torznab indexers"));
    m_torznabTable->setHorizontalHeaderLabels({
        tr("Enabled"),
        tr("Name"),
        tr("Base URL"),
        tr("API Key"),
    });
    m_torznabTable->verticalHeader()->setVisible(false);
    m_torznabTable->verticalHeader()->setDefaultSectionSize(30);
    m_torznabTable->setAlternatingRowColors(true);
    m_torznabTable->setShowGrid(false);
    m_torznabTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_torznabTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_torznabTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_torznabTable->setMinimumHeight(90);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    torznabLayout->addWidget(m_torznabTable, 1);

    splitter->addWidget(builtInPane);
    splitter->addWidget(torznabPane);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({360, 140});
    layout->addWidget(splitter, 1);

    connect(m_siteFilterEdit, &QLineEdit::textChanged, this, &SettingsDialog::applySiteFilter);
    connect(m_testAllSitesButton, &QToolButton::clicked, this, &SettingsDialog::testAllEnabledBuiltInSites);
    connect(m_torznabAddButton, &QToolButton::clicked, this, &SettingsDialog::onAddTorznab);
    connect(m_torznabEditButton, &QToolButton::clicked, this, &SettingsDialog::onEditTorznab);
    connect(m_torznabRemoveButton, &QToolButton::clicked, this, &SettingsDialog::onRemoveTorznab);
    connect(m_torznabTable, &QTableWidget::cellDoubleClicked, this, [this](int, int) { onEditTorznab(); });
    connect(m_torznabTable, &QTableWidget::itemSelectionChanged, this, &SettingsDialog::updateTorznabActionStates);

    return page;
}

QWidget* SettingsDialog::buildMetadataTab() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(8, 12, 8, 8);
    layout->setSpacing(10);

    layout->addWidget(makeSectionHeading(tr("API Credentials"), page));

    auto* form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(8);

    m_tmdbKeyEdit = new QLineEdit(page);
    m_tmdbKeyEdit->setMinimumWidth(kMinLineEditWidth);
    m_tmdbKeyEdit->setMaximumWidth(kMaxLineEditWidth);
    m_tmdbKeyEdit->setPlaceholderText(tr("TMDb v3 API key or v4 Bearer token"));
    m_tmdbKeyEdit->setAccessibleName(tr("TMDb API key or Bearer token"));
    m_tmdbToggleAction = addSecretToggleAction(m_tmdbKeyEdit, tr("Show"), tr("Hide"));

    m_omdbKeyEdit = new QLineEdit(page);
    m_omdbKeyEdit->setMinimumWidth(kMinLineEditWidth);
    m_omdbKeyEdit->setMaximumWidth(kMaxLineEditWidth);
    m_omdbKeyEdit->setPlaceholderText(tr("OMDb API key"));
    m_omdbKeyEdit->setAccessibleName(tr("OMDb API key"));
    m_omdbToggleAction = addSecretToggleAction(m_omdbKeyEdit, tr("Show"), tr("Hide"));

    auto* tmdbLabel = new QLabel(tr("&TMDb API Key / Bearer Token:"), page);
    tmdbLabel->setBuddy(m_tmdbKeyEdit);
    auto* omdbLabel = new QLabel(tr("&OMDb API Key:"), page);
    omdbLabel->setBuddy(m_omdbKeyEdit);

    form->addRow(tmdbLabel, m_tmdbKeyEdit);
    form->addRow(omdbLabel, m_omdbKeyEdit);
    layout->addLayout(form);

    layout->addSpacing(4);
    layout->addWidget(makeSectionDivider(page));
    layout->addWidget(makeSectionHeading(tr("Metadata Cache"), page));

    auto* cacheLayout = new QHBoxLayout();
    cacheLayout->setContentsMargins(0, 0, 0, 0);
    cacheLayout->setSpacing(10);
    m_clearCacheButton = new QPushButton(themedIcon(QStringLiteral("edit-clear-all"), QStyle::SP_TrashIcon, this),
                                         tr("&Clear Metadata Cache"), page);
    m_cacheFeedbackLabel = new QLabel(page);
    cacheLayout->addWidget(m_clearCacheButton);
    cacheLayout->addWidget(m_cacheFeedbackLabel, 1);
    layout->addLayout(cacheLayout);

    connect(m_clearCacheButton, &QPushButton::clicked, this, [this]() {
        emit clearMetadataCacheRequested();
        if (m_cacheFeedbackLabel) {
            m_cacheFeedbackLabel->setText(tr("Metadata cache cleared."));
        }
    });

    layout->addStretch(1);
    return page;
}

QWidget* SettingsDialog::buildNetworkTab() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(8, 12, 8, 8);
    layout->setSpacing(10);

    layout->addWidget(makeSectionHeading(tr("Global Proxy"), page));

    m_proxyEnabledCheck = new QCheckBox(tr("&Enable custom global proxy (uses system proxy when off)"), page);
    layout->addWidget(m_proxyEnabledCheck);

    auto* form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(8);

    m_proxyTypeCombo = new QComboBox(page);
    m_proxyTypeCombo->setMaximumWidth(kMaxComboWidth);
    m_proxyTypeCombo->setAccessibleName(tr("Proxy type"));
    m_proxyTypeCombo->addItem(tr("HTTP"), static_cast<int>(ProxyType::Http));
    m_proxyTypeCombo->addItem(tr("SOCKS5"), static_cast<int>(ProxyType::Socks5));

    m_proxyHostEdit = new QLineEdit(page);
    m_proxyHostEdit->setMinimumWidth(kMinLineEditWidth);
    m_proxyHostEdit->setMaximumWidth(kMaxLineEditWidth);
    m_proxyHostEdit->setPlaceholderText(tr("127.0.0.1"));
    m_proxyHostEdit->setAccessibleName(tr("Proxy host"));

    m_proxyPortSpin = new QSpinBox(page);
    m_proxyPortSpin->setMaximumWidth(kMaxSpinWidth);
    m_proxyPortSpin->setRange(0, 65535);
    m_proxyPortSpin->setValue(7890);
    m_proxyPortSpin->setAccessibleName(tr("Proxy port"));

    m_proxyUserEdit = new QLineEdit(page);
    m_proxyUserEdit->setMinimumWidth(kMinLineEditWidth);
    m_proxyUserEdit->setMaximumWidth(kMaxLineEditWidth);
    m_proxyUserEdit->setPlaceholderText(tr("Optional"));
    m_proxyUserEdit->setAccessibleName(tr("Proxy username"));

    m_proxyPassEdit = new QLineEdit(page);
    m_proxyPassEdit->setMinimumWidth(kMinLineEditWidth);
    m_proxyPassEdit->setMaximumWidth(kMaxLineEditWidth);
    m_proxyPassEdit->setPlaceholderText(tr("Optional"));
    m_proxyPassEdit->setAccessibleName(tr("Proxy password"));
    m_proxyPassToggleAction = addSecretToggleAction(m_proxyPassEdit, tr("Show"), tr("Hide"));

    auto* typeLabel = new QLabel(tr("Proxy &Type:"), page);
    typeLabel->setBuddy(m_proxyTypeCombo);
    auto* hostLabel = new QLabel(tr("&Host:"), page);
    hostLabel->setBuddy(m_proxyHostEdit);
    auto* portLabel = new QLabel(tr("&Port:"), page);
    portLabel->setBuddy(m_proxyPortSpin);
    auto* userLabel = new QLabel(tr("&Username:"), page);
    userLabel->setBuddy(m_proxyUserEdit);
    auto* passLabel = new QLabel(tr("Pass&word:"), page);
    passLabel->setBuddy(m_proxyPassEdit);

    form->addRow(typeLabel, m_proxyTypeCombo);
    form->addRow(hostLabel, m_proxyHostEdit);
    form->addRow(portLabel, m_proxyPortSpin);
    form->addRow(userLabel, m_proxyUserEdit);
    form->addRow(passLabel, m_proxyPassEdit);
    layout->addLayout(form);

    layout->addSpacing(4);
    layout->addWidget(makeSectionDivider(page));
    layout->addWidget(makeSectionHeading(tr("Connection"), page));

    auto* connForm = new QFormLayout();
    connForm->setContentsMargins(0, 0, 0, 0);
    connForm->setSpacing(8);
    m_timeoutSecondsSpin = new QSpinBox(page);
    m_timeoutSecondsSpin->setMaximumWidth(kMaxSpinWidth);
    m_timeoutSecondsSpin->setRange(3, 120);
    m_timeoutSecondsSpin->setSuffix(tr(" s"));
    m_timeoutSecondsSpin->setValue(15);
    m_timeoutSecondsSpin->setAccessibleName(tr("Request timeout in seconds"));
    auto* timeoutLabel = new QLabel(tr("Request Time&out:"), page);
    timeoutLabel->setBuddy(m_timeoutSecondsSpin);
    connForm->addRow(timeoutLabel, m_timeoutSecondsSpin);
    layout->addLayout(connForm);

    connect(m_proxyEnabledCheck, &QCheckBox::toggled, this, &SettingsDialog::updateProxyFieldsEnabled);

    layout->addStretch(1);
    return page;
}

QWidget* SettingsDialog::buildAppearanceTab() {
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(8, 12, 8, 8);
    layout->setSpacing(10);

    layout->addWidget(makeSectionHeading(tr("Interface & Search"), page));

    auto* form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(8);

    m_languageCombo = new QComboBox(page);
    m_languageCombo->setMaximumWidth(kMaxComboWidth);
    m_languageCombo->setAccessibleName(tr("Interface language"));
    m_languageCombo->addItem(tr("\u7b80\u4f53\u4e2d\u6587 (zh_CN)"), QStringLiteral("zh_CN"));
    m_languageCombo->addItem(tr("English (en_US)"), QStringLiteral("en_US"));

    m_themeCombo = new QComboBox(page);
    m_themeCombo->setMaximumWidth(kMaxComboWidth);
    m_themeCombo->setAccessibleName(tr("Color theme"));
    m_themeCombo->addItem(tr("System"), QStringLiteral("system"));
    m_themeCombo->addItem(tr("Light"), QStringLiteral("light"));
    m_themeCombo->addItem(tr("Dark"), QStringLiteral("dark"));

    m_maxResultsSpin = new QSpinBox(page);
    m_maxResultsSpin->setMaximumWidth(kMaxSpinWidth);
    m_maxResultsSpin->setRange(10, 200);
    m_maxResultsSpin->setValue(50);
    m_maxResultsSpin->setAccessibleName(tr("Maximum results per provider"));

    auto* langLabel = new QLabel(tr("&Language:"), page);
    langLabel->setBuddy(m_languageCombo);
    auto* themeLabel = new QLabel(tr("&Theme:"), page);
    themeLabel->setBuddy(m_themeCombo);
    auto* maxLabel = new QLabel(tr("&Max Results per Provider:"), page);
    maxLabel->setBuddy(m_maxResultsSpin);

    form->addRow(langLabel, m_languageCombo);
    form->addRow(themeLabel, m_themeCombo);
    form->addRow(maxLabel, m_maxResultsSpin);
    layout->addLayout(form);

    layout->addSpacing(4);
    layout->addWidget(makeSectionDivider(page));
    layout->addWidget(makeSectionHeading(tr("Privacy & Maintenance"), page));

    auto* btnRow = new QHBoxLayout();
    btnRow->setContentsMargins(0, 0, 0, 0);
    btnRow->setSpacing(8);

    m_resetDisclaimerButton =
        new QPushButton(themedIcon(QStringLiteral("edit-undo"), QStyle::SP_DialogResetButton, this),
                        tr("&Reset Legal Disclaimer"), page);
    m_clearHistoryButton = new QPushButton(themedIcon(QStringLiteral("edit-clear-history"), QStyle::SP_TrashIcon, this),
                                           tr("Clear Search &History"), page);
    btnRow->addWidget(m_resetDisclaimerButton);
    btnRow->addWidget(m_clearHistoryButton);
    btnRow->addStretch(1);
    layout->addLayout(btnRow);

    m_maintenanceFeedbackLabel = new QLabel(page);
    layout->addWidget(m_maintenanceFeedbackLabel);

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

    layout->addStretch(1);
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
        actionLayout->setSpacing(2);

        auto* testBtn = new QToolButton(actionContainer);
        testBtn->setAutoRaise(true);
        testBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);
        testBtn->setText(tr("Test"));
        testBtn->setToolTip(tr("Test connectivity for %1").arg(site.displayName));
        testBtn->setAccessibleName(tr("Test connectivity for %1").arg(site.displayName));
        connect(testBtn, &QToolButton::clicked, this, [this, row]() { testBuiltInSiteRow(row); });

        auto* resetBtn = new QToolButton(actionContainer);
        resetBtn->setObjectName(QStringLiteral("siteResetButton"));
        resetBtn->setAutoRaise(true);
        resetBtn->setToolButtonStyle(Qt::ToolButtonIconOnly);
        resetBtn->setIcon(themedIcon(QStringLiteral("edit-undo"), QStyle::SP_BrowserReload, this));
        resetBtn->setToolTip(tr("Reset URL to default"));
        resetBtn->setAccessibleName(tr("Reset URL for %1").arg(site.displayName));
        const QString defaultUrl = site.defaultBaseUrl;
        connect(resetBtn, &QToolButton::clicked, urlEdit, [urlEdit, defaultUrl]() { urlEdit->setText(defaultUrl); });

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
    applySiteFilter();
}

void SettingsDialog::applySiteFilter() {
    if (m_sitesTable == nullptr || m_siteFilterEdit == nullptr) {
        return;
    }
    const QString needle = m_siteFilterEdit->text().trimmed();
    for (int row = 0; row < m_builtInSites.size() && row < m_sitesTable->rowCount(); ++row) {
        if (needle.isEmpty()) {
            m_sitesTable->setRowHidden(row, false);
            continue;
        }
        const SiteConfig& site = m_builtInSites.at(row);
        QString currentUrl = site.effectiveBaseUrl();
        if (QWidget* urlCell = m_sitesTable->cellWidget(row, 2)) {
            if (auto* urlEdit = urlCell->findChild<QLineEdit*>()) {
                currentUrl = urlEdit->text();
            }
        }
        const bool match = site.displayName.contains(needle, Qt::CaseInsensitive) ||
                           site.id.contains(needle, Qt::CaseInsensitive) ||
                           currentUrl.contains(needle, Qt::CaseInsensitive);
        m_sitesTable->setRowHidden(row, !match);
    }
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
    statusItem->setForeground(resolveMutedTextColor(QApplication::palette()));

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
            const bool dark = QApplication::palette().color(QPalette::Window).lightness() < 128;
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
    updateTorznabActionStates();
}

void SettingsDialog::updateTorznabActionStates() {
    const int row = m_torznabTable != nullptr ? m_torznabTable->currentRow() : -1;
    const bool hasSelection = row >= 0 && row < m_torznabSites.size();
    if (m_torznabEditButton != nullptr) {
        m_torznabEditButton->setEnabled(hasSelection);
    }
    if (m_torznabRemoveButton != nullptr) {
        m_torznabRemoveButton->setEnabled(hasSelection);
    }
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

void SettingsDialog::updateThemeAssets() {
    if (m_updatingThemeAssets) {
        return;
    }
    m_updatingThemeAssets = true;

    applyMutedPalette(m_cacheFeedbackLabel);
    applyMutedPalette(m_maintenanceFeedbackLabel);

    setWindowIcon(themedIcon(QStringLiteral("configure"), QStyle::SP_FileDialogDetailedView, this));

    if (m_tabs != nullptr && m_tabs->count() >= 4) {
        m_tabs->setTabIcon(0, themedIconOptional(QStringLiteral("network-server")));
        m_tabs->setTabIcon(1, themedIconOptional(QStringLiteral("document-properties")));
        m_tabs->setTabIcon(2, themedIconOptional(QStringLiteral("preferences-system-network")));
        m_tabs->setTabIcon(3, themedIconOptional(QStringLiteral("preferences-desktop-theme")));
    }

    if (m_siteFilterIconAction != nullptr) {
        m_siteFilterIconAction->setIcon(
            themedIcon(QStringLiteral("edit-find"), QStyle::SP_FileDialogContentsView, this));
    }
    if (m_testAllSitesButton != nullptr) {
        m_testAllSitesButton->setIcon(themedIcon(QStringLiteral("network-connect"), QStyle::SP_BrowserReload, this));
    }
    if (m_torznabAddButton != nullptr) {
        m_torznabAddButton->setIcon(themedIconOptional(QStringLiteral("list-add")));
    }
    if (m_torznabEditButton != nullptr) {
        m_torznabEditButton->setIcon(themedIconOptional(QStringLiteral("document-edit")));
    }
    if (m_torznabRemoveButton != nullptr) {
        m_torznabRemoveButton->setIcon(themedIconOptional(QStringLiteral("list-remove")));
    }
    if (m_clearCacheButton != nullptr) {
        m_clearCacheButton->setIcon(themedIcon(QStringLiteral("edit-clear-all"), QStyle::SP_TrashIcon, this));
    }
    if (m_resetDisclaimerButton != nullptr) {
        m_resetDisclaimerButton->setIcon(themedIcon(QStringLiteral("edit-undo"), QStyle::SP_DialogResetButton, this));
    }
    if (m_clearHistoryButton != nullptr) {
        m_clearHistoryButton->setIcon(themedIcon(QStringLiteral("edit-clear-history"), QStyle::SP_TrashIcon, this));
    }

    if (m_tmdbToggleAction != nullptr) {
        m_tmdbToggleAction->setIcon(secretToggleIcon(m_tmdbToggleAction->isChecked(), m_tmdbKeyEdit));
    }
    if (m_omdbToggleAction != nullptr) {
        m_omdbToggleAction->setIcon(secretToggleIcon(m_omdbToggleAction->isChecked(), m_omdbKeyEdit));
    }
    if (m_proxyPassToggleAction != nullptr) {
        m_proxyPassToggleAction->setIcon(secretToggleIcon(m_proxyPassToggleAction->isChecked(), m_proxyPassEdit));
    }

    if (m_sitesTable != nullptr) {
        const QIcon resetIcon = themedIcon(QStringLiteral("edit-undo"), QStyle::SP_BrowserReload, this);
        for (int row = 0; row < m_sitesTable->rowCount(); ++row) {
            if (QWidget* cell = m_sitesTable->cellWidget(row, 5)) {
                if (auto* resetBtn = cell->findChild<QToolButton*>(QStringLiteral("siteResetButton"))) {
                    resetBtn->setIcon(resetIcon);
                }
            }
        }
    }

    m_updatingThemeAssets = false;
}

} // namespace btsearcher
