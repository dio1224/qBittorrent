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

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QString>

#include "infohash.h"
#include "seedersearchtiming.h"

class QTimer;

namespace BitTorrent
{
    class Torrent;

    // Dio: keeps looking for seeders for downloads that are stalled or slow, instead of waiting for the
    // trackers' own schedule (often 30 minutes or more). Off with the setting Dio/SearchForSeeders=false.
    class SeederSearch final : public QObject
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(SeederSearch)

    public:
        explicit SeederSearch(QObject *parent = nullptr);

    private:
        void check();
        int ask(Torrent *torrent, qint64 now);      // how many trackers were asked

        QTimer *m_timer = nullptr;
        QElapsedTimer m_clock;
        QHash<TorrentID, SeederSearchTiming> m_timings;
        QHash<QString, qint64> m_leaveAloneUntil;   // trackers that refused, by torrent and address
    };
}
