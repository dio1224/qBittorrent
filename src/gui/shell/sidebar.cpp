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

#include "sidebar.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTimer>
#include <QToolTip>

#include "base/global.h"
#include "controls.h"
#include "shellstyle.h"

using namespace std::chrono_literals;

namespace
{
    const int ROW_HEIGHT = 30;
    const int HEADING_HEIGHT = 34;
    const int EDGE = 9;
}

bool Sidebar::Row::operator==(const Row &other) const
{
    return (id == other.id) && (name == other.name) && (detail == other.detail) && (symbol == other.symbol) && (icon.cacheKey() == other.icon.cacheKey())
        && (tint == other.tint) && (tip == other.tip) && (depth == other.depth) && (isHeading == other.isHeading) && (isFolded == other.isFolded)
        && (isChosen == other.isChosen) && (isBusy == other.isBusy) && (canClose == other.canClose);
}

Sidebar::Sidebar(QWidget *parent)
    : QAbstractScrollArea(parent)
    , m_spin {new QTimer(this)}
{
    setObjectName(u"sidebar"_s);
    setFrameShape(QFrame::NoFrame);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_MacShowFocusRect, false);
    setAutoFillBackground(false);
    viewport()->setAutoFillBackground(false);
    viewport()->setMouseTracking(true);
    verticalScrollBar()->setSingleStep(ROW_HEIGHT);
    setAccessibleName(tr("Sidebar"));
    m_change.onChange([this](double) { viewport()->update(); });
    m_change.onDone([this] { m_leaving.clear(); });
    m_spin->setInterval(90ms);
    connect(m_spin, &QTimer::timeout, this, [this]
    {
        ++m_turn;
        viewport()->update();
    });
}

int Sidebar::heightOf(const int index) const
{
    return m_rows[index].isHeading ? ((index == 0) ? (HEADING_HEIGHT - 6) : HEADING_HEIGHT) : ROW_HEIGHT;
}

double Sidebar::now(const double from, const double to) const
{
    return from + ((to - from) * m_change.now());
}

void Sidebar::setRows(const QList<Row> &rows)
{
    if (rows == m_rows)
        return;

    const auto chosenOf = [](const QList<Row> &list)
    {
        const auto iter = std::ranges::find_if(list, &Row::isChosen);
        return (iter == list.cend()) ? QString() : iter->id;
    };
    const QString before = chosenOf(m_rows);
    const auto ids = [](const QList<Row> &list)
    {
        QStringList result;
        for (const Row &row : list)
            result.append(row.id);
        return result;
    };
    const bool isSameOrder = (ids(rows) == ids(m_rows));
    if (isSameOrder)
    {
        m_rows = rows;
    }
    else
    {
        // everything starts from where it is at this moment
        QHash<QString, Place> from;
        for (auto iter = m_to.cbegin(); iter != m_to.cend(); ++iter)
        {
            const Place before = m_from.value(iter.key(), *iter);
            from.insert(iter.key(), {.y = now(before.y, iter->y), .opacity = now(before.opacity, iter->opacity)});
        }
        QList<Row> leaving;
        for (const Row &row : asConst(m_rows))
        {
            if (std::ranges::none_of(rows, [&row](const Row &other) { return other.id == row.id; }))
                leaving.append(row);
        }
        const bool isFirst = m_rows.isEmpty();
        m_rows = rows;
        place();
        m_leaving = leaving;
        for (const Row &row : asConst(m_leaving))
            m_to.insert(row.id, {.y = from.value(row.id).y, .opacity = 0});
        for (const Row &row : asConst(m_rows))
        {
            if (!from.contains(row.id))
                from.insert(row.id, {.y = (m_to.value(row.id).y - 8), .opacity = 0});
        }
        m_from = from;
        m_change.set(isFirst ? 1 : 0);
        if (isFirst)
            m_leaving.clear();
        m_change.go(1, 280);
    }
    const bool isBusy = std::ranges::any_of(asConst(m_rows), &Row::isBusy);
    if (isBusy && !m_spin->isActive())
        m_spin->start();
    else if (!isBusy)
        m_spin->stop();
    if (const QString chosen = chosenOf(m_rows); !chosen.isEmpty() && (chosen != before))
        reveal(chosen);
    viewport()->update();
}

void Sidebar::place()
{
    m_to.clear();
    double y = 2;
    for (int i = 0; i < m_rows.size(); ++i)
    {
        m_to.insert(m_rows[i].id, {.y = y, .opacity = 1});
        y += heightOf(i);
    }
    m_height = y + 10;
    updateBar();
}

void Sidebar::updateBar()
{
    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setRange(0, std::max(0, static_cast<int>(m_height) - viewport()->height()));
}

double Sidebar::yOf(const int index) const
{
    const Place to = m_to.value(m_rows[index].id);
    const Place from = m_from.value(m_rows[index].id, to);
    return now(from.y, to.y) - verticalScrollBar()->value();
}

QList<std::pair<QString, QRect>> Sidebar::places() const
{
    QList<std::pair<QString, QRect>> list;
    for (int i = 0; i < m_rows.size(); ++i)
        list.append({m_rows[i].name, QRect(0, static_cast<int>(yOf(i)), viewport()->width(), heightOf(i))});
    return list;
}

int Sidebar::at(const QPoint &pos) const
{
    for (int i = 0; i < m_rows.size(); ++i)
    {
        const double y = yOf(i);
        if ((pos.y() >= y) && (pos.y() < (y + heightOf(i))))
            return i;
    }
    return -1;
}

QRect Sidebar::closeRect(const int index) const
{
    return {(viewport()->width() - EDGE - 26), static_cast<int>(yOf(index)), 24, ROW_HEIGHT};
}

void Sidebar::reveal(const QString &id)
{
    const auto iter = m_to.constFind(id);
    if (iter == m_to.cend())
        return;
    const int top = static_cast<int>(iter->y);
    const int value = verticalScrollBar()->value();
    // clear of the soft edge as well
    if (top < (value + 6))
        verticalScrollBar()->setValue(top - 16);
    else if ((top + ROW_HEIGHT) > (value + viewport()->height() - 6))
        verticalScrollBar()->setValue(top + ROW_HEIGHT + 16 - viewport()->height());
}

void Sidebar::paintRow(QPainter &painter, const Row &row, const double y, const int height, const double opacity, const bool isHovered, const bool isCloseHovered) const
{
    painter.setOpacity(opacity);
    const QPalette &palette = this->palette();
    const int width = viewport()->width();
    const QRectF whole {static_cast<qreal>(EDGE), y, static_cast<qreal>(width - (2 * EDGE)), static_cast<qreal>(height)};

    if (row.isHeading)
    {
        const QFont font = Shell::font(11.5, QFont::DemiBold);
        painter.setFont(font);
        painter.setPen(Shell::quiet(palette));
        const QRectF words {(whole.left() + 9), (whole.bottom() - 24), (whole.width() - 32), 20};
        painter.drawText(words, (Qt::AlignLeft | Qt::AlignVCenter), painter.fontMetrics().elidedText(row.name, Qt::ElideRight, static_cast<int>(words.width())));
        if (isHovered || row.isFolded)
            Symbols::paint(&painter, QRectF((whole.right() - 22), (whole.bottom() - 24), 14, 20), (row.isFolded ? u"chevron.right"_s : u"chevron.down"_s), 9.5, Shell::quiet(palette), 700);
        return;
    }

    if (row.isChosen)
    {
        const bool isKeyboard = hasFocus() && isActiveWindow();
        painter.setPen(Qt::NoPen);
        painter.setBrush(Shell::faded(Shell::ink(palette), (Shell::isDark(palette) ? (isKeyboard ? 0.17 : 0.12) : (isKeyboard ? 0.12 : 0.085))));
        painter.drawRoundedRect(whole.adjusted(0, 0.5, 0, -0.5), 9, 9);
    }

    const double left = whole.left() + 9 + (row.depth * 15);
    const QRectF sign {left, y, 18, static_cast<qreal>(height)};
    if (!row.symbol.isEmpty())
        Symbols::paint(&painter, sign, row.symbol, 13.5, Symbols::color(row.tint, palette), 500);
    else if (!row.icon.isNull())
        row.icon.paint(&painter, QRect(static_cast<int>(sign.left() + 1), static_cast<int>(y + ((height - 16) / 2)), 16, 16));

    double right = whole.right() - 9;
    if (row.canClose && isHovered)
    {
        Symbols::paint(&painter, QRectF((whole.right() - 26), y, 20, height), u"xmark.circle.fill"_s, 12.5, (isCloseHovered ? Shell::quiet(palette) : Shell::faint(palette)), 500);
        right = whole.right() - 28;
    }
    else if (row.isBusy)
    {
        Shell::paintWheel(&painter, QPointF((whole.right() - 15), (y + (height / 2.0))), 6, Shell::ink(palette), m_turn);
        right = whole.right() - 26;
    }
    else if (!row.detail.isEmpty())
    {
        painter.setFont(Shell::figures(Shell::font(12)));
        painter.setPen(Shell::faded(Shell::ink(palette), 0.45));
        const int wide = painter.fontMetrics().horizontalAdvance(row.detail);
        painter.drawText(QRectF((right - wide - 2), y, (wide + 2), height), (Qt::AlignRight | Qt::AlignVCenter), row.detail);
        right -= wide + 8;
    }
    painter.setFont(Shell::font(13, (row.isChosen ? QFont::Medium : QFont::Normal)));
    painter.setPen(Shell::ink(palette));
    const double from = left + 25;
    painter.drawText(QRectF(from, y, (right - from), height), (Qt::AlignLeft | Qt::AlignVCenter)
        , painter.fontMetrics().elidedText(row.name, Qt::ElideRight, static_cast<int>(right - from)));
}

void Sidebar::paintEvent(QPaintEvent *)
{
    QPainter painter {viewport()};
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const int offset = verticalScrollBar()->value();
    for (const Row &row : asConst(m_leaving))
    {
        const Place from = m_from.value(row.id);
        paintRow(painter, row, (from.y - offset), (row.isHeading ? HEADING_HEIGHT : ROW_HEIGHT), (from.opacity * (1 - m_change.now())), false, false);
    }
    for (int i = 0; i < m_rows.size(); ++i)
    {
        const Row &row = m_rows[i];
        const double y = yOf(i);
        const int height = heightOf(i);
        if (((y + height) < 0) || (y > viewport()->height()))
            continue;
        const double opacity = now(m_from.value(row.id, {.y = 0, .opacity = 1}).opacity, 1);
        paintRow(painter, row, y, height, opacity, (row.id == m_hovered), m_isCloseHovered);
    }
    painter.setOpacity(1);

    // what scrolls away gets softer first
    const QColor ground = Shell::sidebar(palette());
    const auto fade = [&painter, &ground, this](const bool isTop)
    {
        const double y = isTop ? 0 : (viewport()->height() - 14.0);
        QLinearGradient gradient {0, y, 0, (y + 14)};
        gradient.setColorAt((isTop ? 0 : 1), ground);
        gradient.setColorAt((isTop ? 1 : 0), Shell::faded(ground, 0));
        painter.fillRect(QRectF(0, y, viewport()->width(), 14), gradient);
    };
    if (offset > 0)
        fade(true);
    if (offset < verticalScrollBar()->maximum())
        fade(false);

    if (m_isWarm && (verticalScrollBar()->maximum() > 0))
    {
        const double high = viewport()->height() - 8.0;
        const double length = std::max(30.0, ((high * viewport()->height()) / m_height));
        painter.setPen(Qt::NoPen);
        painter.setBrush(Shell::faded(Shell::ink(palette()), 0.26));
        painter.drawRoundedRect(QRectF((viewport()->width() - 7.0), (4 + (((high - length) * offset) / verticalScrollBar()->maximum())), 5, length), 2.5, 2.5);
    }
}

bool Sidebar::viewportEvent(QEvent *event)
{
    switch (event->type())
    {
    case QEvent::Enter:
        m_isWarm = true;
        viewport()->update();
        break;
    case QEvent::Leave:
        m_isWarm = false;
        m_hovered.clear();
        viewport()->update();
        break;
    case QEvent::ToolTip:
        {
            const auto *help = static_cast<QHelpEvent *>(event);
            const int index = at(help->pos());
            QToolTip::showText(help->globalPos(), ((index >= 0) ? m_rows[index].tip : QString()), this);
        }
        return true;
    default:
        break;
    }
    return QAbstractScrollArea::viewportEvent(event);
}

void Sidebar::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint pos = event->position().toPoint();
    const int index = at(pos);
    const QString id = (index >= 0) ? m_rows[index].id : QString();
    const bool isClose = (index >= 0) && m_rows[index].canClose && closeRect(index).contains(pos);
    if ((id != m_hovered) || (isClose != m_isCloseHovered))
    {
        m_hovered = id;
        m_isCloseHovered = isClose;
        viewport()->update();
    }
}

void Sidebar::mousePressEvent(QMouseEvent *event)
{
    const int index = at(event->position().toPoint());
    m_pressed.clear();
    if ((index < 0) || (event->button() != Qt::LeftButton))
        return;
    const Row &row = m_rows[index];
    m_isClosePressed = row.canClose && closeRect(index).contains(event->position().toPoint());
    m_pressed = row.id;
    if (!m_isClosePressed && !row.isHeading)
        emit activated(QString(row.id), event->modifiers());
}

void Sidebar::mouseReleaseEvent(QMouseEvent *event)
{
    const QPoint pos = event->position().toPoint();
    const int index = at(pos);
    if (index < 0)
        return;
    const Row row = m_rows[index];
    // as with the tabs of a browser
    if ((event->button() == Qt::MiddleButton) && row.canClose)
        return void (emit closeRequested(row.id));
    if ((event->button() != Qt::LeftButton) || (row.id != m_pressed))
        return;
    if (row.isHeading)
        emit foldRequested(row.id);
    else if (m_isClosePressed && closeRect(index).contains(pos))
        emit closeRequested(row.id);
}

void Sidebar::contextMenuEvent(QContextMenuEvent *event)
{
    const int index = at(event->pos());
    emit menuRequested(((index >= 0) ? QString(m_rows[index].id) : QString()), event->globalPos());
}

void Sidebar::keyPressEvent(QKeyEvent *event)
{
    const auto chosen = std::ranges::find_if(asConst(m_rows), &Row::isChosen);
    const int now = (chosen == m_rows.cend()) ? -1 : static_cast<int>(std::distance(m_rows.cbegin(), chosen));
    if ((event->key() == Qt::Key_Up) || (event->key() == Qt::Key_Down))
    {
        const int step = (event->key() == Qt::Key_Up) ? -1 : 1;
        for (int i = now + step; (i >= 0) && (i < m_rows.size()); i += step)
        {
            if (m_rows[i].isHeading)
                continue;
            const QString id = m_rows[i].id;
            emit activated(id, Qt::NoModifier);
            reveal(id);
            return;
        }
        return;
    }
    if (((event->key() == Qt::Key_Delete) || (event->key() == Qt::Key_Backspace)) && (now >= 0) && m_rows[now].canClose)
        return void (emit closeRequested(QString(m_rows[now].id)));
    QAbstractScrollArea::keyPressEvent(event);
}

void Sidebar::focusInEvent(QFocusEvent *event)
{
    QAbstractScrollArea::focusInEvent(event);
    viewport()->update();
}

void Sidebar::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateBar();
    // what's chosen stays in sight when the window gets lower
    if (event->size().height() < event->oldSize().height())
    {
        const auto chosen = std::ranges::find_if(asConst(m_rows), &Row::isChosen);
        const auto place = (chosen == m_rows.cend()) ? m_to.cend() : m_to.constFind(chosen->id);
        if ((place != m_to.cend()) && ((place->y + ROW_HEIGHT - verticalScrollBar()->value()) <= event->oldSize().height()))
            reveal(chosen->id);
    }
}
