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

#pragma once

#include <functional>

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include "look.h"
#include "picturegrid.h"

class QDateTime;
class QSplitter;
class QStackedWidget;
class QTreeView;
class PictureList;
class PicturePane;

// Dio: shows a list the way the Finder shows a folder: as icons, as a list, or as a gallery. The list itself stays what it is,
// with its menus, its keys and what's selected in it. The others lie on top of it and show the same rows
class ListViews final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ListViews)

public:
    struct Grouping
    {
        QString id;
        QString name;
        PictureGrid::PlaceOf placeOf;
    };

    ListViews(QTreeView *list, int column, PictureList *pictures, PicturePane *viewer, Look *look);

    void setTiles(const PictureGrid::TileOf &tileOf);
    void setGroupings(const QList<Grouping> &groupings);
    void setSortColumns(const QList<int> &columns);
    void setEmptyText(const QString &text);

    Look *look() const;
    QTreeView *list() const;
    QList<Grouping> groupings() const;
    QList<int> sortColumns() const;

    // The one that's shown; without pictures it's always the list
    Look::Mode mode() const;
    void setMode(Look::Mode mode);
    bool isGallery() const;
    QList<int> rowsInView() const;      // of the list's model

    // Which group a row belongs to, by how large it is and since when it's there
    static PictureGrid::Place bySize(qint64 size);
    static PictureGrid::Place byDate(const QDateTime &date);
    static PictureGrid::Place byKind(PictureRow::Kind kind);

signals:
    void shown();                       // another one of them
    void scrolled();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void apply();
    void applyShape();
    void applyGroups();
    PictureGrid *makeGrid(bool isStrip, QWidget *parent);
    void takeViewer();
    void giveViewerBack();
    void place();

    QTreeView *m_list = nullptr;
    int m_column = 0;
    PictureList *m_pictures = nullptr;
    QPointer<PicturePane> m_viewer;
    QPointer<QSplitter> m_home;         // of the large view, when it isn't in the gallery
    Look *m_look = nullptr;
    Look::Mode m_shown = Look::Mode::List;
    QStackedWidget *m_cover = nullptr;  // made when it's first needed
    PictureGrid *m_grid = nullptr;
    QWidget *m_gallery = nullptr;
    PictureGrid *m_strip = nullptr;
    PictureGrid::TileOf m_tileOf;
    QList<Grouping> m_groupings;
    QString m_group;
    QList<int> m_sortColumns;
    QString m_emptyText;
    double m_ownTextSize = 0;
};
