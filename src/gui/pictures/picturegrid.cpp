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

#include "picturegrid.h"

#include <algorithm>
#include <cmath>

#include <QApplication>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QTextLayout>
#include <QToolTip>
#include <QWheelEvent>

#include "base/global.h"
#include "base/utils/compare.h"
#include "gui/shell/shellstyle.h"
#include "pictures.h"
#include "tilepictures.h"

namespace
{
    const int EDGE = 16;            // around all of it
    const int PAD = 7;              // around one tile, inside of what's lit up when it's selected
    const int HEADLINE = 34;

    QColor withAlpha(QColor color, const double alpha)
    {
        color.setAlphaF(static_cast<float>(color.alphaF() * alpha));
        return color;
    }

    // Release names have no spaces: they may break after a dot
    QString breakable(QString text)
    {
        return text.replace(u'.', u".\u200B"_s).replace(u'_', u"_\u200B"_s);
    }

    void paintLines(QPainter *painter, const QRect &rect, const QFont &font, const QString &text, const int most, const bool isCentered)
    {
        const QFontMetrics metrics {font};
        const QString shown = breakable(text);
        QTextLayout layout {shown, font};
        QTextOption wrap;
        wrap.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(wrap);
        layout.beginLayout();
        QStringList lines;
        int from = 0;
        while (lines.size() < most)
        {
            QTextLine line = layout.createLine();
            if (!line.isValid())
                break;
            line.setLineWidth(rect.width());
            const bool isLast = (lines.size() == (most - 1));
            lines.append(isLast ? metrics.elidedText(shown.mid(from).remove(u'\u200B'), Qt::ElideMiddle, rect.width())
                : shown.mid(from, line.textLength()).remove(u'\u200B').trimmed());
            from += line.textLength();
        }
        layout.endLayout();
        painter->setFont(font);
        int y = rect.top();
        for (const QString &line : asConst(lines))
        {
            painter->drawText(QRect(rect.left(), y, rect.width(), metrics.height()), ((isCentered ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignVCenter), line);
            y += metrics.height();
        }
    }
}

PictureGrid::PictureGrid(PictureList *pictures, const int column, const bool isStrip, QWidget *parent)
    : QAbstractItemView(parent)
    , m_pictures {pictures}
    , m_column {column}
    , m_isStrip {isStrip}
{
    setFrameShape(QFrame::NoFrame);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setHorizontalScrollBarPolicy(isStrip ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(isStrip ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    setAttribute(Qt::WA_MacShowFocusRect, false);
    viewport()->setMouseTracking(true);
    viewport()->setAttribute(Qt::WA_Hover, false);
    connect(TilePictures::instance(), &TilePictures::ready, viewport(), qOverload<>(&QWidget::update));
    connect(Pictures::instance(), &Pictures::pageChanged, viewport(), qOverload<>(&QWidget::update));
    connect(Pictures::instance(), &Pictures::torrentChanged, viewport(), qOverload<>(&QWidget::update));
    connect(pictures, &PictureList::currentChanged, viewport(), qOverload<>(&QWidget::update));
    connect(pictures->swipe(), &PictureSwipe::moved, viewport(), qOverload<>(&QWidget::update));
}

void PictureGrid::setTiles(const TileOf &tileOf)
{
    m_tileOf = tileOf;
    later();
}

void PictureGrid::setGroups(const PlaceOf &placeOf)
{
    m_placeOf = placeOf;
    m_folded.clear();
    later();
}

void PictureGrid::setShape(const Shape &shape)
{
    if (shape == m_shape)
        return;
    // what's in the middle stays in the middle
    layOut();
    const QRect seen {QPoint(horizontalOffset(), verticalOffset()), viewport()->size()};
    int row = currentIndex().row();
    if ((row < 0) || !placeOf(row).intersects(seen))
    {
        const QList<int> rows = rowsInView();
        row = rows.isEmpty() ? -1 : rows[rows.size() / 2];
    }
    const QPoint before = (row >= 0) ? (placeOf(row).center() - seen.topLeft()) : QPoint();
    m_shape = shape;
    later();
    layOut();
    updateGeometries();
    if (row < 0)
        return;
    const QPoint now = placeOf(row).center() - before;
    verticalScrollBar()->setValue(now.y());
    horizontalScrollBar()->setValue(now.x());
}

void PictureGrid::setEmptyText(const QString &text)
{
    m_emptyText = text;
}

void PictureGrid::setModel(QAbstractItemModel *model)
{
    if (this->model())
        disconnect(this->model(), nullptr, this, nullptr);
    QAbstractItemView::setModel(model);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &PictureGrid::later);
    connect(model, &QAbstractItemModel::rowsMoved, this, &PictureGrid::later);
    connect(model, &QAbstractItemModel::layoutChanged, this, &PictureGrid::later);
    later();
}

void PictureGrid::reset()
{
    QAbstractItemView::reset();
    later();
}

void PictureGrid::doItemsLayout()
{
    later();
    QAbstractItemView::doItemsLayout();
}

// ---- Where everything is

void PictureGrid::later()
{
    if (!m_isStale)
    {
        m_isStale = true;
        QMetaObject::invokeMethod(this, [this] { updateGeometries(); }, Qt::QueuedConnection);
    }
    viewport()->update();
}

QFont PictureGrid::titleFont() const
{
    QFont shown = font();
    if (m_shape.textSize > 0)
        shown.setPointSize(m_shape.textSize);
    shown.setWeight(QFont::Medium);
    return shown;
}

QFont PictureGrid::detailFont() const
{
    QFont shown = font();
    const double size = (m_shape.textSize > 0) ? m_shape.textSize : font().pointSizeF();
    shown.setPointSizeF(std::max(9.0, (size - 1.5)));
    return shown;
}

void PictureGrid::layOut() const
{
    if (!m_isStale)
        return;
    m_isStale = false;

    const int count = model() ? model()->rowCount(rootIndex()) : 0;
    const QSize picture = PictureRow::boxOf(m_shape.width);
    m_blocks.clear();
    m_places.assign(count, {-1, 0});

    if (m_isStrip)
    {
        m_tile = picture + QSize(8, 8);
        m_columns = std::max(1, count);
        m_stepX = m_tile.width() + 4;
        m_stepY = m_tile.height();
        Block all;
        all.rows.resize(count);
        for (int row = 0; row < count; ++row)
        {
            all.rows[row] = row;
            m_places[row] = {0, row};
        }
        const int width = (count * m_stepX) - 4;
        m_left = std::max(8, ((viewport()->width() - width) / 2));
        all.first = std::max(0, ((viewport()->height() - m_tile.height()) / 2));
        all.bottom = all.first + m_tile.height();
        m_blocks.append(all);
        m_all = {(width + 16), viewport()->height()};
        return;
    }

    // a tile
    const int titleLine = QFontMetrics(titleFont()).height();
    const int detailLine = QFontMetrics(detailFont()).height();
    const int words = (titleLine * 2) + (m_shape.isInfoShown ? ((detailLine * 2) + 3) : 0);
    m_tile = m_shape.isTextBeside
        ? QSize((picture.width() + 12 + std::max(170, picture.width())), std::max(picture.height(), words))
        : QSize(picture.width(), (picture.height() + 7 + words));
    m_tile += QSize((2 * PAD), (2 * PAD));

    // how many side by side. What's left over goes between them
    const int room = std::max(1, (viewport()->width() - (2 * EDGE) + (2 * PAD)));
    m_columns = std::max(1, ((room + m_shape.gap) / (m_tile.width() + m_shape.gap)));
    const int left = room - (m_columns * m_tile.width());
    const int between = (m_columns > 1) ? std::min((left / (m_columns - 1)), (m_shape.gap + (m_tile.width() / 3))) : 0;
    m_stepX = m_tile.width() + between;
    m_stepY = m_tile.height() + m_shape.gap;
    m_left = (EDGE - PAD) + std::max(0, ((room - ((m_columns * m_tile.width()) + ((m_columns - 1) * between))) / 2));

    // the groups
    if (!m_placeOf)
    {
        Block all;
        all.rows.resize(count);
        for (int row = 0; row < count; ++row)
            all.rows[row] = row;
        m_blocks.append(all);
    }
    else
    {
        QHash<QString, qsizetype> known;
        for (int row = 0; row < count; ++row)
        {
            const Place place = m_placeOf(model()->index(row, m_column, rootIndex()));
            qsizetype at = known.value(place.name, -1);
            if (at < 0)
            {
                at = m_blocks.size();
                known.insert(place.name, at);
                m_blocks.append({.name = place.name, .order = place.order, .rows = {}, .isFolded = m_folded.contains(place.name)});
            }
            m_blocks[at].rows.append(row);
        }
        const Utils::Compare::NaturalLessThan<Qt::CaseInsensitive> inOrder;
        std::ranges::stable_sort(m_blocks, [&inOrder](const Block &one, const Block &other)
        {
            return (one.order != other.order) ? (one.order < other.order) : inOrder(one.name, other.name);
        });
    }

    int y = m_placeOf ? 0 : (EDGE - PAD);
    for (int i = 0; i < m_blocks.size(); ++i)
    {
        Block &block = m_blocks[i];
        for (int k = 0; k < block.rows.size(); ++k)
            m_places[block.rows[k]] = {i, k};
        block.top = y;
        y += m_placeOf ? HEADLINE : 0;
        block.first = y + (m_placeOf ? 4 : 0);
        const int count = lines(block);
        y = block.first + ((count > 0) ? ((count * m_stepY) - m_shape.gap) : 0) + (m_placeOf ? (block.isFolded ? 0 : 12) : 0);
        block.bottom = y;
    }
    m_all = {viewport()->width(), (y + (EDGE - PAD))};
}

int PictureGrid::lines(const Block &block) const
{
    return block.isFolded ? 0 : ((static_cast<int>(block.rows.size()) + m_columns - 1) / m_columns);
}

QRect PictureGrid::placeOf(const int block, const int position) const
{
    const Block &in = m_blocks[block];
    if (in.isFolded)
        return {};
    return {QPoint((m_left + ((position % m_columns) * m_stepX)), (in.first + ((position / m_columns) * m_stepY))), m_tile};
}

QRect PictureGrid::placeOf(const int row) const
{
    layOut();
    if ((row < 0) || (row >= m_places.size()) || (m_places[row].first < 0))
        return {};
    return placeOf(m_places[row].first, m_places[row].second);
}

QRect PictureGrid::pictureIn(const QRect &tile) const
{
    const QSize picture = PictureRow::boxOf(m_shape.width);
    if (m_isStrip)
        return {(tile.topLeft() + QPoint(4, 4)), picture};
    const int top = m_shape.isTextBeside ? ((tile.height() - picture.height()) / 2) : PAD;
    return {(tile.topLeft() + QPoint(PAD, top)), picture};
}

int PictureGrid::blockAt(const int y) const
{
    const auto after = std::ranges::upper_bound(asConst(m_blocks), y, {}, &Block::top);
    return static_cast<int>(std::distance(m_blocks.cbegin(), after)) - 1;
}

int PictureGrid::rowAt(const QPoint &point) const
{
    layOut();
    const int at = m_isStrip ? 0 : blockAt(point.y());
    if ((at < 0) || (at >= m_blocks.size()))
        return -1;
    const Block &block = m_blocks[at];
    if (block.isFolded || (point.y() < block.first) || (point.x() < m_left))
        return -1;
    const int column = (point.x() - m_left) / m_stepX;
    const int line = (point.y() - block.first) / m_stepY;
    const int position = (line * m_columns) + column;
    if ((column >= m_columns) || (position >= block.rows.size()) || !placeOf(at, position).contains(point))
        return -1;
    return block.rows[position];
}

QRect PictureGrid::visualRect(const QModelIndex &index) const
{
    if (!index.isValid())
        return {};
    return placeOf(index.row()).translated(-horizontalOffset(), -verticalOffset());
}

QModelIndex PictureGrid::indexAt(const QPoint &point) const
{
    if (headlineAt(point) >= 0)
        return {};
    const int row = rowAt(point + QPoint(horizontalOffset(), verticalOffset()));
    return (row >= 0) ? model()->index(row, m_column, rootIndex()) : QModelIndex();
}

// The one that's on top stays in sight as long as its group does
int PictureGrid::headlineAt(const QPoint &pos) const
{
    layOut();
    if (!m_placeOf || m_blocks.isEmpty() || !viewport()->rect().contains(pos))
        return -1;
    const int offset = verticalOffset();
    const int floating = std::max(0, blockAt(offset));
    if (pos.y() < std::min(HEADLINE, (m_blocks[floating].bottom - offset)))
        return ((m_blocks[floating].top - offset) <= pos.y()) ? floating : -1;
    const int at = blockAt(pos.y() + offset);
    return ((at >= 0) && ((pos.y() + offset) < (m_blocks[at].top + HEADLINE))) ? at : -1;
}

int PictureGrid::horizontalOffset() const { return m_isStrip ? horizontalScrollBar()->value() : 0; }
int PictureGrid::verticalOffset() const { return m_isStrip ? 0 : verticalScrollBar()->value(); }
bool PictureGrid::isIndexHidden(const QModelIndex &) const { return false; }

void PictureGrid::updateGeometries()
{
    // the scroll bar takes some of the room, and then there may be a column less
    for (int i = 0; i < 2; ++i)
    {
        layOut();
        const QSize seen = viewport()->size();
        verticalScrollBar()->setPageStep(seen.height());
        verticalScrollBar()->setSingleStep(std::max(20, (m_stepY / 4)));
        verticalScrollBar()->setRange(0, (m_isStrip ? 0 : std::max(0, (m_all.height() - seen.height()))));
        horizontalScrollBar()->setPageStep(seen.width());
        horizontalScrollBar()->setSingleStep(std::max(20, (m_stepX / 2)));
        horizontalScrollBar()->setRange(0, (m_isStrip ? std::max(0, (m_all.width() - seen.width())) : 0));
        if (viewport()->size() == seen)
            break;
        m_isStale = true;
    }
    QAbstractItemView::updateGeometries();
    viewport()->update();
    emit scrolled();
}

void PictureGrid::resizeEvent(QResizeEvent *event)
{
    m_isStale = true;
    QAbstractItemView::resizeEvent(event);
    updateGeometries();
}

void PictureGrid::scrollContentsBy([[maybe_unused]] const int dx, [[maybe_unused]] const int dy)
{
    viewport()->update();
    emit scrolled();
}

void PictureGrid::scrollTo(const QModelIndex &index, const ScrollHint hint)
{
    if (!index.isValid())
        return;
    layOut();
    // it may be in a group that's folded away
    if (const int block = m_places.value(index.row(), {-1, 0}).first; (block >= 0) && m_blocks[block].isFolded)
        return;
    const QRect place = placeOf(index.row());
    const QRect seen {QPoint(horizontalOffset(), verticalOffset()), viewport()->size()};
    if (m_isStrip)
    {
        // the one that's on is in the middle
        horizontalScrollBar()->setValue(place.center().x() - (seen.width() / 2));
        return;
    }
    const int above = m_placeOf ? HEADLINE : 0;
    if (hint == PositionAtCenter)
        verticalScrollBar()->setValue(place.center().y() - (seen.height() / 2));
    else if ((hint == PositionAtTop) || (place.top() < (seen.top() + above)))
        verticalScrollBar()->setValue(place.top() - above - 4);
    else if ((hint == PositionAtBottom) || (place.bottom() > seen.bottom()))
        verticalScrollBar()->setValue(place.bottom() - seen.height() + 6);
}

QList<int> PictureGrid::rowsInView() const
{
    layOut();
    QList<int> rows;
    const QRect seen {QPoint(horizontalOffset(), verticalOffset()), viewport()->size()};
    if (m_isStrip)
    {
        for (int row = std::max(0, ((seen.left() - m_left) / m_stepX)); (row < m_places.size()) && ((m_left + (row * m_stepX)) < seen.right()); ++row)
            rows.append(row);
        return rows;
    }
    for (int i = std::max(0, blockAt(seen.top())); (i < m_blocks.size()) && (m_blocks[i].top <= seen.bottom()); ++i)
    {
        const Block &block = m_blocks[i];
        if (block.isFolded)
            continue;
        const int from = std::max(0, ((seen.top() - block.first) / m_stepY)) * m_columns;
        for (int k = from; k < block.rows.size(); ++k)
        {
            if (placeOf(i, k).top() > seen.bottom())
                break;
            rows.append(block.rows[k]);
        }
    }
    return rows;
}

int PictureGrid::stripHeight() const
{
    return PictureRow::boxOf(m_shape.width).height() + 8 + 14 + horizontalScrollBar()->sizeHint().height();
}

// ---- Changes in the list

void PictureGrid::dataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles)
{
    if (m_isStale || !isVisible())
        return;
    // it may belong to another group now
    if (m_placeOf)
    {
        for (int row = topLeft.row(); row <= std::min(bottomRight.row(), static_cast<int>(m_places.size() - 1)); ++row)
        {
            const int block = m_places[row].first;
            if ((block < 0) || (m_placeOf(model()->index(row, m_column, rootIndex())).name != m_blocks[block].name))
                return later();
        }
    }
    const QRect seen = viewport()->rect();
    for (int row = topLeft.row(); row <= bottomRight.row(); ++row)
    {
        if (const QRect rect = placeOf(row).translated(-horizontalOffset(), -verticalOffset()); rect.intersects(seen))
            viewport()->update(rect);
    }
    Q_UNUSED(roles);
}

void PictureGrid::rowsInserted(const QModelIndex &parent, const int start, const int end)
{
    QAbstractItemView::rowsInserted(parent, start, end);
    later();
}

void PictureGrid::rowsAboutToBeRemoved(const QModelIndex &parent, const int start, const int end)
{
    hover(-1, -1);
    QAbstractItemView::rowsAboutToBeRemoved(parent, start, end);
    later();
}

// ---- What's selected

QItemSelectionModel::SelectionFlags PictureGrid::selectionCommand(const QModelIndex &index, const QEvent *event) const
{
    // whole rows: that's what everything else goes by
    const QItemSelectionModel::SelectionFlags flags = QAbstractItemView::selectionCommand(index, event);
    return (flags == QItemSelectionModel::NoUpdate) ? flags : (flags | QItemSelectionModel::Rows);
}

void PictureGrid::setSelection(const QRect &rect, const QItemSelectionModel::SelectionFlags flags)
{
    if (!model() || !selectionModel())
        return;
    layOut();
    const QPoint offset {horizontalOffset(), verticalOffset()};
    QList<int> rows;
    if (m_isBanding)
    {
        const QRect band = rect.normalized().translated(offset);
        for (int i = 0; i < m_blocks.size(); ++i)
        {
            const Block &block = m_blocks[i];
            if (block.isFolded || (block.bottom < band.top()) || (block.first > band.bottom()))
                continue;
            const int from = std::max(0, ((band.top() - block.first) / m_stepY)) * m_columns;
            for (int k = from; k < block.rows.size(); ++k)
            {
                const QRect place = placeOf(i, k).adjusted(PAD, PAD, -PAD, -PAD);
                if (place.top() > band.bottom())
                    break;
                if (place.intersects(band))
                    rows.append(block.rows[k]);
            }
        }
    }
    else
    {
        // from the one to the other, in the order they're shown
        const int from = rowAt(rect.topLeft() + offset);
        const int to = rowAt(rect.bottomRight() + offset);
        if ((from >= 0) && (to >= 0))
        {
            auto first = m_places[from];
            auto last = m_places[to];
            if (last < first)
                std::swap(first, last);
            for (auto at = first; at <= last; )
            {
                const Block &block = m_blocks[at.first];
                if (!block.isFolded && (at.second < block.rows.size()))
                    rows.append(block.rows[at.second]);
                if (++at.second >= block.rows.size())
                    at = {(at.first + 1), 0};
                if (at.first >= m_blocks.size())
                    break;
            }
        }
        else if ((from >= 0) || (to >= 0))
        {
            rows.append(std::max(from, to));
        }
    }

    // neighbours go together: one range is quicker than hundreds
    std::ranges::sort(rows);
    QItemSelection selection;
    const int lastColumn = model()->columnCount(rootIndex()) - 1;
    for (qsizetype i = 0; i < rows.size(); )
    {
        qsizetype k = i;
        while (((k + 1) < rows.size()) && (rows[k + 1] == (rows[k] + 1)))
            ++k;
        selection.select(model()->index(rows[i], 0, rootIndex()), model()->index(rows[k], lastColumn, rootIndex()));
        i = k + 1;
    }
    selectionModel()->select(selection, flags);
}

QRegion PictureGrid::visualRegionForSelection(const QItemSelection &selection) const
{
    QRegion region;
    const QRect seen = viewport()->rect();
    const QList<int> rows = rowsInView();
    for (const int row : rows)
    {
        if (selection.contains(model()->index(row, m_column, rootIndex())))
            region += placeOf(row).translated(-horizontalOffset(), -verticalOffset()).intersected(seen);
    }
    return region;
}

QModelIndex PictureGrid::moveCursor(const CursorAction action, [[maybe_unused]] const Qt::KeyboardModifiers modifiers)
{
    layOut();
    if (m_places.isEmpty())
        return {};

    // only what can be seen
    const auto next = [this](int block, const int by)
    {
        do
        {
            block += by;
        }
        while ((block >= 0) && (block < m_blocks.size()) && (m_blocks[block].isFolded || m_blocks[block].rows.isEmpty()));
        return ((block >= 0) && (block < m_blocks.size())) ? block : -1;
    };
    const auto indexOf = [this](const int block, const int position)
    {
        return model()->index(m_blocks[block].rows[position], m_column, rootIndex());
    };
    const int firstBlock = next(-1, 1);
    const int lastBlock = next(static_cast<int>(m_blocks.size()), -1);
    if (firstBlock < 0)
        return {};

    const QModelIndex current = currentIndex();
    auto [block, position] = m_places.value(current.row(), {-1, 0});
    if (!current.isValid() || (block < 0) || m_blocks[block].isFolded)
        return indexOf(firstBlock, 0);

    const int count = static_cast<int>(m_blocks[block].rows.size());
    if ((action != MoveUp) && (action != MoveDown) && (action != MovePageUp) && (action != MovePageDown))
        m_column0 = -1;
    const int column = (m_column0 >= 0) ? m_column0 : (position % m_columns);
    const auto up = [&](const int times)
    {
        m_column0 = column;
        int line = position / m_columns;
        for (int i = 0; i < times; ++i)
        {
            if (line > 0)
            {
                --line;
            }
            else if (const int above = next(block, -1); above >= 0)
            {
                block = above;
                line = lines(m_blocks[block]) - 1;
            }
            else
            {
                break;
            }
        }
        return indexOf(block, std::min(((line * m_columns) + column), static_cast<int>(m_blocks[block].rows.size() - 1)));
    };
    const auto down = [&](const int times)
    {
        m_column0 = column;
        int line = position / m_columns;
        for (int i = 0; i < times; ++i)
        {
            if (line < (lines(m_blocks[block]) - 1))
            {
                ++line;
            }
            else if (const int below = next(block, 1); below >= 0)
            {
                block = below;
                line = 0;
            }
            else
            {
                break;
            }
        }
        return indexOf(block, std::min(((line * m_columns) + column), static_cast<int>(m_blocks[block].rows.size() - 1)));
    };
    const int page = std::max(1, (viewport()->height() / std::max(1, m_stepY)));

    switch (action)
    {
    case MoveLeft:
    case MovePrevious:
        if (position > 0)
            return indexOf(block, (position - 1));
        if (const int above = next(block, -1); above >= 0)
            return indexOf(above, static_cast<int>(m_blocks[above].rows.size() - 1));
        return current;
    case MoveRight:
    case MoveNext:
        if (position < (count - 1))
            return indexOf(block, (position + 1));
        if (const int below = next(block, 1); below >= 0)
            return indexOf(below, 0);
        return current;
    case MoveUp:
        return up(1);
    case MoveDown:
        return down(1);
    case MovePageUp:
        return up(page);
    case MovePageDown:
        return down(page);
    case MoveHome:
        return indexOf(firstBlock, 0);
    case MoveEnd:
        return indexOf(lastBlock, static_cast<int>(m_blocks[lastBlock].rows.size() - 1));
    }
    return current;
}

// ---- Keys and the mouse

void PictureGrid::keyPressEvent(QKeyEvent *event)
{
    switch (event->key())
    {
    case Qt::Key_Space:
    case Qt::Key_Escape:
        // a quick look, and closing it, is up to the list underneath
        event->ignore();
        return;
    case Qt::Key_Up:
    case Qt::Key_Down:
        if (m_isStrip)
        {
            emit turned((event->key() == Qt::Key_Up) ? -1 : 1);
            return;
        }
        break;
    default:
        break;
    }
    QAbstractItemView::keyPressEvent(event);
}

// Its pictures, when the mouse is on one
PictureSwipe::On PictureGrid::under(const QPoint &pos) const
{
    const QModelIndex index = m_isStrip ? QModelIndex() : indexAt(pos);
    if (!index.isValid() || !pictureIn(visualRect(index)).contains(pos))
        return {};
    const PictureList::Entry entry = m_pictures->entry(index);
    return {.key = entry.key, .count = static_cast<int>(entry.pictures.size()), .current = shownOf(index.row(), entry), .width = pictureIn(visualRect(index)).width()};
}

int PictureGrid::shownOf(const int row, const PictureList::Entry &entry) const
{
    // the mouse shows another one, unless this one was just moved with it
    const int last = std::max(0, (static_cast<int>(entry.pictures.size()) - 1));
    const bool isHovered = (m_hoveredPicture >= 0) && m_hovered.isValid() && (m_hovered.row() == row) && (m_pictures->swipe()->key() != entry.key);
    return std::clamp((isHovered ? m_hoveredPicture : m_pictures->current(entry.key)), 0, last);
}

void PictureGrid::mousePressEvent(QMouseEvent *event)
{
    if (const int headline = headlineAt(event->position().toPoint()); headline >= 0)
    {
        if (event->button() != Qt::LeftButton)
            return;
        const QString name = m_blocks[headline].name;
        if (!m_folded.remove(name))
            m_folded.insert(name);
        const int top = m_blocks[headline].top;
        const bool isFloating = top < verticalOffset();
        later();
        updateGeometries();
        if (isFloating)
            verticalScrollBar()->setValue(top);
        return;
    }
    const QPoint offset {horizontalOffset(), verticalOffset()};
    m_pressed = event->position().toPoint() + offset;
    m_isBanding = !m_isStrip && (event->button() == Qt::LeftButton) && !indexAt(event->position().toPoint()).isValid();
    m_band = {};
    m_column0 = -1;
    const bool isPlain = (event->button() == Qt::LeftButton) && (event->modifiers() == Qt::NoModifier);
    m_pictures->swipe()->press(event->position(), (isPlain ? under(event->position().toPoint()) : PictureSwipe::On()));
    QAbstractItemView::mousePressEvent(event);
}

void PictureGrid::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint pos = event->position().toPoint();
    if (event->buttons() == Qt::NoButton)
    {
        const int headline = headlineAt(pos);
        if (headline != m_hoveredHeadline)
        {
            m_hoveredHeadline = headline;
            viewport()->update();
        }
        const QModelIndex index = indexAt(pos);
        const QRect picture = index.isValid() ? pictureIn(visualRect(index)) : QRect();
        const PictureList::Entry entry = picture.contains(pos) ? m_pictures->entry(index) : PictureList::Entry();
        const int count = static_cast<int>(entry.pictures.size());
        if (entry.key != m_pictures->swipe()->key())
            m_pictures->swipe()->leave();
        // across a picture goes through all of them
        if (count > 0)
            hover(index.row(), std::clamp((((pos.x() - picture.left()) * count) / picture.width()), 0, (count - 1)));
        else
            hover(-1, -1);
        return;
    }
    // over the pictures the mouse only selects when it began beside them
    if (!m_isBanding)
    {
        if (event->buttons().testFlag(Qt::LeftButton))
            m_pictures->swipe()->move(event->position());
        return;
    }
    QAbstractItemView::mouseMoveEvent(event);
    m_band = QRect(m_pressed, (pos + QPoint(horizontalOffset(), verticalOffset()))).normalized();
    viewport()->update();
}

void PictureGrid::mouseReleaseEvent(QMouseEvent *event)
{
    m_pictures->swipe()->release();
    QAbstractItemView::mouseReleaseEvent(event);
    m_isBanding = false;
    if (!m_band.isNull())
    {
        m_band = {};
        viewport()->update();
    }
}

void PictureGrid::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (headlineAt(event->position().toPoint()) >= 0)
        return mousePressEvent(event);
    QAbstractItemView::mouseDoubleClickEvent(event);
}

void PictureGrid::wheelEvent(QWheelEvent *event)
{
    if (!m_isStrip && m_pictures->swipe()->wheel(event, under(event->position().toPoint())))
        return event->accept();
    if (!m_isStrip || (std::abs(event->angleDelta().x()) >= std::abs(event->angleDelta().y())))
        return QAbstractItemView::wheelEvent(event);
    // the strip only goes sideways
    const int by = event->pixelDelta().isNull() ? event->angleDelta().y() : event->pixelDelta().y();
    horizontalScrollBar()->setValue(horizontalScrollBar()->value() - by);
    event->accept();
}

bool PictureGrid::viewportEvent(QEvent *event)
{
    switch (event->type())
    {
    case QEvent::Leave:
        m_pictures->swipe()->leave();
        hover(-1, -1);
        m_hoveredHeadline = -1;
        break;
    case QEvent::ToolTip:
        {
            const auto *help = static_cast<QHelpEvent *>(event);
            const QModelIndex index = indexAt(help->pos());
            if (!index.isValid() || !m_tileOf)
            {
                QToolTip::hideText();
                return true;
            }
            const QRect tile = visualRect(index);
            QString text;
            if (pictureIn(tile).contains(help->pos()))
                text = m_pictures->hint(index);
            if (text.isEmpty())
            {
                const Tile shown = m_tileOf(index);
                QStringList parts {shown.title};
                if (m_isStrip || !m_shape.isInfoShown)
                    parts << shown.detail << shown.more;
                parts.removeAll(QString());
                text = parts.join(u'\n');
            }
            QToolTip::showText(help->globalPos(), text, viewport(), tile);
            return true;
        }
    default:
        break;
    }
    return QAbstractItemView::viewportEvent(event);
}

void PictureGrid::hover(const int row, const int picture)
{
    if ((m_hovered.row() == row) && (m_hoveredPicture == picture))
        return;
    const int before = m_hovered.row();
    if ((row >= 0) && (row != before))
    {
        // the others are about to be wanted; the last one asked for comes first
        const QList<Picture> pictures = m_pictures->entry(model()->index(row, m_column, rootIndex())).pictures;
        for (qsizetype i = pictures.size() - 1; i >= 0; --i)
        {
            if (Pictures::instance()->smallFile(pictures[i].small).isEmpty())
                Pictures::instance()->fetch(pictures[i].small);
        }
    }
    m_hovered = (row >= 0) ? model()->index(row, m_column, rootIndex()) : QModelIndex();
    m_hoveredPicture = picture;
    for (const int changed : {before, row})
    {
        if (changed >= 0)
            viewport()->update(placeOf(changed).translated(-horizontalOffset(), -verticalOffset()));
    }
}

// ---- What it looks like

void PictureGrid::paintEvent(QPaintEvent *event)
{
    layOut();
    QPainter painter {viewport()};
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
    const QPoint offset {horizontalOffset(), verticalOffset()};

    if (m_places.isEmpty() && !m_emptyText.isEmpty())
    {
        painter.setPen(palette().color(QPalette::PlaceholderText));
        painter.drawText(viewport()->rect(), Qt::AlignCenter, m_emptyText);
    }
    for (const int row : rowsInView())
    {
        if (const QRect rect = placeOf(row).translated(-offset); rect.intersects(event->rect()))
            paintTile(&painter, row, rect);
    }

    if (m_placeOf)
    {
        for (int i = std::max(0, blockAt(offset.y())); (i < m_blocks.size()) && ((m_blocks[i].top - offset.y()) < viewport()->height()); ++i)
            paintHeadline(&painter, m_blocks[i], (m_blocks[i].top - offset.y()));
        // the headline of the group that's on top stays, until the next one pushes it away
        if (const int first = blockAt(offset.y()); first >= 0)
        {
            const Block &block = m_blocks[first];
            if (block.top < offset.y())
                paintHeadline(&painter, block, std::min(0, (block.bottom - offset.y() - HEADLINE)));
        }
    }

    if (!m_band.isNull())
    {
        const QColor color = palette().color(QPalette::Active, QPalette::Accent);
        painter.setPen(QPen(withAlpha(color, 0.8), 1));
        painter.setBrush(withAlpha(color, 0.16));
        painter.drawRect(QRectF(m_band.translated(-offset)).adjusted(0.5, 0.5, -0.5, -0.5));
    }
}

void PictureGrid::paintHeadline(QPainter *painter, const Block &block, const int y) const
{
    const QRect rect {0, y, viewport()->width(), HEADLINE};
    const QColor ink = palette().color(QPalette::Text);
    painter->fillRect(rect, palette().color(QPalette::Base));       // what goes by under it would show through its words
    painter->setPen(QPen(withAlpha(ink, 0.14), 1));
    painter->drawLine(QPointF(EDGE, (rect.bottom() + 0.5)), QPointF((rect.right() - EDGE), (rect.bottom() + 0.5)));

    // the small arrow
    const bool isHovered = (m_hoveredHeadline >= 0) && (m_hoveredHeadline < m_blocks.size()) && (m_blocks[m_hoveredHeadline].name == block.name);
    painter->save();
    painter->translate((EDGE + 5), rect.center().y() + 1);
    if (!block.isFolded)
        painter->rotate(90);
    painter->setPen(QPen(withAlpha(ink, (isHovered ? 0.9 : 0.5)), 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(Qt::NoBrush);
    painter->drawPolyline(QPolygonF {{-1.8, -3.8}, {2.2, 0.0}, {-1.8, 3.8}});
    painter->restore();

    QFont bold = titleFont();
    bold.setWeight(QFont::DemiBold);
    painter->setFont(bold);
    painter->setPen(ink);
    const QFontMetrics metrics {bold};
    const QString name = metrics.elidedText(block.name, Qt::ElideRight, (rect.width() - 120));
    const int left = EDGE + 18;
    painter->drawText(QRect(left, rect.top(), (rect.width() - left), rect.height()), (Qt::AlignLeft | Qt::AlignVCenter), name);
    painter->setFont(detailFont());
    painter->setPen(withAlpha(ink, 0.5));
    painter->drawText(QRect((left + metrics.horizontalAdvance(name) + 9), (rect.top() + 1), 100, rect.height()), (Qt::AlignLeft | Qt::AlignVCenter), QString::number(block.rows.size()));
}

void PictureGrid::paintTile(QPainter *painter, const int row, const QRect &rect) const
{
    const QModelIndex index = model()->index(row, m_column, rootIndex());
    const bool isSelected = selectionModel() && selectionModel()->isSelected(index);
    const bool isCurrent = (currentIndex().row() == row);
    const bool isHovered = (m_hovered.row() == row);
    const bool isActive = hasFocus() || m_isStrip;
    const QColor ink = palette().color(QPalette::Active, QPalette::Text);
    const QColor accent = palette().color(QPalette::Active, QPalette::Accent);
    const Tile tile = m_tileOf ? m_tileOf(index) : Tile {.title = index.data().toString()};
    const PictureList::Entry entry = m_pictures->entry(index);

    if (isSelected || (m_isStrip && isCurrent))
    {
        QPainterPath plate;
        plate.addRoundedRect(QRectF(rect), 10, 10);
        painter->fillPath(plate, isActive ? withAlpha(accent, 0.24) : withAlpha(ink, 0.12));
    }
    else if (isHovered && !m_isStrip)
    {
        QPainterPath plate;
        plate.addRoundedRect(QRectF(rect), 10, 10);
        painter->fillPath(plate, withAlpha(ink, 0.05));
    }

    // the picture
    const QRect box = pictureIn(rect);
    const double round = std::clamp((box.width() / 20.0), 4.0, 11.0);
    QPainterPath frame;
    frame.addRoundedRect(QRectF(box), round, round);
    const int count = static_cast<int>(entry.pictures.size());
    const int chosen = std::clamp(m_pictures->current(entry.key), 0, std::max(0, (count - 1)));
    const PictureSwipe *swipe = m_pictures->swipe();
    const bool isMoving = !m_isStrip && (count > 1) && swipe->isMoving(entry.key);
    const double position = isMoving ? std::clamp(swipe->position(), 0.0, static_cast<double>(count - 1)) : 0;
    const int shown = isMoving ? static_cast<int>(std::lround(position)) : shownOf(row, entry);
    QPixmap picture;
    if (isMoving)
    {
        picture = TilePictures::instance()->get(entry.pictures[static_cast<int>(position)], box.size(), devicePixelRatioF());
    }
    else if (count > 0)
    {
        const double ratio = devicePixelRatioF();
        picture = TilePictures::instance()->get(entry.pictures[shown], box.size(), ratio);
        if (picture.isNull() && (shown != chosen))
            picture = TilePictures::instance()->get(entry.pictures[chosen], box.size(), ratio);
    }
    painter->save();
    painter->setClipPath(frame, Qt::IntersectClip);
    if (picture.isNull())
    {
        painter->fillPath(frame, withAlpha(ink, 0.075));
        painter->save();
        const double bigger = std::clamp((box.width() / 90.0), 1.0, 2.4);
        painter->translate(box.center().x() + 0.5, box.center().y() + 0.5);
        painter->scale(bigger, bigger);
        PictureRow::paintKind(painter, QRect(-10, -10, 20, 20), tile.kind, withAlpha(ink, 0.32));
        painter->restore();
    }
    else
    {
        const int by = isMoving ? qRound((position - static_cast<int>(position)) * (box.width() + 8)) : 0;
        if (by > 0)
        {
            // the next one comes in behind it
            painter->fillPath(frame, withAlpha(ink, 0.075));
            const QPixmap next = TilePictures::instance()->get(entry.pictures[static_cast<int>(position) + 1], box.size(), devicePixelRatioF());
            if (!next.isNull())
                painter->drawPixmap(box.translated((box.width() + 8 - by), 0), next);
        }
        painter->drawPixmap(box.translated(-by, 0), picture);
        if (tile.isDone && !isSelected && !isHovered)
            painter->fillPath(frame, withAlpha(palette().color(QPalette::Base), 0.42));
    }

    // how far it is, along the bottom of the picture
    if ((tile.progress >= 0) && (tile.progress < 1))
    {
        const int thick = std::clamp((box.height() / 20), 4, 7);
        const QRectF track {static_cast<qreal>(box.left()), static_cast<qreal>(box.bottom() + 1 - thick), static_cast<qreal>(box.width()), static_cast<qreal>(thick)};
        painter->fillRect(track, QColor(0, 0, 0, 150));
        painter->fillRect(QRectF(track.left(), track.top(), std::max(3.0, (track.width() * tile.progress)), track.height()), PictureRow::BAR);
    }
    painter->restore();
    painter->setBrush(Qt::NoBrush);
    if (isSelected || (m_isStrip && isCurrent))
        painter->setPen(QPen((isActive ? accent : withAlpha(ink, 0.45)), 2));
    else
        painter->setPen(QPen(QColor(127, 127, 127, 60), 1));
    painter->drawPath(frame);

    // what's on it
    QFont small = detailFont();
    small.setPointSizeF(std::clamp((font().pointSizeF() - 3), 8.5, 10.5));
    small.setWeight(QFont::DemiBold);
    const QFontMetrics metrics {small};
    const auto plate = [&](const QString &text, const bool isRight, const bool isTop, const bool isFlag = false)
    {
        const int width = metrics.horizontalAdvance(text) + 10;
        if (width > (box.width() - 10))
            return;
        const int bar = ((tile.progress >= 0) && (tile.progress < 1)) ? 7 : 0;
        const QRect at {(isRight ? (box.right() - width - 4) : (box.left() + 5)), (isTop ? (box.top() + 5) : (box.bottom() - metrics.height() - 6 - bar)), width, (metrics.height() + 2)};
        painter->setPen(Qt::NoPen);
        painter->setBrush(isFlag ? Shell::accentFill(palette()) : QColor(16, 16, 16, 175));
        painter->drawRoundedRect(at, 4, 4);
        painter->setPen(QColor(246, 246, 246));
        painter->setFont(small);
        painter->drawText(at, Qt::AlignCenter, text);
    };
    if ((count > 1) && (box.width() >= 80))
        plate(u"%1/%2"_s.arg(QString::number(shown + 1), QString::number(count)), true, false);
    if (!tile.badge.isEmpty() && (box.width() >= 80))
        plate(tile.badge, false, true);
    if (!tile.flag.isEmpty() && (box.width() >= 56))
        plate(tile.flag, true, true, true);
    if (m_isStrip)
        return;

    // the words
    const bool isBeside = m_shape.isTextBeside;
    const int titleLine = QFontMetrics(titleFont()).height();
    const int detailLine = QFontMetrics(detailFont()).height();
    QRect words = isBeside ? QRect(QPoint((box.right() + 12), (rect.top() + PAD)), QPoint((rect.right() - PAD), (rect.bottom() - PAD)))
        : QRect(QPoint(box.left(), (box.bottom() + 8)), QPoint(box.right(), (rect.bottom() - PAD)));
    const bool isLong = QFontMetrics(titleFont()).horizontalAdvance(tile.title) > words.width();
    const int titleLines = isLong ? 2 : 1;
    const bool hasInfo = m_shape.isInfoShown;
    if (isBeside)
    {
        const int needed = (titleLines * titleLine) + (hasInfo ? ((detailLine * (tile.more.isEmpty() ? 1 : 2)) + 3) : 0);
        words.setTop(words.top() + std::max(0, ((words.height() - needed) / 2)));
    }
    painter->setPen(withAlpha(ink, (tile.isDone ? 0.6 : 1.0)));
    paintLines(painter, words, titleFont(), tile.title, titleLines, false);
    if (!hasInfo)
        return;

    int y = words.top() + (titleLines * titleLine) + 2;
    const QFontMetrics detailMetrics {detailFont()};
    painter->setFont(detailFont());
    int x = words.left();
    if (!tile.mark.isNull())
    {
        const int side = detailLine - 2;
        tile.mark.paint(painter, QRect(x, (y + 1), side, side));
        x += side + 5;
    }
    painter->setPen(withAlpha(ink, 0.62));
    painter->drawText(QRect(x, y, (words.right() - x), detailLine), (Qt::AlignLeft | Qt::AlignVCenter), detailMetrics.elidedText(tile.detail, Qt::ElideRight, (words.right() - x)));
    y += detailLine + 1;
    if (!tile.more.isEmpty())
        painter->drawText(QRect(words.left(), y, words.width(), detailLine), (Qt::AlignLeft | Qt::AlignVCenter), detailMetrics.elidedText(tile.more, Qt::ElideRight, words.width()));
}
