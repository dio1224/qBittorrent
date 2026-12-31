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

class QPainter;
class QPalette;
class QRectF;
class QString;

// The system's own symbols, wherever the app shows a small picture
namespace Symbols
{
    enum class Tint
    {
        Label,          // like the text around it
        Secondary,
        Accent,
        Red,
        Orange,
        Yellow,
        Green,
        Blue,
        Purple,
        Gray,
        White
    };

    bool areThere();

    // Follows light, dark and the selection by itself
    QIcon icon(const QString &name, Tint tint = Tint::Label, int weight = 500);
    // For what the app knows as "list-add" and so on. Nothing when there's no symbol for it
    QIcon ofTheme(const QString &iconId);

    QColor color(Tint tint, const QPalette &palette);
    // Centered in there, as large as a letter of this many points
    void paint(QPainter *painter, const QRectF &rect, const QString &name, qreal points, const QColor &color, int weight = 500);
}
