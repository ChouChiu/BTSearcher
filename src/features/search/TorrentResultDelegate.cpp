// SPDX-License-Identifier: AGPL-3.0-or-later

#include "features/search/TorrentResultDelegate.h"

#include "features/search/TorrentTableModel.h"
#include "shared/domain/TorrentResult.h"

#include <QApplication>
#include <QPainter>
#include <QPalette>
#include <QStyle>

namespace btsearcher {
namespace {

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
    const int pillHeight = std::min(cellRect.height() - 6, fm.height() + 4);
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

} // namespace

TorrentResultDelegate::TorrentResultDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

QSize TorrentResultDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const {
    QSize sz = QStyledItemDelegate::sizeHint(option, index);
    sz.setHeight(std::max(sz.height(), option.fontMetrics.height() + 10));
    return sz;
}

void TorrentResultDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option,
                                  const QModelIndex& index) const {
    const int col = index.column();
    const bool isQualityCol = (col == TorrentTableModel::ColVideoQuality || col == TorrentTableModel::ColAudioQuality);

    if (!isQualityCol) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    const QString text = index.data(Qt::DisplayRole).toString();
    if (text.isEmpty() || text == QStringLiteral("\u2014")) {
        QStyledItemDelegate::paint(painter, option, index);
        return;
    }

    QStyleOptionViewItem opt = option;
    initStyleOption(&opt, index);
    opt.text.clear();

    const QStyle* style = opt.widget != nullptr ? opt.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &opt, painter, opt.widget);

    const bool selected = (opt.state & QStyle::State_Selected) != 0;
    const QPalette& pal = opt.palette;
    const bool dark = pal.color(QPalette::Window).lightness() < 128;

    QColor bg;
    QColor fg;
    if (selected) {
        bg = pal.color(QPalette::HighlightedText);
        bg.setAlpha(45);
        fg = pal.color(QPalette::HighlightedText);
    } else if (col == TorrentTableModel::ColVideoQuality) {
        const int score = index.data(TorrentTableModel::VideoScoreRole).toInt();
        if (score >= 4000) {
            bg = dark ? QColor(56, 189, 248, 48) : QColor(2, 132, 199, 28);
            fg = dark ? QColor(125, 211, 252) : QColor(3, 105, 161);
        } else if (score >= 2000) {
            bg = dark ? QColor(74, 222, 128, 42) : QColor(22, 163, 74, 26);
            fg = dark ? QColor(134, 239, 172) : QColor(21, 128, 61);
        } else {
            bg = pal.color(QPalette::Mid);
            bg.setAlpha(dark ? 60 : 45);
            fg = pal.color(QPalette::Text);
        }
    } else {
        const int score = index.data(TorrentTableModel::AudioScoreRole).toInt();
        if (score >= 3200) {
            bg = dark ? QColor(192, 132, 252, 48) : QColor(147, 51, 234, 26);
            fg = dark ? QColor(216, 180, 254) : QColor(126, 34, 206);
        } else {
            bg = pal.color(QPalette::Mid);
            bg.setAlpha(dark ? 60 : 45);
            fg = pal.color(QPalette::Text);
        }
    }

    paintPillBadge(painter, opt.rect, text, bg, fg, opt.font);
}

} // namespace btsearcher
