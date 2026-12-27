// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/TorrentResultDelegate.h"

#include "features/search/TorrentTableModel.h"
#include "shared/ui/UiThemeHelpers.h"

#include <QApplication>
#include <QPainter>
#include <QPalette>
#include <QStyle>

#include <ElaTheme.h>

#include <algorithm>

namespace btsearcher {
namespace {

int resolveSemantic(const QModelIndex& index) {
    const QVariant semanticVar = index.data(TorrentTableModel::ColumnSemanticRole);
    if (semanticVar.isValid()) {
        return semanticVar.toInt();
    }
    switch (index.column()) {
    case TorrentTableModel::ColVideoQuality:
        return static_cast<int>(TorrentTableModel::SemanticVideoQuality);
    case TorrentTableModel::ColAudioQuality:
        return static_cast<int>(TorrentTableModel::SemanticAudioQuality);
    case TorrentTableModel::ColSeeders:
        return static_cast<int>(TorrentTableModel::SemanticSeeders);
    default:
        return static_cast<int>(TorrentTableModel::SemanticDefault);
    }
}

void paintPillBadge(QPainter* painter, const QRect& cellRect, const QString& text, const QColor& bg, const QColor& fg,
                    const QFont& baseFont) {
    QFont pillFont = baseFont;
    if (pillFont.pointSizeF() > 8.5) {
        pillFont.setPointSizeF(pillFont.pointSizeF() - 0.5);
    }
    pillFont.setWeight(QFont::DemiBold);

    const QFontMetrics fm(pillFont);
    const int textWidth = fm.horizontalAdvance(text);
    const int pillWidth = std::min(cellRect.width() - 8, textWidth + 12);
    const int pillHeight = std::min(cellRect.height() - 8, fm.height() + 4);
    if (pillWidth <= 8 || pillHeight <= 8) {
        return;
    }

    const QRect pillRect(cellRect.x() + (cellRect.width() - pillWidth) / 2,
                         cellRect.y() + (cellRect.height() - pillHeight) / 2, pillWidth, pillHeight);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(bg);
    painter->drawRoundedRect(pillRect, 4.0, 4.0);

    painter->setFont(pillFont);
    painter->setPen(fg);
    const QString elided = fm.elidedText(text, Qt::ElideRight, pillRect.width() - 8);
    painter->drawText(pillRect, Qt::AlignCenter, elided);
    painter->restore();
}

void paintPlainMutedCell(QPainter* painter, const QStyleOptionViewItem& opt, const QString& text,
                         Qt::Alignment alignment, bool dark) {
    const QRect textRect = opt.rect.adjusted(6, 0, -6, 0);
    if (textRect.width() <= 4) {
        return;
    }

    painter->save();
    painter->setFont(opt.font);
    painter->setPen(mutedTableTextColor(dark));
    const QFontMetrics fm(opt.font);
    const QString elided = fm.elidedText(text, Qt::ElideRight, textRect.width());
    painter->drawText(textRect, static_cast<int>(alignment), elided);
    painter->restore();
}

void paintSeedersCell(QPainter* painter, const QStyleOptionViewItem& opt, int seeders, int leechers, bool dark) {
    const QRect textRect = opt.rect.adjusted(6, 0, -8, 0);
    if (textRect.width() <= 4) {
        return;
    }

    const QString sText = seeders >= 0 ? QString::number(seeders) : emDash();
    QFont seedFont = opt.font;
    if (seeders >= 20) {
        seedFont.setWeight(QFont::DemiBold);
    }

    painter->save();
    int rightEdge = textRect.right();

    if (leechers >= 0) {
        const QString suffix = QStringLiteral(" / %1").arg(leechers);
        const QFontMetrics normalFm(opt.font);
        const int suffixWidth = normalFm.horizontalAdvance(suffix);
        if (suffixWidth < textRect.width() - 12) {
            const QRect suffixRect(rightEdge - suffixWidth + 1, textRect.y(), suffixWidth, textRect.height());
            painter->setFont(opt.font);
            painter->setPen(mutedTableTextColor(dark));
            painter->drawText(suffixRect, Qt::AlignRight | Qt::AlignVCenter, suffix);
            rightEdge -= suffixWidth;
        }
    }

    const int seedAvailWidth = std::max(0, rightEdge - textRect.left() + 1);
    if (seedAvailWidth > 0) {
        const QRect seedRect(textRect.left(), textRect.y(), seedAvailWidth, textRect.height());
        painter->setFont(seedFont);
        painter->setPen(seederStatusColor(seeders, dark));
        const QFontMetrics seedFm(seedFont);
        const QString elided = seedFm.elidedText(sText, Qt::ElideRight, seedAvailWidth);
        painter->drawText(seedRect, Qt::AlignRight | Qt::AlignVCenter, elided);
    }
    painter->restore();
}

} // namespace

TorrentResultDelegate::TorrentResultDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

QSize TorrentResultDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const {
    QSize sz = QStyledItemDelegate::sizeHint(option, index);
    sz.setHeight(std::max(sz.height(), option.fontMetrics.height() + 14));
    return sz;
}

void TorrentResultDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                                  const QModelIndex& index) const {
    const int semantic = resolveSemantic(index);
    const bool isVideoCol = (semantic == TorrentTableModel::SemanticVideoQuality);
    const bool isAudioCol = (semantic == TorrentTableModel::SemanticAudioQuality);
    const bool isSeedersCol = (semantic == TorrentTableModel::SemanticSeeders);

    if (!isVideoCol && !isAudioCol && !isSeedersCol) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    const bool dark = (eTheme->getThemeMode() == ElaThemeType::Dark);

    if (isSeedersCol) {
        const QVariant seedersVar = index.data(TorrentTableModel::SeedersRole);
        if (!seedersVar.isValid()) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }
        const int seeders = seedersVar.toInt();
        const QVariant leechersVar = index.data(TorrentTableModel::LeechersRole);
        const int leechers = leechersVar.isValid() ? leechersVar.toInt() : -1;
        if (seeders < 0 && leechers < 0) {
            QStyledItemDelegate::paint(painter, option, index);
            return;
        }

        QStyleOptionViewItem opt = option;
        initStyleOption(&opt, index);
        opt.text.clear();

        const QStyle* style = opt.widget != nullptr ? opt.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

        paintSeedersCell(painter, opt, seeders, leechers, dark);
        return;
    }

    const QString text = index.data(Qt::DisplayRole).toString();
    if (text.isEmpty() || text == emDash()) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    opt.text.clear();

    const QStyle* style = opt.widget != nullptr ? opt.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

    bool drawPill = false;
    PillColors pill{};

    if (isVideoCol) {
        const int score = index.data(TorrentTableModel::VideoScoreRole).toInt();
        if (score >= 4000) {
            drawPill = true;
            pill = video4kPillColors(dark);
        } else if (score >= 2000) {
            drawPill = true;
            pill = video1080pPillColors(dark);
        }
    } else if (isAudioCol) {
        const int score = index.data(TorrentTableModel::AudioScoreRole).toInt();
        if (score >= 3200) {
            drawPill = true;
            pill = audioHighResPillColors(dark);
        }
    }

    if (!drawPill) {
        paintPlainMutedCell(painter, opt, text, Qt::AlignCenter, dark);
        return;
    }

    paintPillBadge(painter, opt.rect, text, pill.background, pill.foreground, opt.font);
}

} // namespace btsearcher
