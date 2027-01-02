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

#include <QAbstractItemView>
#include <QColor>
#include <QHash>
#include <QIcon>
#include <QList>
#include <QPersistentModelIndex>
#include <QSet>
#include <QString>

#include "picturelist.h"
#include "pictureswipe.h"

// Dio: the rows of a list as pictures: in a grid, in groups when that's wanted, or in one strip
class PictureGrid final : public QAbstractItemView
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(PictureGrid)

public:
    struct Tile
    {
        QString title;
        QString detail;
        QString more;               // a second line of it
        QString badge;              // on the picture
        QString flag;               // the same in the accent color: "New"
        QIcon mark;                 // in front of the detail
        PictureRow::Kind kind = PictureRow::Kind::Other;
        double progress = -1;       // 0 to 1; at 1 there is no bar
        bool isDone = false;        // seen to already, so it stands back
    };

    // Which group a row belongs to: the groups are in this order, and those with the same one by name
    struct Place
    {
        double order = 0;
        QString name;
    };

    struct Shape
    {
        int width = 200;            // of a picture
        int gap = 20;
        int textSize = 0;           // 0: the computer's own
        bool isTextBeside = false;
        bool isInfoShown = true;

        bool operator==(const Shape &other) const = default;
    };

    using TileOf = std::function<Tile (const QModelIndex &index)>;
    using PlaceOf = std::function<Place (const QModelIndex &index)>;

    PictureGrid(PictureList *pictures, int column, bool isStrip, QWidget *parent = nullptr);

    void setTiles(const TileOf &tileOf);
    void setGroups(const PlaceOf &placeOf);     // nothing: no groups
    void setShape(const Shape &shape);
    void setEmptyText(const QString &text);

    QList<int> rowsInView() const;
    int stripHeight() const;

    void setModel(QAbstractItemModel *model) override;
    QRect visualRect(const QModelIndex &index) const override;
    void scrollTo(const QModelIndex &index, ScrollHint hint = EnsureVisible) override;
    QModelIndex indexAt(const QPoint &point) const override;
    void reset() override;
    void doItemsLayout() override;

signals:
    void scrolled();
    void turned(int by);            // through the pictures of the one that's on

protected:
    QModelIndex moveCursor(CursorAction action, Qt::KeyboardModifiers modifiers) override;
    int horizontalOffset() const override;
    int verticalOffset() const override;
    bool isIndexHidden(const QModelIndex &index) const override;
    void setSelection(const QRect &rect, QItemSelectionModel::SelectionFlags flags) override;
    QRegion visualRegionForSelection(const QItemSelection &selection) const override;
    QItemSelectionModel::SelectionFlags selectionCommand(const QModelIndex &index, const QEvent *event = nullptr) const override;

    void dataChanged(const QModelIndex &topLeft, const QModelIndex &bottomRight, const QList<int> &roles = {}) override;
    void rowsInserted(const QModelIndex &parent, int start, int end) override;
    void rowsAboutToBeRemoved(const QModelIndex &parent, int start, int end) override;
    void updateGeometries() override;
    void scrollContentsBy(int dx, int dy) override;

    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    bool viewportEvent(QEvent *event) override;

private:
    struct Block
    {
        QString name;
        double order = 0;
        QList<int> rows;
        int top = 0;                // of its headline
        int first = 0;              // of its first line of pictures
        int bottom = 0;
        bool isFolded = false;
    };

    void layOut() const;
    void later();
    int lines(const Block &block) const;
    QRect placeOf(int block, int position) const;       // in the whole of it, not on screen
    QRect placeOf(int row) const;
    QRect pictureIn(const QRect &tile) const;
    int rowAt(const QPoint &point) const;               // in the whole of it
    int headlineAt(const QPoint &pos) const;            // on screen
    int blockAt(int y) const;
    void paintTile(QPainter *painter, int row, const QRect &rect) const;
    void paintHeadline(QPainter *painter, const Block &block, int y) const;
    void hover(int row, int picture);
    PictureSwipe::On under(const QPoint &pos) const;
    int shownOf(int row, const PictureList::Entry &entry) const;
    QFont titleFont() const;
    QFont detailFont() const;

    PictureList *m_pictures = nullptr;
    int m_column = 0;
    bool m_isStrip = false;
    TileOf m_tileOf;
    PlaceOf m_placeOf;
    Shape m_shape;
    QString m_emptyText;
    QSet<QString> m_folded;

    // worked out when it's needed
    mutable bool m_isStale = true;
    mutable QList<Block> m_blocks;
    mutable QList<std::pair<int, int>> m_places;        // of each row: its block, and where in it
    mutable QSize m_tile;
    mutable int m_columns = 1;
    mutable int m_left = 0;
    mutable int m_stepX = 1;
    mutable int m_stepY = 1;
    mutable QSize m_all;

    QPersistentModelIndex m_hovered;
    int m_hoveredPicture = -1;
    int m_hoveredHeadline = -1;
    QPoint m_pressed;
    bool m_isBanding = false;
    QRect m_band;                   // in the whole of it
    int m_wheel = 0;
    int m_column0 = -1;             // going up and down keeps to the same column
};
