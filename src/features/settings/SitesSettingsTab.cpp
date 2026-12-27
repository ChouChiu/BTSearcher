// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/SitesSettingsTab.h"

#include "features/settings/SitesTableDelegate.h"
#include "features/settings/TorznabEditDialog.h"
#include "shared/ui/FluentUiHelpers.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QPointer>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QUrl>
#include <QVBoxLayout>

#include <ElaLineEdit.h>
#include <ElaMenu.h>
#include <ElaText.h>
#include <ElaTheme.h>
#include <ElaToolButton.h>

#include <algorithm>
#include <memory>
#include <utility>

namespace btsearcher {

SitesSettingsTab::SitesSettingsTab(HttpClient& httpClient, const ProviderRegistry* providerRegistry,
                                   std::function<int()> timeoutMsProvider, QWidget* parent)
    : QWidget(parent), m_httpClient(httpClient), m_providerRegistry(providerRegistry),
      m_timeoutMsProvider(std::move(timeoutMsProvider)) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(4, 12, 4, 4);
    root->setSpacing(10);

    auto* topBar = new QHBoxLayout();
    topBar->setSpacing(8);

    auto* filterEdit = new ElaLineEdit(this);
    filterEdit->setIsClearButtonEnable(false);
    attachLineEditLeadingIcon(filterEdit, ElaIconType::MagnifyingGlass, 13);
    attachLineEditClearAction(filterEdit, 12);
    m_filterEdit = filterEdit;
    topBar->addWidget(m_filterEdit, 1);

    auto* testAllBtn = new ElaToolButton(this);
    testAllBtn->setIsTransparent(false);
    testAllBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    testAllBtn->setElaIcon(ElaIconType::ArrowsRotate);
    m_testAllButton = testAllBtn;
    topBar->addWidget(m_testAllButton);
    root->addLayout(topBar);

    m_sitesTable = new QTableWidget(0, 6, this);
    applyFluentTableWidgetStyle(m_sitesTable, 42);
    m_sitesTable->setItemDelegate(new SitesTableDelegate(m_sitesTable));
    m_sitesTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_sitesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_sitesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(ColEnabled, QHeaderView::Fixed);
    m_sitesTable->setColumnWidth(ColEnabled, 46);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(ColSite, QHeaderView::Interactive);
    m_sitesTable->setColumnWidth(ColSite, 188);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(ColUrl, QHeaderView::Stretch);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(ColProxy, QHeaderView::Fixed);
    m_sitesTable->setColumnWidth(ColProxy, 126);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(ColStatus, QHeaderView::ResizeToContents);
    m_sitesTable->horizontalHeader()->setSectionResizeMode(ColTest, QHeaderView::Fixed);
    m_sitesTable->setColumnWidth(ColTest, 74);
    m_sitesTable->installEventFilter(this);
    root->addWidget(m_sitesTable, 3);

    auto* torznabBar = new QHBoxLayout();
    torznabBar->setSpacing(6);
    auto* torznabHeading = new ElaText(this);
    torznabHeading->setTextPixelSize(13);
    torznabHeading->setIsBold(true);
    torznabHeading->setWordWrap(false);
    torznabHeading->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    m_torznabHeading = torznabHeading;
    torznabBar->addWidget(m_torznabHeading);
    torznabBar->addStretch(1);

    auto* addBtn = new ElaToolButton(this);
    addBtn->setIsTransparent(true);
    addBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    addBtn->setElaIcon(ElaIconType::Plus);
    m_torznabAddButton = addBtn;
    torznabBar->addWidget(m_torznabAddButton);

    auto* editBtn = new ElaToolButton(this);
    editBtn->setIsTransparent(true);
    editBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    editBtn->setElaIcon(ElaIconType::PenToSquare);
    m_torznabEditButton = editBtn;
    torznabBar->addWidget(m_torznabEditButton);

    auto* removeBtn = new ElaToolButton(this);
    removeBtn->setIsTransparent(true);
    removeBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    removeBtn->setElaIcon(ElaIconType::Trash);
    m_torznabRemoveButton = removeBtn;
    torznabBar->addWidget(m_torznabRemoveButton);
    root->addLayout(torznabBar);

    m_torznabTable = new QTableWidget(0, 4, this);
    applyFluentTableWidgetStyle(m_torznabTable, 36);
    m_torznabTable->setItemDelegate(new FluentCheckboxDelegate(0, m_torznabTable));
    m_torznabTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_torznabTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_torznabTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Fixed);
    m_torznabTable->setColumnWidth(0, 46);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_torznabTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    root->addWidget(m_torznabTable, 1);

    connect(m_filterEdit, &QLineEdit::textChanged, this, &SitesSettingsTab::applySiteFilter);
    connect(m_testAllButton, &QToolButton::clicked, this, &SitesSettingsTab::testAllEnabledSites);
    connect(m_sitesTable, &QTableWidget::cellClicked, this, [this](int row, int column) {
        if (row < 0 || row >= m_sitesTable->rowCount()) {
            return;
        }
        if (column == ColEnabled) {
            if (QTableWidgetItem* item = m_sitesTable->item(row, ColEnabled); item != nullptr) {
                item->setCheckState(item->checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked);
            }
        } else if (column == ColUrl) {
            if (QTableWidgetItem* item = m_sitesTable->item(row, ColUrl); item != nullptr) {
                m_sitesTable->editItem(item);
            }
        } else if (column == ColProxy) {
            openProxyMenuForRow(row);
        } else if (column == ColTest) {
            testBuiltInSiteRow(row);
        }
    });
    connect(m_sitesTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (m_populatingBuiltIn || item == nullptr) {
            return;
        }
        if (item->column() == ColEnabled || item->column() == ColProxy || item->column() == ColStatus) {
            updateSiteAccessibleTextsForRow(item->row());
        }
    });

    connect(m_torznabAddButton, &QToolButton::clicked, this, &SitesSettingsTab::onAddTorznab);
    connect(m_torznabEditButton, &QToolButton::clicked, this, &SitesSettingsTab::onEditTorznab);
    connect(m_torznabRemoveButton, &QToolButton::clicked, this, &SitesSettingsTab::onRemoveTorznab);
    connect(m_torznabTable, &QTableWidget::itemSelectionChanged, this, &SitesSettingsTab::updateTorznabActionStates);
    connect(m_torznabTable, &QTableWidget::cellClicked, this, [this](int row, int column) {
        if (column == 0 && row >= 0 && row < m_torznabSites.size()) {
            if (QTableWidgetItem* item = m_torznabTable->item(row, 0); item != nullptr) {
                item->setCheckState(item->checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked);
            }
        }
    });
    connect(m_torznabTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* item) {
        if (m_populatingTorznab || item == nullptr || item->column() != 0) {
            return;
        }
        const int row = item->row();
        if (row < 0 || row >= m_torznabSites.size()) {
            return;
        }
        const bool enabled = (item->checkState() == Qt::Checked);
        m_torznabSites[row].enabled = enabled;
        m_populatingTorznab = true;
        item->setData(Qt::AccessibleTextRole, enabled ? tr("%1: enabled").arg(m_torznabSites.at(row).displayName)
                                                      : tr("%1: disabled").arg(m_torznabSites.at(row).displayName));
        m_populatingTorznab = false;
    });
    connect(m_torznabTable, &QTableWidget::cellDoubleClicked, this, [this](int, int column) {
        if (column != 0) {
            onEditTorznab();
        }
    });

    QWidget::setTabOrder(m_filterEdit, m_testAllButton);
    QWidget::setTabOrder(m_testAllButton, m_sitesTable);
    QWidget::setTabOrder(m_sitesTable, m_torznabAddButton);
    QWidget::setTabOrder(m_torznabAddButton, m_torznabEditButton);
    QWidget::setTabOrder(m_torznabEditButton, m_torznabRemoveButton);
    QWidget::setTabOrder(m_torznabRemoveButton, m_torznabTable);

    retranslateUi();
}

void SitesSettingsTab::loadSites(const QList<SiteConfig>& builtInSites, const QList<SiteConfig>& torznabSites) {
    m_builtInSites = builtInSites;
    m_torznabSites = torznabSites;
    populateBuiltInTable();
    refreshTorznabTable();
}

QList<SiteConfig> SitesSettingsTab::collectBuiltInSites() const {
    QList<SiteConfig> out;
    out.reserve(m_builtInSites.size());
    for (int row = 0; row < m_builtInSites.size(); ++row) {
        out.append(siteConfigForRow(row));
    }
    return out;
}

QList<SiteConfig> SitesSettingsTab::collectTorznabSites() const {
    return m_torznabSites;
}

void SitesSettingsTab::retranslateUi() {
    m_filterEdit->setPlaceholderText(tr("Filter built-in sites..."));
    m_filterEdit->setAccessibleName(tr("Filter built-in sites"));
    m_testAllButton->setText(tr("Test Enabled Sites"));
    m_testAllButton->setAccessibleName(tr("Test all enabled sites"));

    m_sitesTable->setAccessibleName(tr("Built-in sites table"));
    m_sitesTable->setHorizontalHeaderLabels(
        {tr("On"), tr("Site"), tr("Base URL / Mirror"), tr("Proxy"), tr("Status"), tr("Test")});

    m_torznabHeading->setText(tr("Torznab Endpoints (Jackett / Prowlarr)"));
    m_torznabAddButton->setText(tr("Add"));
    m_torznabAddButton->setAccessibleName(tr("Add Torznab endpoint"));
    m_torznabEditButton->setText(tr("Edit"));
    m_torznabEditButton->setAccessibleName(tr("Edit Torznab endpoint"));
    m_torznabRemoveButton->setText(tr("Remove"));
    m_torznabRemoveButton->setAccessibleName(tr("Remove Torznab endpoint"));

    m_torznabTable->setAccessibleName(tr("Torznab endpoints table"));
    m_torznabTable->setHorizontalHeaderLabels({tr("On"), tr("Name"), tr("Endpoint URL"), tr("Proxy")});

    m_populatingBuiltIn = true;
    for (int row = 0; row < m_builtInSites.size() && row < m_sitesTable->rowCount(); ++row) {
        const SiteConfig& site = m_builtInSites.at(row);
        if (QTableWidgetItem* nameItem = m_sitesTable->item(row, ColSite); nameItem != nullptr) {
            QString label = localizedSiteDisplayName(site.id, site.displayName);
            if (site.isNsfw) {
                label += QStringLiteral(" ") + tr("(NSFW)");
            }
            nameItem->setText(label);
        }
        if (QTableWidgetItem* proxyItem = m_sitesTable->item(row, ColProxy); proxyItem != nullptr) {
            proxyItem->setText(proxyModeDisplayText(proxyItem->data(Qt::UserRole).toInt()));
        }
        if (QTableWidgetItem* testItem = m_sitesTable->item(row, ColTest); testItem != nullptr) {
            testItem->setText(tr("Test"));
        }
        updateSiteAccessibleTextsForRow(row);
    }
    m_populatingBuiltIn = false;

    m_populatingTorznab = true;
    for (int row = 0; row < m_torznabSites.size() && row < m_torznabTable->rowCount(); ++row) {
        const SiteConfig& site = m_torznabSites.at(row);
        if (QTableWidgetItem* enableItem = m_torznabTable->item(row, 0); enableItem != nullptr) {
            enableItem->setData(Qt::AccessibleTextRole, site.enabled ? tr("%1: enabled").arg(site.displayName)
                                                                     : tr("%1: disabled").arg(site.displayName));
        }
        if (QTableWidgetItem* proxyItem = m_torznabTable->item(row, 3); proxyItem != nullptr) {
            proxyItem->setText(proxyModeDisplayText(proxyModeForSite(site)));
        }
    }
    m_populatingTorznab = false;
}

QWidget* SitesSettingsTab::firstFocusWidget() const noexcept {
    return m_filterEdit;
}

QWidget* SitesSettingsTab::lastFocusWidget() const noexcept {
    return m_torznabTable;
}

bool SitesSettingsTab::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_sitesTable && event != nullptr && event->type() == QEvent::KeyPress &&
        QApplication::focusWidget() == m_sitesTable) {
        const auto* ke = static_cast<const QKeyEvent*>(event);
        const int key = ke->key();
        if (key == Qt::Key_Space || key == Qt::Key_Return || key == Qt::Key_Enter) {
            const int row = m_sitesTable->currentRow();
            const int col = m_sitesTable->currentColumn();
            if (row >= 0 && row < m_sitesTable->rowCount()) {
                if (col == ColProxy) {
                    openProxyMenuForRow(row);
                    return true;
                }
                if (col == ColTest) {
                    testBuiltInSiteRow(row);
                    return true;
                }
                if (col == ColEnabled && (key == Qt::Key_Return || key == Qt::Key_Enter)) {
                    if (QTableWidgetItem* item = m_sitesTable->item(row, ColEnabled); item != nullptr) {
                        item->setCheckState(item->checkState() == Qt::Checked ? Qt::Unchecked : Qt::Checked);
                    }
                    return true;
                }
                if (col == ColUrl && (key == Qt::Key_Return || key == Qt::Key_Enter)) {
                    if (QTableWidgetItem* item = m_sitesTable->item(row, ColUrl); item != nullptr) {
                        m_sitesTable->editItem(item);
                    }
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(watched, event);
}

void SitesSettingsTab::changeEvent(QEvent* event) {
    if (event != nullptr && event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    QWidget::changeEvent(event);
}

void SitesSettingsTab::populateBuiltInTable() {
    m_populatingBuiltIn = true;
    m_sitesTable->setUpdatesEnabled(false);
    m_sitesTable->setRowCount(static_cast<int>(m_builtInSites.size()));
    for (int row = 0; row < m_builtInSites.size(); ++row) {
        const SiteConfig& site = m_builtInSites.at(row);

        auto* enableItem = new QTableWidgetItem();
        enableItem->setFlags((enableItem->flags() & ~Qt::ItemIsEditable) | Qt::ItemIsUserCheckable);
        enableItem->setCheckState(site.enabled ? Qt::Checked : Qt::Unchecked);
        m_sitesTable->setItem(row, ColEnabled, enableItem);

        QString label = localizedSiteDisplayName(site.id, site.displayName);
        if (site.isNsfw) {
            label += QStringLiteral(" ") + tr("(NSFW)");
        }
        auto* nameItem = new QTableWidgetItem(label);
        nameItem->setData(Qt::UserRole, site.id);
        nameItem->setFlags(nameItem->flags() & ~Qt::ItemIsEditable);
        m_sitesTable->setItem(row, ColSite, nameItem);

        auto* urlItem = new QTableWidgetItem(site.effectiveBaseUrl());
        urlItem->setData(Qt::UserRole, site.defaultBaseUrl);
        urlItem->setToolTip(site.effectiveBaseUrl());
        m_sitesTable->setItem(row, ColUrl, urlItem);

        const int pMode = proxyModeForSite(site);
        auto* proxyItem = new QTableWidgetItem(proxyModeDisplayText(pMode));
        proxyItem->setData(Qt::UserRole, pMode);
        proxyItem->setFlags(proxyItem->flags() & ~Qt::ItemIsEditable);
        m_sitesTable->setItem(row, ColProxy, proxyItem);

        auto* statusItem = new QTableWidgetItem(emDash());
        statusItem->setFlags(statusItem->flags() & ~Qt::ItemIsEditable);
        statusItem->setTextAlignment(Qt::AlignCenter);
        m_sitesTable->setItem(row, ColStatus, statusItem);

        auto* testItem = new QTableWidgetItem(tr("Test"));
        testItem->setFlags(testItem->flags() & ~Qt::ItemIsEditable);
        testItem->setTextAlignment(Qt::AlignCenter);
        m_sitesTable->setItem(row, ColTest, testItem);

        updateSiteAccessibleTextsForRow(row);
    }
    m_sitesTable->setUpdatesEnabled(true);
    m_populatingBuiltIn = false;
    applySiteFilter();
}

void SitesSettingsTab::openProxyMenuForRow(int row) {
    QTableWidgetItem* item = m_sitesTable->item(row, ColProxy);
    if (item == nullptr) {
        return;
    }
    const int currentMode = item->data(Qt::UserRole).toInt();
    ElaMenu menu(this);
    for (const int mode : {static_cast<int>(ProxyModeFollowGlobal), static_cast<int>(ProxyModeUseGlobal),
                           static_cast<int>(ProxyModeDirect)}) {
        QAction* act = menu.addAction(proxyModeDisplayText(mode));
        act->setCheckable(true);
        act->setChecked(mode == currentMode);
        connect(act, &QAction::triggered, this, [this, row, item, mode]() {
            item->setData(Qt::UserRole, mode);
            item->setText(proxyModeDisplayText(mode));
            updateSiteAccessibleTextsForRow(row);
        });
    }
    const QRect cellRect = m_sitesTable->visualItemRect(item);
    menu.exec(m_sitesTable->viewport()->mapToGlobal(cellRect.bottomLeft()));
}

void SitesSettingsTab::updateSiteAccessibleTextsForRow(int row) {
    if (row < 0 || row >= m_builtInSites.size() || row >= m_sitesTable->rowCount()) {
        return;
    }
    const bool prevGuard = m_populatingBuiltIn;
    m_populatingBuiltIn = true;

    const SiteConfig& site = m_builtInSites.at(row);
    const QString siteName = localizedSiteDisplayName(site.id, site.displayName);
    if (QTableWidgetItem* enableItem = m_sitesTable->item(row, ColEnabled); enableItem != nullptr) {
        const bool enabled = (enableItem->checkState() == Qt::Checked);
        enableItem->setData(Qt::AccessibleTextRole,
                            enabled ? tr("%1: enabled").arg(siteName) : tr("%1: disabled").arg(siteName));
    }
    if (QTableWidgetItem* proxyItem = m_sitesTable->item(row, ColProxy); proxyItem != nullptr) {
        proxyItem->setData(Qt::AccessibleTextRole, tr("%1 proxy mode: %2").arg(siteName, proxyItem->text()));
    }
    if (QTableWidgetItem* statusItem = m_sitesTable->item(row, ColStatus); statusItem != nullptr) {
        const QString statusText = statusItem->text();
        statusItem->setData(Qt::AccessibleTextRole, statusText == emDash() ? tr("Not tested") : statusText);
    }
    if (QTableWidgetItem* testItem = m_sitesTable->item(row, ColTest); testItem != nullptr) {
        testItem->setData(Qt::AccessibleTextRole, tr("Test connectivity for %1").arg(siteName));
    }

    m_populatingBuiltIn = prevGuard;
}

void SitesSettingsTab::applySiteFilter() {
    const QString needle = m_filterEdit->text().trimmed();
    for (int row = 0; row < m_builtInSites.size() && row < m_sitesTable->rowCount(); ++row) {
        if (needle.isEmpty()) {
            m_sitesTable->setRowHidden(row, false);
            continue;
        }
        const SiteConfig& site = m_builtInSites.at(row);
        QString urlText = site.effectiveBaseUrl();
        if (const QTableWidgetItem* urlItem = m_sitesTable->item(row, ColUrl); urlItem != nullptr) {
            urlText = urlItem->text();
        }
        const QString localizedName = localizedSiteDisplayName(site.id, site.displayName);
        const bool match = localizedName.contains(needle, Qt::CaseInsensitive) ||
                           site.displayName.contains(needle, Qt::CaseInsensitive) ||
                           site.id.contains(needle, Qt::CaseInsensitive) ||
                           urlText.contains(needle, Qt::CaseInsensitive);
        m_sitesTable->setRowHidden(row, !match);
    }
}

SiteConfig SitesSettingsTab::siteConfigForRow(int row) const {
    if (row < 0 || row >= m_builtInSites.size()) {
        return {};
    }
    SiteConfig site = m_builtInSites.at(row);
    if (const QTableWidgetItem* enableItem = m_sitesTable->item(row, ColEnabled); enableItem != nullptr) {
        site.enabled = (enableItem->checkState() == Qt::Checked);
    }
    if (const QTableWidgetItem* urlItem = m_sitesTable->item(row, ColUrl); urlItem != nullptr) {
        const QString edited = urlItem->text().trimmed();
        site.baseUrl = edited.isEmpty() ? site.defaultBaseUrl : edited;
    }
    if (const QTableWidgetItem* proxyItem = m_sitesTable->item(row, ColProxy); proxyItem != nullptr) {
        applyProxyModeToSite(site, proxyItem->data(Qt::UserRole).toInt());
    }
    return site;
}

void SitesSettingsTab::testBuiltInSiteRow(int row) {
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

    QTableWidgetItem* statusItem = m_sitesTable->item(row, ColStatus);
    if (statusItem == nullptr) {
        return;
    }

    if (!targetUrl.isValid() || targetUrl.scheme().isEmpty()) {
        statusItem->setText(tr("Invalid URL"));
        return;
    }

    const bool dark = (eTheme->getThemeMode() == ElaThemeType::Dark);
    statusItem->setText(tr("Testing..."));
    statusItem->setToolTip(targetUrl.toString());
    statusItem->setForeground(mutedTableTextColor(dark));

    RequestOptions opts;
    opts.timeoutMs = m_timeoutMsProvider ? std::clamp(m_timeoutMsProvider(), 3000, 120000) : 15000;
    opts.proxyOverride = site.proxyOverrideOption();
    for (auto it = site.customHeaders.cbegin(); it != site.customHeaders.cend(); ++it) {
        opts.headers.insert(it.key().toUtf8(), it.value().toUtf8());
    }

    auto timer = std::make_shared<QElapsedTimer>();
    timer->start();
    const QPointer<SitesSettingsTab> guard(this);
    const QString siteId = site.id;

    m_httpClient.get(
        targetUrl, opts, this, [guard, row, siteId, timer, targetUrl](std::expected<HttpResponse, QString> response) {
            if (guard.isNull() || row >= guard->m_sitesTable->rowCount()) {
                return;
            }
            QTableWidgetItem* nameItem = guard->m_sitesTable->item(row, ColSite);
            QTableWidgetItem* cell = guard->m_sitesTable->item(row, ColStatus);
            if (nameItem == nullptr || cell == nullptr || nameItem->data(Qt::UserRole).toString() != siteId) {
                return;
            }

            const bool isDark = (eTheme->getThemeMode() == ElaThemeType::Dark);
            const QColor okColor = statusSuccessColor(isDark);
            const QColor errColor = statusDangerColor(isDark);
            const qint64 ms = timer->elapsed();

            if (!response.has_value()) {
                cell->setText(tr("Error"));
                cell->setToolTip(response.error());
                cell->setForeground(errColor);
                return;
            }
            if (response->isCloudflareOrBlocked) {
                cell->setText(tr("Blocked (%1)").arg(response->statusCode));
                cell->setToolTip(targetUrl.toString());
                cell->setForeground(errColor);
                return;
            }
            if (response->isSuccess()) {
                cell->setText(tr("OK (%1 ms)").arg(ms));
                cell->setToolTip(
                    QStringLiteral("HTTP %1 \u00B7 %2").arg(response->statusCode).arg(targetUrl.toString()));
                cell->setForeground(okColor);
                return;
            }
            cell->setText(QStringLiteral("HTTP %1").arg(response->statusCode));
            cell->setToolTip(targetUrl.toString());
            cell->setForeground(errColor);
        });
}

void SitesSettingsTab::testAllEnabledSites() {
    for (int row = 0; row < m_builtInSites.size(); ++row) {
        if (!m_sitesTable->isRowHidden(row) && siteConfigForRow(row).enabled) {
            testBuiltInSiteRow(row);
        }
    }
}

void SitesSettingsTab::refreshTorznabTable() {
    m_populatingTorznab = true;
    m_torznabTable->setRowCount(static_cast<int>(m_torznabSites.size()));
    for (int row = 0; row < m_torznabSites.size(); ++row) {
        const SiteConfig& site = m_torznabSites.at(row);
        auto* enableItem = new QTableWidgetItem();
        enableItem->setFlags((enableItem->flags() & ~Qt::ItemIsEditable) | Qt::ItemIsUserCheckable);
        enableItem->setCheckState(site.enabled ? Qt::Checked : Qt::Unchecked);
        enableItem->setData(Qt::AccessibleTextRole, site.enabled ? tr("%1: enabled").arg(site.displayName)
                                                                 : tr("%1: disabled").arg(site.displayName));
        m_torznabTable->setItem(row, 0, enableItem);
        m_torznabTable->setItem(row, 1, new QTableWidgetItem(site.displayName));
        m_torznabTable->setItem(row, 2, new QTableWidgetItem(site.baseUrl));
        m_torznabTable->setItem(row, 3, new QTableWidgetItem(proxyModeDisplayText(proxyModeForSite(site))));
    }
    m_populatingTorznab = false;
    updateTorznabActionStates();
}

void SitesSettingsTab::updateTorznabActionStates() {
    const bool hasRow = m_torznabTable->currentRow() >= 0 && m_torznabTable->currentRow() < m_torznabSites.size();
    m_torznabEditButton->setEnabled(hasRow);
    m_torznabRemoveButton->setEnabled(hasRow);
}

void SitesSettingsTab::onAddTorznab() {
    SiteConfig site;
    site.enabled = true;
    site.isTorznab = true;
    if (TorznabEditDialog::edit(this, site, tr("Add Torznab Endpoint"))) {
        m_torznabSites.append(std::move(site));
        refreshTorznabTable();
    }
}

void SitesSettingsTab::onEditTorznab() {
    const int row = m_torznabTable->currentRow();
    if (row < 0 || row >= m_torznabSites.size()) {
        return;
    }
    SiteConfig edited = m_torznabSites.at(row);
    if (TorznabEditDialog::edit(this, edited, tr("Edit Torznab Endpoint"))) {
        m_torznabSites[row] = std::move(edited);
        refreshTorznabTable();
    }
}

void SitesSettingsTab::onRemoveTorznab() {
    const int row = m_torznabTable->currentRow();
    if (row < 0 || row >= m_torznabSites.size()) {
        return;
    }
    m_torznabSites.removeAt(row);
    refreshTorznabTable();
}

} // namespace btsearcher
