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

#include <libtorrent/fwd.hpp>
#include <libtorrent/torrent_handle.hpp>

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>

#include "base/path.h"
#include "infohash.h"
#include "torrentinfo.h"

namespace BitTorrent
{
    class SessionImpl;

    // Dio: parts of a torrent on demand, for samples and stills. Either a torrent of its own, which is in no list, keeps its
    // few parts in a temporary folder and is gone with this object; or one from the list, which only gets told what's
    // needed first. Made by Session::openSample().
    class SampleTorrent final : public QObject
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(SampleTorrent)

    public:
        ~SampleTorrent() override;

        static Path folder();       // where they keep their parts; what an earlier run left there is cleared

        InfoHash infoHash() const;
        bool isHidden() const;      // not one from the list
        bool isPaused() const;      // nothing more is coming
        bool hasMetadata() const;
        TorrentInfo info() const;

        // A part that is here. Empty when it isn't (yet): see want()
        QByteArray piece(int index) const;
        bool isComing(int index) const;     // it's here, or somebody may still send it
        // What's needed next, in this order. Everything else is left alone
        void want(const QList<int> &pieces);

        struct Traffic
        {
            int seeds = 0;
            int peers = 0;
            int known = 0;          // sources it has heard of
            qint64 speed = 0;
            qint64 received = 0;
        };
        Traffic traffic() const;

    signals:
        void metadataReceived();
        void pieceReady(int index);
        void failed(const QString &reason);
        void replaced();            // it's being downloaded for real from now on, so this one is over

    private:
        friend class SessionImpl;

        SampleTorrent(SessionImpl *session, const InfoHash &infoHash, const Path &folder);

        void setHandle(const lt::torrent_handle &handle);
        void handlePiece(const lt::read_piece_alert *alert);
        void close(const QString &reason);
        void giveWay();

        QPointer<SessionImpl> m_session;
        lt::torrent_handle m_handle;
        InfoHash m_infoHash;
        Path m_folder;              // empty for a torrent from the list
        QList<int> m_wanted;
        QSet<int> m_asked;
        QHash<int, QByteArray> m_pieces;
        QList<int> m_order;         // of m_pieces, the oldest first
        qint64 m_held = 0;
    };
}
