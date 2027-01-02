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

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

#include "base/bittorrent/infohash.h"
#include "base/settingvalue.h"

namespace BitTorrent
{
    class Torrent;
}

// Dio: what a download is, so the list sorts itself. It's told by what's inside once that's known, by its name before, and by what was found
// out about it. What you say counts more than all of that. Nothing on the disk is moved for it.
class TorrentKinds final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TorrentKinds)

public:
    enum Kind
    {
        Automatic = -1,
        Movies,
        Shows,
        Music,
        Audiobooks,
        Books,
        Games,
        Apps,
        Adult,
        Other,

        COUNT
    };

    static TorrentKinds *instance();

    Kind of(const BitTorrent::Torrent *torrent);
    Kind chosen(const BitTorrent::TorrentID &id) const;     // Automatic: nobody said anything
    void choose(const QList<BitTorrent::TorrentID> &ids, Kind kind);

    static QString nameOf(Kind kind);
    static QString symbolOf(Kind kind);

signals:
    void changed();

private:
    struct Known
    {
        Kind kind = Other;
        QString name;
        bool knewFiles = false;
        bool knewTitle = false;
    };

    TorrentKinds();
    static Kind guess(const BitTorrent::Torrent *torrent);

    SettingValue<QVariantHash> m_setting;
    QHash<BitTorrent::TorrentID, Kind> m_chosen;
    QHash<BitTorrent::TorrentID, Known> m_known;
};
