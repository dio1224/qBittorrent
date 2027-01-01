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
#include "roomycolumn.h"

#include <algorithm>

#include <QAbstractItemModel>
#include <QEvent>
#include <QGuiApplication>
#include <QHeaderView>
#include <QTimer>
#include <QTreeView>
#include <QVariant>

#include "base/global.h"
#include "base/settingsstorage.h"

RoomyColumn::RoomyColumn(QTreeView *view, const int column, const int least, const Others others, const QString &id)
    : QObject(view)
    , m_view {view}
    , m_column {column}
    , m_least {least}
    , m_others {others}
    , m_key {u"Look/OwnColumns/"_s + id}
    , m_timer {new QTimer(this)}
{
    for (const QString &one : SettingsStorage::instance()->loadValue<QStringList>(m_key))
        m_own.insert(one.toInt());

    QHeaderView *header = view->header();
    header->setStretchLastSection(false);
    view->viewport()->installEventFilter(this);
    m_timer->setSingleShot(true);
    m_timer->setInterval(0);
    connect(m_timer, &QTimer::timeout, this, &RoomyColumn::fit);
    connect(header, &QHeaderView::sectionResized, this, [this](const int index, const int before, const int now)
    {
        if (m_isFitting)
            return;
        // only what's pulled with the mouse is somebody's wish, and one that was hidden is new
        if ((QGuiApplication::mouseButtons() & Qt::LeftButton) && (before > 0) && (now > 0) && !m_own.contains(index))
        {
            m_own.insert(index);
            QStringList list;
            for (const int one : asConst(m_own))
                list.append(QString::number(one));
            SettingsStorage::instance()->storeValue(m_key, list);
        }
        if (index != m_column)
            look();
    });
    connect(header, &QHeaderView::sectionCountChanged, this, &RoomyColumn::look);
    // the arrow needs room beside the word
    connect(header, &QHeaderView::sortIndicatorChanged, this, &RoomyColumn::look);
    if (others == FitWhatsInThem)
    {
        const QAbstractItemModel *model = view->model();
        connect(model, &QAbstractItemModel::modelReset, this, [this] { m_rows = 0; look(); });
        connect(model, &QAbstractItemModel::rowsInserted, this, &RoomyColumn::look);
        connect(model, &QAbstractItemModel::dataChanged, this, &RoomyColumn::look);
    }
}

bool RoomyColumn::eventFilter(QObject *watched, QEvent *event)
{
    if ((event->type() == QEvent::Resize) || (event->type() == QEvent::Show))
        look();
    return QObject::eventFilter(watched, event);
}

void RoomyColumn::look()
{
    if (!m_timer->isActive())
        m_timer->start();
}

void RoomyColumn::fit()
{
    if (!m_view || !m_view->isVisible() || (m_view->viewport()->width() < 50))
        return;

    m_isFitting = true;
    QHeaderView *header = m_view->header();
    // what was kept from the last time may have switched it on again
    if (header->stretchLastSection())
        header->setStretchLastSection(false);
    if (m_others == FitWhatsInThem)
    {
        const int rows = m_view->model()->rowCount();
        const bool isNew = (m_rows == 0) && (rows > 0);
        m_rows = rows;
        for (int i = 0; i < header->count(); ++i)
        {
            if (header->isSectionHidden(i) || (i == m_column) || m_own.contains(i))
                continue;
            const int wide = std::clamp(std::max(static_cast<const QAbstractItemView *>(m_view)->sizeHintForColumn(i), header->sectionSizeHint(i)) + ((header->isSortIndicatorShown() && (header->sortIndicatorSection() == i)) ? 28 : 12), 48, 420);
            // while it's the same list they only grow: nothing jumps about with every number that changes
            if (isNew || (wide > header->sectionSize(i)))
                header->resizeSection(i, wide);
        }
    }
    if (!m_own.contains(m_column) && !header->isSectionHidden(m_column))
    {
        int others = 0;
        for (int i = 0; i < header->count(); ++i)
        {
            if ((i != m_column) && !header->isSectionHidden(i))
                others += header->sectionSize(i);
        }
        // a name can be read before anything else gets its room: the rest is there to be scrolled to
        const int words = std::min((static_cast<const QAbstractItemView *>(m_view)->sizeHintForColumn(m_column) + 12), (m_view->viewport()->width() * 6 / 10));
        header->resizeSection(m_column, std::max({m_least, words, (m_view->viewport()->width() - others)}));
    }
    m_isFitting = false;
}
