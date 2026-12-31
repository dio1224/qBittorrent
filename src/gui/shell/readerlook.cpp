/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2026  Diossley Rodriguez
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.
 *
 * In addition, as a special exception, the copyright holders give permission to
 * link this program with the OpenSSL project's "OpenSSL" library (or with
 * modified versions of it that use the same license as the "OpenSSL" library),
 * and distribute the linked executables. You must obey the GNU General Public
 * License in all respects for all of the code used other than "OpenSSL".  If you
 * modify file(s), you may extend this exception to your version of the file(s),
 * but you are not obligated to do so. If you do not wish to do so, delete this
 * exception statement from your version.
 */

#include "readerlook.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QDateTime>
#include <QEvent>
#include <QLocale>
#include <QPainter>
#include <QRegularExpression>

#include "base/global.h"
#include "base/rss/rss_article.h"
#include "base/rss/rss_feed.h"
#include "shellstyle.h"

namespace
{
    const int LEFT = 14;

    // What a row is drawn on: the selection, or nothing
    void paintGround(QPainter *painter, const QStyleOptionViewItem &option)
    {
        const QStyle *style = option.widget ? option.widget->style() : QApplication::style();
        style->drawPrimitive(QStyle::PE_PanelItemViewItem, &option, painter, option.widget);
    }

    bool isLit(const QStyleOptionViewItem &option)
    {
        return option.state.testFlag(QStyle::State_Selected) && option.state.testFlag(QStyle::State_Active);
    }

    class Follower final : public QObject
    {
    public:
        Follower(QWidget *cover, QWidget *under)
            : QObject(cover)
            , m_cover {cover}
            , m_under {under}
        {
            under->installEventFilter(this);
            place();
        }

    private:
        bool eventFilter(QObject *watched, QEvent *event) override
        {
            if ((watched == m_under) && ((event->type() == QEvent::Resize) || (event->type() == QEvent::Move) || (event->type() == QEvent::Show)))
                place();
            return QObject::eventFilter(watched, event);
        }

        void place()
        {
            if (m_under)
                m_cover->setGeometry((m_cover->parentWidget() == m_under) ? m_under->rect() : m_under->geometry());
        }

        QWidget *m_cover = nullptr;
        QPointer<QWidget> m_under;
    };
}

// ---- Feeds

void FeedRows::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem row {option};
    initStyleOption(&row, index);
    paintGround(painter, row);

    static const QRegularExpression counted {uR"(^(.*)  \((\d+)\)$)"_s, QRegularExpression::DotMatchesEverythingOption};
    QString name = row.text;
    QString count;
    if (const QRegularExpressionMatch match = counted.match(name); match.hasMatch())
    {
        name = match.captured(1);
        if (match.capturedView(2) != u"0")
            count = match.captured(2);
    }

    painter->save();
    const QColor ink = isLit(option) ? QColor(Qt::white) : Shell::ink(option.palette);
    const QRect area = option.rect.adjusted(4, 0, -LEFT, 0);
    row.icon.paint(painter, QRect((area.left() + 2), (area.center().y() - 7), 16, 16), Qt::AlignCenter, (isLit(option) ? QIcon::Selected : QIcon::Normal));
    int right = area.right();
    if (!count.isEmpty())
    {
        painter->setFont(Shell::figures(Shell::font(12)));
        painter->setPen(Shell::faded(ink, (isLit(option) ? 0.85 : 0.5)));
        const int wide = painter->fontMetrics().horizontalAdvance(count);
        painter->drawText(QRect((right - wide), area.top(), (wide + 1), area.height()), (Qt::AlignRight | Qt::AlignVCenter), count);
        right -= wide + 8;
    }
    painter->setFont(Shell::font(13));
    painter->setPen(ink);
    const int left = area.left() + 26;
    painter->drawText(QRect(left, area.top(), (right - left), area.height()), (Qt::AlignLeft | Qt::AlignVCenter), painter->fontMetrics().elidedText(name, Qt::ElideRight, (right - left)));
    painter->restore();
}

QSize FeedRows::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    return {QStyledItemDelegate::sizeHint(option, index).width(), 30};
}

// ---- Articles

void ArticleRows::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem row {option};
    initStyleOption(&row, index);
    paintGround(painter, row);
    const auto *article = index.data(Qt::UserRole).value<RSS::Article *>();
    if (!article)
        return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    const bool isSelected = isLit(option);
    const QColor ink = isSelected ? QColor(Qt::white) : Shell::ink(option.palette);
    const QColor quiet = isSelected ? QColor(255, 255, 255, 200) : Shell::quiet(option.palette);
    const QRect area = option.rect.adjusted((LEFT + 14), 7, -(LEFT + 4), -7);
    if (!article->isRead())
    {
        painter->setPen(Qt::NoPen);
        painter->setBrush(isSelected ? QColor(Qt::white) : Shell::accent(option.palette));
        painter->drawEllipse(QRectF((option.rect.left() + LEFT), (area.top() + 4.5), 8, 8));
    }

    const QString date = Shell::whenever(article->date());
    painter->setFont(Shell::figures(Shell::font(11)));
    painter->setPen(quiet);
    const int wide = painter->fontMetrics().horizontalAdvance(date);
    painter->drawText(QRect((area.right() - wide), area.top(), (wide + 1), 17), (Qt::AlignRight | Qt::AlignVCenter), date);
    const QString from = article->feed()->title().isEmpty() ? article->feed()->name() : article->feed()->title();
    painter->setFont(Shell::font(11.5));
    painter->drawText(QRect(area.left(), (area.bottom() - 15), area.width(), 16), (Qt::AlignLeft | Qt::AlignVCenter), painter->fontMetrics().elidedText(from, Qt::ElideRight, area.width()));

    painter->setFont(Shell::font(13, (article->isRead() ? QFont::Normal : QFont::DemiBold)));
    painter->setPen(ink);
    const int room = area.width() - wide - 10;
    painter->drawText(QRect(area.left(), area.top(), room, 17), (Qt::AlignLeft | Qt::AlignVCenter), painter->fontMetrics().elidedText(article->title().simplified(), Qt::ElideRight, room));

    const auto *view = qobject_cast<const QAbstractItemView *>(option.widget);
    if (view && !option.state.testFlag(QStyle::State_Selected) && !view->selectionModel()->isSelected(index.siblingAtRow(index.row() + 1)))
        painter->fillRect(QRectF(area.left(), (option.rect.bottom() + 0.5), (option.rect.right() - LEFT - area.left()), 0.5), Shell::line(option.palette));
    painter->restore();
}

QSize ArticleRows::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    Q_UNUSED(option)
    Q_UNUSED(index)
    return {120, 50};
}

// ---- Nothing there

Blank::Blank(QWidget *over)
    : QWidget(over)
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setFocusPolicy(Qt::NoFocus);
    hide();
    Shell::layOver(this, over);
}

void Blank::setText(const QString &text)
{
    m_text = text;
    setAccessibleName(text);
    setVisible(!text.isEmpty());
    if (!text.isEmpty())
        raise();
    update();
}

void Blank::paintEvent(QPaintEvent *)
{
    QPainter painter {this};
    painter.setFont(Shell::font(17, QFont::Medium));
    painter.setPen(Shell::faint(palette()));
    painter.drawText(rect().adjusted(16, 0, -16, 0), (Qt::AlignCenter | Qt::TextWordWrap), m_text);
}

void Shell::layOver(QWidget *cover, QWidget *under)
{
    new Follower(cover, under);
}

QString Shell::whenever(const QDateTime &date)
{
    if (!date.isValid())
        return {};
    const QDateTime local = date.toLocalTime();
    const QDate today = QDate::currentDate();
    const QLocale locale;
    if (local.date() == today)
        return locale.toString(local.time(), QLocale::ShortFormat);
    if (local.date().addDays(1) == today)
        return QCoreApplication::translate("Shell", "Yesterday");
    if (local.date().year() == today.year())
        return locale.toString(local.date(), u"MMM d"_s);
    return locale.toString(local.date(), QLocale::ShortFormat);
}
