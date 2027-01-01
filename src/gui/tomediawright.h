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

#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

#include "base/bittorrent/infohash.h"

class QJsonObject;
class QTimer;

namespace BitTorrent
{
    class Torrent;
    enum class TorrentState;
}

// Dio: hands finished videos over to Mediawright on this Mac. It checks and finishes them and copies them to the NAS. When every
// video of a torrent is confirmed there, it has the torrent removed here, with its files and everything else that was kept of it.
// Mediawright asks every few seconds what there is for it, and says how far it has come.
class ToMediawright final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ToMediawright)

public:
    explicit ToMediawright(QObject *parent = nullptr);
    ~ToMediawright() override;

    static ToMediawright *instance();

    bool isThere() const;                                               // Mediawright is on this Mac
    static bool isFit(const BitTorrent::Torrent *torrent);              // finished, with a video in it
    bool isPossible(const BitTorrent::Torrent *torrent) const;          // that, and it isn't on its way yet
    bool isOnItsWay(const BitTorrent::TorrentID &id) const;
    // How it stands: one whose files are leaving for the NAS is moving, not broken
    static BitTorrent::TorrentState stateOf(const BitTorrent::Torrent *torrent);
    QString line(const BitTorrent::TorrentID &id) const;                // how far it is, or what's wrong

    // Asks first, until somebody doesn't want to be asked any more. Without a window it was asked elsewhere
    void send(const QList<BitTorrent::TorrentID> &ids, QWidget *window);

signals:
    void changed(const BitTorrent::TorrentID &id);

private:
    struct Move
    {
        bool isTaken = false;       // Mediawright has it
        QString line;
        QString trouble;            // it doesn't want it
        QDeadlineTimer until {QDeadlineTimer::Forever};     // how long that's said
    };

    QJsonObject answer(const QJsonObject &body);
    void look();
    void keep() const;

    static ToMediawright *m_instance;

    QHash<BitTorrent::TorrentID, Move> m_moves;
    QElapsedTimer m_asked;          // since Mediawright was here last
    QElapsedTimer m_opened;
    QTimer *m_timer = nullptr;
};
