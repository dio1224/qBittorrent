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

#include <QCache>
#include <QHash>
#include <QObject>
#include <QPixmap>
#include <QSet>
#include <QSize>
#include <QString>
#include <QThreadPool>

#include "pictures.h"

// Dio: the pictures of tiles, filled out to the tile's shape: wide ones are cut to it, posters and covers stand in front of
// a blurred copy of themselves. They're made away from the window's own thread, sharp for large tiles, and a few sizes do
// for all of them
class TilePictures final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TilePictures)

public:
    static TilePictures *instance();

    // What there is of it now, which may be another size; null when there's nothing yet. ready() follows with something better
    QPixmap get(const Picture &picture, const QSize &box, double ratio);

signals:
    void ready();

private:
    TilePictures();
    ~TilePictures() override;

    void make(const QString &key, const QString &small, const Path &file, const QSize &pixels, double ratio);

    QCache<QString, QPixmap> m_made;
    QHash<QString, QStringList> m_sizes;    // of each picture, the keys of what was made
    QSet<QString> m_making;
    QSet<QString> m_unreadable;
    QSet<QString> m_bigAsked;
    QThreadPool m_pool;
};
