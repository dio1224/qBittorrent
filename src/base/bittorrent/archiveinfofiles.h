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

#include "infohash.h"

class QTimer;

namespace BitTorrent
{
    class Torrent;

    // Dio: Internet Archive torrents carry the site's own small info files (name_meta.xml, name_meta.sqlite...).
    // The site rewrites them later, so their last piece can never match and the download stays at 99.9% for good.
    // When everything else is complete and only those are missing for a few minutes, they are set to "Do not download",
    // so the download finishes. Off with the setting Dio/SkipArchiveInfoFiles=false.
    class ArchiveInfoFiles final : public QObject
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(ArchiveInfoFiles)

    public:
        explicit ArchiveInfoFiles(QObject *parent = nullptr);

    private:
        void check();

        QTimer *m_timer = nullptr;
        QElapsedTimer m_clock;
        QHash<TorrentID, qint64> m_waitingSince;
    };
}
