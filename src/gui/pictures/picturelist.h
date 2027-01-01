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
#include <QPersistentModelIndex>
#include <QString>

#include "picturerow.h"
#include "pictures.h"

class QPoint;
class QTreeView;

class PictureSwipe;

// Dio: the pictures in a list's rows. Running the mouse across one flips through all of that row's, and so do two fingers or
// pulling it with the button held down. A click opens the large view
class PictureList final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(PictureList)

public:
    struct Entry
    {
        QString key;
        QList<Picture> pictures;
    };
    using Source = std::function<Entry (const QModelIndex &index)>;
    using Hint = std::function<QString (const QModelIndex &index)>;

    PictureList(QTreeView *view, int column, const Source &source);

    void setHint(const Hint &hint);     // what a row without a picture says when the mouse rests on it
    QString hint(const QModelIndex &index) const;
    Entry entry(const QModelIndex &index) const;

    // How large the pictures are
    QSize box() const;
    void setBox(const QSize &box);

    // This row's picture, as far as it's here, and how many there are
    void fill(PictureRow::Content &content, const QModelIndex &index, qreal ratio) const;
    int current(const QString &key) const;
    void setCurrent(const QString &key, int index);
    void clear();
    PictureSwipe *swipe() const;        // the other ways of showing the same list use this one, too

signals:
    void opened(const QModelIndex &index, int picture);
    void enlarged(const QModelIndex &index, int picture);       // with two clicks
    void currentChanged(const QString &key, int index);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QModelIndex pictureUnder(const QPoint &pos, QRect &box) const;
    void hover(const QModelIndex &index, int picture);
    int shownOf(const QModelIndex &index, const Entry &entry) const;

    QTreeView *m_view = nullptr;
    int m_column = 0;
    Source m_source;
    Hint m_hint;
    QSize m_box = PictureRow::BOX;
    QHash<QString, int> m_current;
    QPersistentModelIndex m_hovered;
    int m_hoveredPicture = -1;
    bool m_isPressed = false;
    PictureSwipe *m_swipe = nullptr;
};
