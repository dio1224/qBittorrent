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

#include "listviews.h"

#include <algorithm>

#include <QApplication>
#include <QDateTime>
#include <QFrame>
#include <QHeaderView>
#include <QLocale>
#include <QNativeGestureEvent>
#include <QSplitter>
#include <QStackedWidget>
#include <QTreeView>
#include <QVBoxLayout>

#include "base/global.h"
#include "picturelist.h"
#include "picturepane.h"
#include "pictures.h"

ListViews::ListViews(QTreeView *list, const int column, PictureList *pictures, PicturePane *viewer, Look *look)
    : QObject(list)
    , m_list {list}
    , m_column {column}
    , m_pictures {pictures}
    , m_viewer {viewer}
    , m_look {look}
    , m_ownTextSize {list->font().pointSizeF()}
{
    list->installEventFilter(this);
    list->viewport()->installEventFilter(this);
    // in the gallery there's always one that's large
    connect(list->model(), &QAbstractItemModel::rowsInserted, this, [this]
    {
        if ((m_shown != Look::Mode::Gallery) || m_list->currentIndex().isValid())
            return;
        QMetaObject::invokeMethod(this, [this]
        {
            if ((m_shown == Look::Mode::Gallery) && !m_list->currentIndex().isValid() && (m_list->model()->rowCount() > 0))
                m_list->setCurrentIndex(m_list->model()->index(0, m_column));
        }, Qt::QueuedConnection);
    });
    connect(look, &Look::changed, this, &ListViews::applyShape);
    connect(look, &Look::modeChanged, this, &ListViews::apply);
    connect(Pictures::instance(), &Pictures::switched, this, &ListViews::apply);
}

void ListViews::setTiles(const PictureGrid::TileOf &tileOf)
{
    m_tileOf = tileOf;
    // the window may still be being put together
    QMetaObject::invokeMethod(this, [this]
    {
        applyShape();
        apply();
    }, Qt::QueuedConnection);
}

void ListViews::setGroupings(const QList<Grouping> &groupings) { m_groupings = groupings; }
void ListViews::setSortColumns(const QList<int> &columns) { m_sortColumns = columns; }

void ListViews::setEmptyText(const QString &text)
{
    m_emptyText = text;
    for (PictureGrid *grid : {m_grid, m_strip})
    {
        if (grid)
        {
            grid->setEmptyText(text);
            grid->viewport()->update();
        }
    }
}

Look *ListViews::look() const { return m_look; }
QTreeView *ListViews::list() const { return m_list; }
QList<ListViews::Grouping> ListViews::groupings() const { return m_groupings; }
QList<int> ListViews::sortColumns() const { return m_sortColumns; }
Look::Mode ListViews::mode() const { return Pictures::instance()->isEnabled() ? m_look->mode() : Look::Mode::List; }
bool ListViews::isGallery() const { return m_shown == Look::Mode::Gallery; }

void ListViews::setMode(const Look::Mode mode)
{
    if (mode != Look::Mode::List)
        Pictures::instance()->setEnabled(true);
    m_look->setMode(mode);
}

QList<int> ListViews::rowsInView() const
{
    if (m_shown == Look::Mode::Icons)
        return m_grid->rowsInView();
    if (m_shown == Look::Mode::Gallery)
        return m_strip->rowsInView();

    QList<int> rows;
    const QAbstractItemModel *model = m_list->model();
    const int bottom = m_list->viewport()->height();
    const QModelIndex first = m_list->indexAt(QPoint(4, 2));
    for (int row = first.isValid() ? first.row() : 0; row < model->rowCount(); ++row)
    {
        if (m_list->visualRect(model->index(row, m_column)).top() > bottom)
            break;
        rows.append(row);
    }
    return rows;
}

// ---- One of the three

PictureGrid *ListViews::makeGrid(const bool isStrip, QWidget *parent)
{
    auto *grid = new PictureGrid(m_pictures, m_column, isStrip, parent);
    grid->setModel(m_list->model());
    // what's selected in one is selected in all of them
    QItemSelectionModel *own = grid->selectionModel();
    grid->setSelectionModel(m_list->selectionModel());
    delete own;
    grid->setTiles(m_tileOf);
    grid->setEmptyText(m_emptyText);
    grid->viewport()->installEventFilter(this);
    grid->viewport()->setAcceptDrops(m_list->acceptDrops());
    connect(grid, &QAbstractItemView::doubleClicked, m_list, &QAbstractItemView::doubleClicked);
    connect(grid, &PictureGrid::scrolled, this, &ListViews::scrolled);
    if (m_list->contextMenuPolicy() == Qt::CustomContextMenu)
    {
        grid->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(grid, &QWidget::customContextMenuRequested, m_list, &QWidget::customContextMenuRequested);
    }
    return grid;
}

void ListViews::apply()
{
    const Look::Mode wanted = mode();
    if ((wanted == m_shown) || !m_tileOf)
        return;

    if (m_shown == Look::Mode::Gallery)
        giveViewerBack();
    const bool hadFocus = m_list->hasFocus() || (m_cover && m_cover->isAncestorOf(QApplication::focusWidget()));
    m_shown = wanted;
    // they'd lie on top of the other views
    const Qt::ScrollBarPolicy bars = (wanted == Look::Mode::List) ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff;
    m_list->setHorizontalScrollBarPolicy(bars);
    m_list->setVerticalScrollBarPolicy(bars);

    if (wanted == Look::Mode::List)
    {
        m_list->setFocusProxy(nullptr);
        if (m_cover)
            m_cover->hide();
        applyShape();
        if (hadFocus)
            m_list->setFocus();
        if (m_list->currentIndex().isValid())
            m_list->scrollTo(m_list->currentIndex());
        emit shown();
        return;
    }

    if (!m_cover)
    {
        m_cover = new QStackedWidget(m_list);
        m_cover->setAutoFillBackground(true);
        m_cover->setBackgroundRole(QPalette::Base);
    }
    PictureGrid *grid = nullptr;
    if (wanted == Look::Mode::Icons)
    {
        if (!m_grid)
        {
            m_grid = makeGrid(false, m_cover);
            m_cover->addWidget(m_grid);
            m_group = u"-"_s;       // none of them yet
        }
        grid = m_grid;
        m_cover->setCurrentWidget(m_grid);
    }
    else
    {
        if (!m_gallery)
        {
            m_gallery = new QWidget(m_cover);
            m_strip = makeGrid(true, m_gallery);
            auto *line = new QFrame(m_gallery);
            line->setFrameShape(QFrame::HLine);
            line->setFrameShadow(QFrame::Sunken);
            auto *layout = new QVBoxLayout(m_gallery);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(0);
            layout->addWidget(line);
            layout->addWidget(m_strip);
            connect(m_strip, &PictureGrid::turned, this, [this](const int by)
            {
                if (m_viewer)
                    m_viewer->step(by);
            });
            m_cover->addWidget(m_gallery);
        }
        grid = m_strip;
        takeViewer();
        m_cover->setCurrentWidget(m_gallery);
        // there's always one that's large
        if (!m_list->currentIndex().isValid() && (m_list->model()->rowCount() > 0))
            m_list->setCurrentIndex(m_list->model()->index(0, m_column));
    }
    applyShape();
    place();
    m_cover->show();
    m_cover->raise();
    m_list->setFocusProxy(grid);
    if (hadFocus)
        grid->setFocus();
    if (m_list->currentIndex().isValid())
        grid->scrollTo(m_list->currentIndex(), QAbstractItemView::PositionAtCenter);
    emit shown();
}

void ListViews::applyShape()
{
    // the list
    m_pictures->setBox(PictureRow::boxOf(m_look->size(Look::Mode::List)));
    QFont font = m_list->font();
    const double textSize = (m_look->textSize() > 0) ? m_look->textSize() : m_ownTextSize;
    if (std::abs(font.pointSizeF() - textSize) > 0.1)
    {
        const QFont headFont = m_list->header()->font();
        font.setPointSizeF(textSize);
        m_list->setFont(font);
        m_list->header()->setFont(headFont);
        m_list->doItemsLayout();
    }
    // a wide picture doesn't leave the name without room
    if (Pictures::instance()->isEnabled() && (m_shown == Look::Mode::List))
    {
        const int least = m_pictures->box().width() + 190;
        if (m_list->header()->sectionSize(m_column) < least)
            m_list->header()->resizeSection(m_column, least);
    }

    if (m_grid)
    {
        m_grid->setShape({.width = m_look->size(Look::Mode::Icons), .gap = (6 + (m_look->spacing() * 58 / 100)), .textSize = m_look->textSize()
            , .isTextBeside = m_look->isTextBeside(), .isInfoShown = m_look->isInfoShown()});
        applyGroups();
    }
    if (m_strip)
    {
        m_strip->setShape({.width = m_look->size(Look::Mode::Gallery), .gap = 4, .textSize = 0, .isTextBeside = false, .isInfoShown = false});
        m_strip->setFixedHeight(m_strip->stripHeight());
    }
}

void ListViews::applyGroups()
{
    const QString group = m_look->group();
    if (group == m_group)
        return;
    m_group = group;
    const auto iter = std::ranges::find(asConst(m_groupings), group, &Grouping::id);
    m_grid->setGroups((iter != m_groupings.cend()) ? iter->placeOf : PictureGrid::PlaceOf());
}

// ---- The large view

void ListViews::takeViewer()
{
    if (!m_viewer)
        return;
    m_viewer->stopSample();
    m_home = qobject_cast<QSplitter *>(m_viewer->parentWidget());
    static_cast<QVBoxLayout *>(m_gallery->layout())->insertWidget(0, m_viewer, 1);
    m_viewer->setLarge(true);
    m_viewer->QWidget::show();
}

void ListViews::giveViewerBack()
{
    if (!m_viewer || !m_home)
        return;
    m_viewer->stopSample();
    m_viewer->hide();
    m_viewer->setLarge(false);
    m_home->addWidget(m_viewer);
}

// ---- Lying on the list

void ListViews::place()
{
    if (!m_cover)
        return;
    const int frame = m_list->frameWidth();
    m_cover->setGeometry(m_list->rect().adjusted(frame, frame, -frame, -frame));
}

bool ListViews::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type())
    {
    case QEvent::Resize:
        if (watched == m_list)
            place();
        break;
    case QEvent::NativeGesture:
        {
            const auto *gesture = static_cast<QNativeGestureEvent *>(event);
            if ((watched != m_list) && (gesture->gestureType() == Qt::ZoomNativeGesture))
            {
                m_look->scale(std::clamp((1 + gesture->value()), 0.6, 1.6));
                return true;
            }
        }
        break;
    case QEvent::DragEnter:
    case QEvent::DragMove:
    case QEvent::DragLeave:
    case QEvent::Drop:
        // the list knows what to do with what's dropped on it
        if ((watched != m_list) && (watched != m_list->viewport()))
        {
            QCoreApplication::sendEvent(m_list->viewport(), event);
            return true;
        }
        break;
    default:
        break;
    }
    return QObject::eventFilter(watched, event);
}

// ---- Groups that make sense for both lists

PictureGrid::Place ListViews::bySize(const qint64 size)
{
    const double gib = static_cast<double>(size) / (1024.0 * 1024 * 1024);
    if (size < 0)
        return {9, tr("Unknown size")};
    if (gib >= 50)
        return {0, tr("50 GB and more")};
    if (gib >= 20)
        return {1, tr("20 to 50 GB")};
    if (gib >= 10)
        return {2, tr("10 to 20 GB")};
    if (gib >= 5)
        return {3, tr("5 to 10 GB")};
    if (gib >= 1)
        return {4, tr("1 to 5 GB")};
    if (gib >= 0.1)
        return {5, tr("100 MB to 1 GB")};
    return {6, tr("Less than 100 MB")};
}

PictureGrid::Place ListViews::byDate(const QDateTime &date)
{
    if (!date.isValid())
        return {1e9, tr("No date")};
    const QDate day = date.toLocalTime().date();
    const QDate today = QDate::currentDate();
    const qint64 days = day.daysTo(today);
    if (days <= 0)
        return {0, tr("Today")};
    if (days == 1)
        return {1, tr("Yesterday")};
    if (days <= 7)
        return {2, tr("Previous 7 Days")};
    if (days <= 30)
        return {3, tr("Previous 30 Days")};
    if (day.year() == today.year())
        return {(20.0 - day.month()), QLocale().standaloneMonthName(day.month())};
    return {(10000.0 - day.year()), QString::number(day.year())};
}

PictureGrid::Place ListViews::byKind(const PictureRow::Kind kind)
{
    switch (kind)
    {
    case PictureRow::Kind::Video:
        return {0, tr("Video")};
    case PictureRow::Kind::Music:
        return {1, tr("Music")};
    case PictureRow::Kind::Game:
        return {2, tr("Games")};
    case PictureRow::Kind::Book:
        return {3, tr("Books")};
    case PictureRow::Kind::Other:
        break;
    }
    return {4, tr("Other")};
}
