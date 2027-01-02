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

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QRect>
#include <QSize>
#include <QString>

class QPainter;
class QStyleOptionViewItem;
class QWidget;

// Dio: how a search result and a download look in their lists: a picture of what's in it, its name, and what it's doing
namespace PictureRow
{
    enum class Kind
    {
        Video,
        Music,
        Game,
        Book,
        Other
    };

    const QSize BOX {72, 44};       // to begin with; any other size has the same shape
    const QColor BAR {52, 199, 89};     // how far a download is: green stands out on any picture

    struct Content
    {
        QSize box = BOX;            // how large the picture is
        QPixmap picture;            // null: a plain sign for its kind
        QPixmap next;               // while it's being moved: the one behind it
        double moved = 0;           // and how far that one has come in, 0 to 1
        Kind kind = Kind::Other;
        int count = 0;              // of its pictures, and which one this is
        int current = 0;
        QString title;
        QIcon mark;                 // in front of the detail; without one, on the picture
        QString flag;               // on the picture, in the accent color: "New"
        QString detail;             // empty: the title gets two lines
        double progress = -1;       // 0 to 1
    };

    QSize boxOf(int width);
    int height(const QSize &box);
    QRect pictureRect(const QRect &cell, const QSize &box);
    void paint(QPainter *painter, const QStyleOptionViewItem &option, const Content &content);
    void paintProgress(QPainter *painter, const QStyleOptionViewItem &option, double progress, const QString &text);
    void paintBar(QPainter *painter, const QStyleOptionViewItem &option, double progress, const QString &text);     // in rows of one line
    void paintKind(QPainter *painter, const QRect &rect, Kind kind, const QColor &color);
    Kind kindOf(const QString &name);
}
