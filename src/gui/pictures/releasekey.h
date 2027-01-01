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

#include <QString>

// Dio: what two listings have to have in common to be the same torrent, or at least the same film
struct ReleaseKey
{
    QString name;           // all of it, in small letters, without signs and without the site's own mark at the end
    QString title;          // "the hunger games sunrise on the reaping"
    int year = 0;
    int season = -1;
    int episode = -1;
    int resolution = 0;
    bool isVideo = false;   // a film or an episode, and known as one. Never what's for adults: nobody else is asked about that

    static ReleaseKey of(const QString &name);
    bool isSameWork(const ReleaseKey &other) const;
    bool isSameName(const ReleaseKey &other) const;
    // What to type to find it on any site
    QString query() const;
};
