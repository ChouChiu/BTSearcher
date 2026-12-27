// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/settings/SitesSettingsTab.h"

#include "shared/ui/FluentUiHelpers.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPointer>
#include <QRectF>
#include <QSet>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>

#include <ElaCheckBox.h>
#include <ElaComboBox.h>
#include <ElaDialog.h>
#include <ElaIcon.h>
#include <ElaLineEdit.h>
#include <ElaMenu.h>
#include <ElaPushButton.h>
#include <ElaText.h>
#include <ElaTheme.h>
#include <ElaToolButton.h>

#include <algorithm>
#include <memory>
#include <utility>

namespace btsearcher {
namespace {

enum ProxyModeValue { ProxyModeFollowGlobal = 0, ProxyModeUseGlobal = 1, ProxyModeDirect = 2 };
enum SiteTableColumn { ColEnabled = 0, ColSite, ColUrl, ColProxy, ColStatus, ColTest };

int proxyModeForSite(const SiteConfig& site) noexcept {
    if (!site.useProxyOverride) {
        return ProxyModeFollowGlobal;
    }
    return site.proxyEnabled ? ProxyModeUseGlobal : ProxyModeDirect;
}

void applyProxyModeToSite(SiteConfig& site, int mode) noexcept {
    if (mode == ProxyModeUseGlobal) {
        site.useProxyOverride = true;
        site.proxyEnabled = true;
    } else if (mode == ProxyModeDirect) {
        site.useProxyOverride = true;
        site.proxyEnabled = false;
    } else {
        site.useProxyOverride = false;
        site.proxyEnabled = true;
    }
}

QString proxyModeDisplayText(int mode) {
    if (mode == ProxyModeUseGlobal) {
        return SitesSettingsTab::tr("Use Proxy");
    }
    if (mode == ProxyModeDirect) {
        return SitesSettingsTab::tr("Direct");
    }
    return SitesSettingsTab::tr("Follow Global");
}

QComboBox* createProxyModeCombo(QWidget* parent, int currentMode) {
    auto* combo = new ElaComboBox(parent);
    combo->addItem(SitesSettingsTab::tr("Follow Global"), static_cast<int>(ProxyModeFollowGlobal));
    combo->addItem(SitesSettingsTab::tr("Use Proxy"), static_cast<int>(ProxyModeUseGlobal));
    combo->addItem(SitesSettingsTab::tr("Direct"), static_cast<int>(ProxyModeDirect));
    const int idx = combo->findData(currentMode);
    combo->setCurrentIndex(idx >= 0 ? idx : 0);
    combo->setMinimumWidth(116);
    return combo;
}

class FluentCheckboxDelegate final : public QStyledItemDelegate {
public:
    explicit FluentCheckboxDelegate(int checkColumn, QObject* parent = nullptr)
        : QStyledItemDelegate(parent), m_checkColumn(checkColumn) {}

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        if (index.column() != m_checkColumn) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        opt.text.clear();
        opt.features &= ~QStyleOptionViewItem::HasCheckIndicator;
        const QStyle* st = opt.widget != nullptr ? opt.widget->style() : QApplication::style();
        st->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        const bool checked = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
        const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
        const QRectF box(option.rect.center().x() - 9.0, option.rect.center().y() - 9.0, 18.0, 18.0);

        painter->save();
        painter->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
        if (checked) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(ElaThemeColor(mode, PrimaryNormal));
            painter->drawRoundedRect(box, 4.0, 4.0);
            QFont iconFont(QStringLiteral("ElaAwesome"));
            iconFont.setPixelSize(11);
            iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);
            painter->setFont(iconFont);
            painter->setPen(ElaThemeColor(mode, BasicTextInvert));
            painter->drawText(box, Qt::AlignCenter, QChar(static_cast<ushort>(ElaIconType::Check)));
        } else {
            painter->setPen(QPen(ElaThemeColor(mode, BasicBorderDeep), 1.2));
            painter->setBrush(ElaThemeColor(mode, BasicAltBase));
            painter->drawRoundedRect(box.adjusted(0.6, 0.6, -0.6, -0.6), 4.0, 4.0);
        }
        painter->restore();
    }

private:
    int m_checkColumn = 0;
};

class SitesTableDelegate final : public QStyledItemDelegate {
public:
    explicit SitesTableDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        const int col = index.column();
        if (col != ColEnabled && col != ColUrl && col != ColProxy && col != ColTest) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        opt.text.clear();
        opt.features &= ~QStyleOptionViewItem::HasCheckIndicator;
        const QStyle* st = opt.widget != nullptr ? opt.widget->style() : QApplication::style();
        st->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
        const bool dark = (mode == ElaThemeType::Dark);
        const bool hovered = opt.state.testFlag(QStyle::State_MouseOver);

        painter->save();
        painter->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

        if (col == ColEnabled) {
            const bool checked = index.data(Qt::CheckStateRole).toInt() == Qt::Checked;
            const QRectF box(option.rect.center().x() - 9.0, option.rect.center().y() - 9.0, 18.0, 18.0);
            if (checked) {
                painter->setPen(Qt::NoPen);
                painter->setBrush(ElaThemeColor(mode, PrimaryNormal));
                painter->drawRoundedRect(box, 4.0, 4.0);
                QFont iconFont(QStringLiteral("ElaAwesome"));
                iconFont.setPixelSize(11);
                iconFont.setStyleStrategy(QFont::NoSubpixelAntialias);
                painter->setFont(iconFont);
                painter->setPen(ElaThemeColor(mode, BasicTextInvert));
                painter->drawText(box, Qt::AlignCenter, QChar(static_cast<ushort>(ElaIconType::Check)));
            } else {
                painter->setPen(QPen(ElaThemeColor(mode, BasicBorderDeep), 1.2));
                painter->setBrush(hovered ? ElaThemeColor(mode, BasicAltHover) : ElaThemeColor(mode, BasicAltBase));
                painter->drawRoundedRect(box.adjusted(0.6, 0.6, -0.6, -0.6), 4.0, 4.0);
            }
        } else if (col == ColUrl) {
            const QRectF pill = QRectF(option.rect).adjusted(4.0, 5.0, -4.0, -5.0);
            const QColor fill = hovered ? ElaThemeColor(mode, BasicHover) : ElaThemeColor(mode, BasicBase);
            const QColor border = dark ? QColor(68, 68, 74) : ElaThemeColor(mode, BasicBorder);
            painter->setPen(QPen(border, 1.0));
            painter->setBrush(fill);
            painter->drawRoundedRect(pill.adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);

            const QRect textRect = pill.toRect().adjusted(10, 0, -8, 0);
            painter->setFont(opt.font);
            painter->setPen(ElaThemeColor(mode, BasicText));
            const QString urlText = index.data(Qt::DisplayRole).toString();
            painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
                              opt.fontMetrics.elidedText(urlText, Qt::ElideRight, qMax(0, textRect.width())));
        } else if (col == ColProxy) {
            const QRectF pill = QRectF(option.rect).adjusted(4.0, 5.0, -4.0, -5.0);
            const QColor fill = hovered ? ElaThemeColor(mode, BasicHover) : ElaThemeColor(mode, BasicBase);
            const QColor border = dark ? QColor(68, 68, 74) : ElaThemeColor(mode, BasicBorder);
            painter->setPen(QPen(border, 1.0));
            painter->setBrush(fill);
            painter->drawRoundedRect(pill.adjusted(0.5, 0.5, -0.5, -0.5), 5.0, 5.0);

            const QRect textRect = pill.toRect().adjusted(10, 0, -24, 0);
            painter->setFont(opt.font);
            painter->setPen(ElaThemeColor(mode, BasicText));
            const QString label = index.data(Qt::DisplayRole).toString();
            painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine,
                              opt.fontMetrics.elidedText(label, Qt::ElideRight, qMax(0, textRect.width())));

            const QPointF chevronCenter(pill.right() - 14.0, pill.center().y());
            QPainterPath chevron;
            chevron.moveTo(chevronCenter + QPointF(-4.0, -2.0));
            chevron.lineTo(chevronCenter + QPointF(0.0, 2.0));
            chevron.lineTo(chevronCenter + QPointF(4.0, -2.0));
            painter->setPen(QPen(ElaThemeColor(mode, BasicText), 1.25, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter->setBrush(Qt::NoBrush);
            painter->drawPath(chevron);
        } else if (col == ColTest) {
            const QRectF pill = QRectF(option.rect).adjusted(8.0, 6.0, -8.0, -6.0);
            if (hovered) {
                painter->setPen(Qt::NoPen);
                painter->setBrush(ElaThemeColor(mode, BasicHoverAlpha));
                painter->drawRoundedRect(pill, 5.0, 5.0);
            }
            painter->setFont(opt.font);
            painter->setPen(hovered ? ElaThemeColor(mode, PrimaryNormal) : ElaThemeColor(mode, BasicText));
            painter->drawText(pill, Qt::AlignCenter | Qt::TextSingleLine, SitesSettingsTab::tr("Test"));
        }

        painter->restore();
    }

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex& index) const override {
        if (index.column() != ColUrl) {
            return nullptr;
        }
        auto* edit = new ElaLineEdit(parent);
        edit->setIsClearButtonEnable(false);
        edit->setPlaceholderText(index.data(Qt::UserRole).toString());
        return edit;
    }

    void setEditorData(QWidget* editor, const QModelIndex& index) const override {
        if (auto* edit = qobject_cast<QLineEdit*>(editor); edit != nullptr) {
            edit->setText(index.data(Qt::DisplayRole).toString());
            edit->selectAll();
        }
    }

    void setModelData(QWidget* editor, QAbstractItemModel* model, const QModelIndex& index) const override {
        if (auto* edit = qobject_cast<QLineEdit*>(editor); edit != nullptr) {
            const QString edited = edit->text().trimmed();
            const QString fallback = index.data(Qt::UserRole).toString();
            model->setData(index, edited.isEmpty() ? fallback : edited, Qt::DisplayRole);
        }
    }

    void updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option, const QModelIndex&) const override {
        if (editor != nullptr) {
            editor->setGeometry(option.rect.adjusted(4, 4, -4, -4));
        }
    }
};

bool editTorznabDialog(QWidget* parent, SiteConfig& site, const QString& title) {
    ElaDialog dlg(parent);
    dlg.setModal(true);
    dlg.setIsStayTop(false);
    dlg.setWindowButtonFlags(ElaAppBarType::CloseButtonHint);
    dlg.setWindowTitle(title);
    dlg.setAccessibleName(title);
    dlg.resize(480, 290);

    auto* root = new QVBoxLayout(&dlg);
    root->setContentsMargins(18, 12, 18, 16);
    root->setSpacing(12);

    auto* form = new QFormLayout();
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(10);

    auto* nameEdit = new ElaLineEdit(&dlg);
    nameEdit->setText(site.displayName);
    nameEdit->setPlaceholderText(SitesSettingsTab::tr("e.g. Jackett - All"));
    nameEdit->setAccessibleName(SitesSettingsTab::tr("Torznab name"));
    form->addRow(SitesSettingsTab::tr("Name:"), nameEdit);

    auto* urlEdit = new ElaLineEdit(&dlg);
    urlEdit->setText(site.baseUrl);
    urlEdit->setPlaceholderText(QStringLiteral("http://127.0.0.1:9117/api/v2.0/indexers/all/results/torznab"));
    urlEdit->setAccessibleName(SitesSettingsTab::tr("Torznab endpoint URL"));
    form->addRow(SitesSettingsTab::tr("Endpoint URL:"), urlEdit);

    auto* keyEdit = new ElaLineEdit(&dlg);
    keyEdit->setEchoMode(QLineEdit::Password);
    keyEdit->setText(site.apiKey);
    keyEdit->setAccessibleName(SitesSettingsTab::tr("Torznab API key"));
    form->addRow(SitesSettingsTab::tr("API Key:"), keyEdit);

    auto* proxyCombo = createProxyModeCombo(&dlg, proxyModeForSite(site));
    proxyCombo->setAccessibleName(SitesSettingsTab::tr("Torznab proxy mode"));
    form->addRow(SitesSettingsTab::tr("Proxy:"), proxyCombo);

    auto* enabledCheck = new ElaCheckBox(SitesSettingsTab::tr("Enabled"), &dlg);
    enabledCheck->setChecked(site.enabled);
    form->addRow(QString(), enabledCheck);

    root->addLayout(form);
    root->addStretch(1);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    buttons->addStretch(1);
    auto* cancelBtn = new ElaPushButton(SitesSettingsTab::tr("Cancel"), &dlg);
    auto* okBtn = new ElaPushButton(SitesSettingsTab::tr("Save"), &dlg);
    okBtn->setIsAccent(true);
    okBtn->setDefault(true);
    buttons->addWidget(cancelBtn);
    buttons->addWidget(okBtn);
    root->addLayout(buttons);

    QObject::connect(cancelBtn, &QPushButton::clicked, &dlg, &QDialog::reject);
    QObject::connect(okBtn, &QPushButton::clicked, &dlg, [&]() {
        const QString name = nameEdit->text().trimmed();
        const QString rawUrl = urlEdit->text().trimmed();
        const QUrl parsed(rawUrl);
        if (name.isEmpty() || !parsed.isValid() ||
            (parsed.scheme() != QLatin1String("http") && parsed.scheme() != QLatin1String("https"))) {
            QMessageBox::warning(&dlg, title, SitesSettingsTab::tr("Enter a name and valid HTTP(S) endpoint URL."));
            return;
        }
        site.displayName = name;
        site.baseUrl = rawUrl;
        site.defaultBaseUrl = rawUrl;
        site.apiKey = keyEdit->text().trimmed();
        site.enabled = enabledCheck->isChecked();
        site.isTorznab = true;
        applyProxyModeToSite(site, proxyCombo->currentData().toInt());
        if (site.id.trimmed().isEmpty()) {
            site.id = QStringLiteral("torznab_") + QUuid::createUuid().toString(QUuid::Id128).left(12);
        }
        dlg.accept();
    });

    return dlg.exec() == QDialog::Accepted;
}

} // namespace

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
    filterEdit->setPlaceholderText(tr("Filter built-in sites..."));
    filterEdit->setAccessibleName(tr("Filter built-in sites"));
    attachLineEditLeadingIcon(filterEdit, ElaIconType::MagnifyingGlass, 13);
    attachLineEditClearAction(filterEdit, 12);
    m_filterEdit = filterEdit;
    topBar->addWidget(m_filterEdit, 1);

    auto* testAllBtn = new ElaToolButton(this);
    testAllBtn->setIsTransparent(false);
    testAllBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    testAllBtn->setText(tr("Test Enabled Sites"));
    testAllBtn->setAccessibleName(tr("Test all enabled sites"));
    testAllBtn->setElaIcon(ElaIconType::ArrowsRotate);
    m_testAllButton = testAllBtn;
    topBar->addWidget(m_testAllButton);
    root->addLayout(topBar);

    m_sitesTable = new QTableWidget(0, 6, this);
    applyFluentTableWidgetStyle(m_sitesTable, 42);
    m_sitesTable->setItemDelegate(new SitesTableDelegate(m_sitesTable));
    m_sitesTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    m_sitesTable->setAccessibleName(tr("Built-in sites table"));
    m_sitesTable->setHorizontalHeaderLabels(
        {tr("On"), tr("Site"), tr("Base URL / Mirror"), tr("Proxy"), tr("Status"), tr("Test")});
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
    root->addWidget(m_sitesTable, 3);

    auto* torznabBar = new QHBoxLayout();
    torznabBar->setSpacing(6);
    auto* torznabHeading = new ElaText(tr("Torznab Endpoints (Jackett / Prowlarr)"), 13, this);
    torznabHeading->setIsBold(true);
    torznabHeading->setWordWrap(false);
    torznabHeading->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    torznabBar->addWidget(torznabHeading);
    torznabBar->addStretch(1);

    auto* addBtn = new ElaToolButton(this);
    addBtn->setIsTransparent(true);
    addBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    addBtn->setElaIcon(ElaIconType::Plus);
    addBtn->setText(tr("Add"));
    addBtn->setAccessibleName(tr("Add Torznab endpoint"));
    m_torznabAddButton = addBtn;
    torznabBar->addWidget(m_torznabAddButton);

    auto* editBtn = new ElaToolButton(this);
    editBtn->setIsTransparent(true);
    editBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    editBtn->setElaIcon(ElaIconType::PenToSquare);
    editBtn->setText(tr("Edit"));
    editBtn->setAccessibleName(tr("Edit Torznab endpoint"));
    m_torznabEditButton = editBtn;
    torznabBar->addWidget(m_torznabEditButton);

    auto* removeBtn = new ElaToolButton(this);
    removeBtn->setIsTransparent(true);
    removeBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    removeBtn->setElaIcon(ElaIconType::Trash);
    removeBtn->setText(tr("Remove"));
    removeBtn->setAccessibleName(tr("Remove Torznab endpoint"));
    m_torznabRemoveButton = removeBtn;
    torznabBar->addWidget(m_torznabRemoveButton);
    root->addLayout(torznabBar);

    m_torznabTable = new QTableWidget(0, 4, this);
    applyFluentTableWidgetStyle(m_torznabTable, 36);
    m_torznabTable->setItemDelegate(new FluentCheckboxDelegate(0, m_torznabTable));
    m_torznabTable->setAccessibleName(tr("Torznab endpoints table"));
    m_torznabTable->setHorizontalHeaderLabels({tr("On"), tr("Name"), tr("Endpoint URL"), tr("Proxy")});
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
                connect(act, &QAction::triggered, this, [item, mode]() {
                    item->setData(Qt::UserRole, mode);
                    item->setText(proxyModeDisplayText(mode));
                });
            }
            const QRect cellRect = m_sitesTable->visualItemRect(item);
            menu.exec(m_sitesTable->viewport()->mapToGlobal(cellRect.bottomLeft()));
        } else if (column == ColTest) {
            testBuiltInSiteRow(row);
        }
    });

    connect(m_torznabAddButton, &QToolButton::clicked, this, &SitesSettingsTab::onAddTorznab);
    connect(m_torznabEditButton, &QToolButton::clicked, this, &SitesSettingsTab::onEditTorznab);
    connect(m_torznabRemoveButton, &QToolButton::clicked, this, &SitesSettingsTab::onRemoveTorznab);
    connect(m_torznabTable, &QTableWidget::itemSelectionChanged, this, &SitesSettingsTab::updateTorznabActionStates);
    connect(m_torznabTable, &QTableWidget::cellClicked, this, [this](int row, int column) {
        if (column == 0 && row >= 0 && row < m_torznabSites.size()) {
            if (QTableWidgetItem* item = m_torznabTable->item(row, 0); item != nullptr) {
                const bool next = item->checkState() != Qt::Checked;
                item->setCheckState(next ? Qt::Checked : Qt::Unchecked);
                m_torznabSites[row].enabled = next;
            }
        }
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

void SitesSettingsTab::populateBuiltInTable() {
    m_sitesTable->setUpdatesEnabled(false);
    m_sitesTable->setRowCount(static_cast<int>(m_builtInSites.size()));
    for (int row = 0; row < m_builtInSites.size(); ++row) {
        const SiteConfig& site = m_builtInSites.at(row);

        auto* enableItem = new QTableWidgetItem();
        enableItem->setFlags((enableItem->flags() & ~Qt::ItemIsEditable) | Qt::ItemIsUserCheckable);
        enableItem->setCheckState(site.enabled ? Qt::Checked : Qt::Unchecked);
        m_sitesTable->setItem(row, ColEnabled, enableItem);

        QString label = site.displayName;
        if (site.isNsfw) {
            label += QStringLiteral(" (NSFW)");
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

        auto* statusItem = new QTableWidgetItem(QStringLiteral("\u2014"));
        statusItem->setFlags(statusItem->flags() & ~Qt::ItemIsEditable);
        statusItem->setTextAlignment(Qt::AlignCenter);
        m_sitesTable->setItem(row, ColStatus, statusItem);

        auto* testItem = new QTableWidgetItem(tr("Test"));
        testItem->setFlags(testItem->flags() & ~Qt::ItemIsEditable);
        testItem->setTextAlignment(Qt::AlignCenter);
        m_sitesTable->setItem(row, ColTest, testItem);
    }
    m_sitesTable->setUpdatesEnabled(true);
    applySiteFilter();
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
        const bool match = site.displayName.contains(needle, Qt::CaseInsensitive) ||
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

    statusItem->setText(tr("Testing..."));
    statusItem->setToolTip(targetUrl.toString());
    statusItem->setForeground(ElaThemeColor(eTheme->getThemeMode(), BasicTextNoFocus));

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

            const ElaThemeType::ThemeMode mode = eTheme->getThemeMode();
            const QColor okColor = ElaThemeColor(mode, StatusSuccess);
            const QColor errColor = ElaThemeColor(mode, StatusDanger);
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
                cell->setToolTip(QStringLiteral("HTTP %1 · %2").arg(response->statusCode).arg(targetUrl.toString()));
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
    m_torznabTable->setRowCount(static_cast<int>(m_torznabSites.size()));
    for (int row = 0; row < m_torznabSites.size(); ++row) {
        const SiteConfig& site = m_torznabSites.at(row);
        auto* enableItem = new QTableWidgetItem();
        enableItem->setFlags((enableItem->flags() & ~Qt::ItemIsEditable) | Qt::ItemIsUserCheckable);
        enableItem->setCheckState(site.enabled ? Qt::Checked : Qt::Unchecked);
        m_torznabTable->setItem(row, 0, enableItem);
        m_torznabTable->setItem(row, 1, new QTableWidgetItem(site.displayName));
        m_torznabTable->setItem(row, 2, new QTableWidgetItem(site.baseUrl));
        m_torznabTable->setItem(row, 3, new QTableWidgetItem(proxyModeDisplayText(proxyModeForSite(site))));
    }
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
    if (editTorznabDialog(this, site, tr("Add Torznab Endpoint"))) {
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
    if (editTorznabDialog(this, edited, tr("Edit Torznab Endpoint"))) {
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
