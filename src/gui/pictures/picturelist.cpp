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
#include "picturelist.h"

#include <algorithm>
#include <cmath>

#include <QHelpEvent>
#include <QMouseEvent>
#include <QToolTip>
#include <QTreeView>
#include <QWheelEvent>

#include "base/global.h"
#include "pictureswipe.h"

namespace
{
    // Wide ones fill the box, covers and posters keep their shape
    QPixmap small(const QString &address, const QSize &box, const qreal ratio)
    {
        // while the size is being changed, not every one of them is made: the next larger one is shown smaller
        const QSize made = ((box == PictureRow::BOX) || Pictures::instance()->isSettled(box)) ? box : PictureRow::boxOf(((box.width() + 27) / 28) * 28);
        auto *pictures = Pictures::instance();
        const QPixmap whole = pictures->pixmap(address, made, ratio);
        if (whole.isNull())
            return {};
        return (whole.width() > (whole.height() * 1.25)) ? pictures->pixmap(address, made, ratio, true) : whole;
    }
}

PictureList::PictureList(QTreeView *view, const int column, const Source &source)
    : QObject(view)
    , m_view {view}
    , m_column {column}
    , m_source {source}
    , m_swipe {new PictureSwipe(this)}
{
    view->viewport()->setMouseTracking(true);
    view->viewport()->installEventFilter(this);
    connect(Pictures::instance(), &Pictures::pictureReady, view->viewport(), qOverload<>(&QWidget::update));
    connect(m_swipe, &PictureSwipe::moved, view->viewport(), qOverload<>(&QWidget::update));
    connect(m_swipe, &PictureSwipe::settled, this, &PictureList::setCurrent);
    connect(Pictures::instance(), &Pictures::switched, this, [this]
    {
        // the rows have another height now
        m_view->doItemsLayout();
        m_view->viewport()->update();
    });
}

void PictureList::setHint(const Hint &hint)
{
    m_hint = hint;
}

QString PictureList::hint(const QModelIndex &index) const
{
    return m_hint ? m_hint(index) : QString();
}

PictureList::Entry PictureList::entry(const QModelIndex &index) const
{
    return m_source(index);
}

QSize PictureList::box() const
{
    return m_box;
}

void PictureList::setBox(const QSize &box)
{
    if (box == m_box)
        return;
    m_box = box;
    m_view->doItemsLayout();
    m_view->viewport()->update();
}

void PictureList::fill(PictureRow::Content &content, const QModelIndex &index, const qreal ratio) const
{
    content.box = m_box;
    const Entry entry = m_source(index);
    content.count = static_cast<int>(entry.pictures.size());
    if (content.count == 0)
        return;

    const int last = content.count - 1;
    if (m_swipe->isMoving(entry.key))
    {
        const double position = std::clamp(m_swipe->position(), 0.0, static_cast<double>(last));
        const int first = static_cast<int>(position);
        content.current = std::min(static_cast<int>(std::lround(position)), last);
        content.picture = small(entry.pictures[first].small, m_box, ratio);
        content.moved = position - first;
        if (first < last)
            content.next = small(entry.pictures[first + 1].small, m_box, ratio);
        if (!content.picture.isNull())
            return;
    }
    const int chosen = std::min(current(entry.key), last);
    content.moved = 0;
    content.current = shownOf(index, entry);
    content.picture = small(entry.pictures[content.current].small, m_box, ratio);
    if (content.picture.isNull() && (content.current != chosen))
        content.picture = small(entry.pictures[chosen].small, m_box, ratio);
}

// The mouse shows another one, unless this row was just moved with it
int PictureList::shownOf(const QModelIndex &index, const Entry &entry) const
{
    const int last = std::max(0, (static_cast<int>(entry.pictures.size()) - 1));
    const bool isHovered = (m_hoveredPicture >= 0) && (m_hovered == index) && (m_swipe->key() != entry.key);
    return std::clamp((isHovered ? m_hoveredPicture : current(entry.key)), 0, last);
}

PictureSwipe *PictureList::swipe() const
{
    return m_swipe;
}

int PictureList::current(const QString &key) const
{
    return m_current.value(key);
}

void PictureList::setCurrent(const QString &key, const int index)
{
    if (m_current.value(key) == index)
        return;
    m_current[key] = index;
    m_view->viewport()->update();
    emit currentChanged(key, index);
}

void PictureList::clear()
{
    m_current.clear();
    m_hovered = QPersistentModelIndex();
    m_hoveredPicture = -1;
}

QModelIndex PictureList::pictureUnder(const QPoint &pos, QRect &box) const
{
    if (!Pictures::instance()->isEnabled())
        return {};
    const QModelIndex index = m_view->indexAt(pos);
    if (!index.isValid() || (index.column() != m_column))
        return {};
    box = PictureRow::pictureRect(m_view->visualRect(index), m_box);
    return box.contains(pos) ? index : QModelIndex();
}

void PictureList::hover(const QModelIndex &index, const int picture)
{
    if ((m_hovered == index) && (m_hoveredPicture == picture))
        return;
    if (index.isValid() && (m_hovered != index))
    {
        // the others are about to be wanted; the last one asked for comes first
        const QList<Picture> pictures = m_source(index).pictures;
        for (qsizetype i = pictures.size() - 1; i >= 0; --i)
        {
            if (Pictures::instance()->smallFile(pictures[i].small).isEmpty())
                Pictures::instance()->fetch(pictures[i].small);
        }
    }
    const QModelIndex before = m_hovered;
    m_hovered = index;
    m_hoveredPicture = picture;
    for (const QModelIndex &changed : {before, index})
    {
        if (changed.isValid())
            m_view->update(changed);
    }
    if (picture >= 0)
        m_view->viewport()->setCursor(Qt::PointingHandCursor);
    else
        m_view->viewport()->unsetCursor();
}

bool PictureList::eventFilter(QObject *watched, QEvent *event)
{
    QRect box;
    const auto under = [this, &box](const QPoint &pos)
    {
        const QModelIndex index = pictureUnder(pos, box);
        if (!index.isValid())
            return PictureSwipe::On();
        const Entry entry = m_source(index);
        return PictureSwipe::On {.key = entry.key, .count = static_cast<int>(entry.pictures.size()), .current = shownOf(index, entry), .width = box.width()};
    };
    switch (event->type())
    {
    case QEvent::Wheel:
        {
            auto *wheel = static_cast<QWheelEvent *>(event);
            if (m_swipe->wheel(wheel, under(wheel->position().toPoint())))
            {
                wheel->accept();
                return true;
            }
        }
        break;
    case QEvent::MouseMove:
        {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            const QPoint pos = mouse->position().toPoint();
            if (mouse->buttons().testFlag(Qt::LeftButton) && m_swipe->move(mouse->position()))
                return true;
            const QModelIndex index = pictureUnder(pos, box);
            const Entry entry = index.isValid() ? m_source(index) : Entry();
            const int count = static_cast<int>(entry.pictures.size());
            if (entry.key != m_swipe->key())
                m_swipe->leave();
            hover(((count > 0) ? index : QModelIndex()), ((count > 0) ? std::clamp((((pos.x() - box.left()) * count) / box.width()), 0, (count - 1)) : -1));
        }
        break;
    case QEvent::Leave:
        m_swipe->leave();
        hover({}, -1);
        break;
    case QEvent::MouseButtonPress:
        {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            m_isPressed = (mouse->button() == Qt::LeftButton) && (mouse->modifiers() == Qt::NoModifier)
                && pictureUnder(mouse->position().toPoint(), box).isValid();
            m_swipe->press(mouse->position(), (m_isPressed ? under(mouse->position().toPoint()) : PictureSwipe::On()));
        }
        break;
    case QEvent::MouseButtonDblClick:
        // two clicks on a picture aren't "download this", they're "let me see"
        if (const QModelIndex index = pictureUnder(static_cast<QMouseEvent *>(event)->position().toPoint(), box); index.isValid())
        {
            m_isPressed = false;
            QMetaObject::invokeMethod(this, [this, index = QPersistentModelIndex(index), picture = shownOf(index, m_source(index))]
            {
                if (index.isValid())
                    emit enlarged(index, picture);
            }, Qt::QueuedConnection);
            return true;
        }
        break;
    case QEvent::MouseButtonRelease:
        if (m_swipe->release())
        {
            m_isPressed = false;
        }
        else if (m_isPressed)
        {
            m_isPressed = false;
            if (const QModelIndex index = pictureUnder(static_cast<QMouseEvent *>(event)->position().toPoint(), box); index.isValid())
            {
                // after the list has dealt with the click itself
                QMetaObject::invokeMethod(this, [this, index = QPersistentModelIndex(index), picture = shownOf(index, m_source(index))]
                {
                    if (index.isValid())
                        emit opened(index, picture);
                }, Qt::QueuedConnection);
            }
        }
        break;
    case QEvent::ToolTip:
        if (m_hint)
        {
            const auto *help = static_cast<QHelpEvent *>(event);
            if (const QModelIndex index = pictureUnder(help->pos(), box); index.isValid())
            {
                QToolTip::showText(help->globalPos(), m_hint(index), m_view->viewport(), box);
                return true;
            }
        }
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}
