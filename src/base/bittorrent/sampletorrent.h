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
#include "sampleblocks.h"
#include "torrentinfo.h"

namespace BitTorrent
{
    class SessionImpl;

    // Dio: parts of a torrent on demand, for samples and stills: just the bytes that are asked for, see SampleBlocks. Either a
    // torrent of its own, which is in no list and is gone with this object, or one from the list. What that one has already is
    // read from the disk, and if it's stopped, it's woken up for as long as this takes. Made by Session::openSample().
    class SampleTorrent final : public QObject
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(SampleTorrent)

    public:
        ~SampleTorrent() override;

        using Part = SampleBlocks::Part;

        static Path folder();       // where they keep their parts; what an earlier run left there is cleared
        static QStringList trackers();      // the big ones anybody can ask

        InfoHash infoHash() const;
        bool isHidden() const;      // not one from the list
        bool isPaused() const;      // nothing more is coming
        bool hasMetadata() const;
        TorrentInfo info() const;

        // What is here from this place in the torrent on, up to so many bytes. Empty when it isn't (yet): see want()
        QByteArray read(qint64 from, qint64 most) const;
        bool has(const Part &part) const;
        QList<Part> onDisk(const Part &part) const;     // the stretches of it that a torrent from the list has already
        bool isComing(qint64 from) const;   // it's here, or somebody may still send it
        // What's needed next, in this order. Everything else is left alone
        void want(const QList<Part> &parts);
        void nudge();               // a few times a second, while something is waited for

        struct Traffic
        {
            int seeds = 0;
            int peers = 0;
            int open = 0;           // of them, the ones who'd send something
            int known = 0;          // sources it has heard of
            qint64 speed = 0;
            qint64 received = 0;
        };
        Traffic traffic() const;
        QString account() const;    // for tests

    signals:
        void metadataReceived();
        void arrived();
        void failed(const QString &reason);
        void replaced();            // it's being downloaded for real from now on, so this one is over

    private:
        friend class SessionImpl;

        SampleTorrent(SessionImpl *session, const InfoHash &infoHash, const Path &folder);

        void setHandle(const lt::torrent_handle &handle);
        void handleMetadata();
        void handlePiece(const lt::read_piece_alert *alert);
        bool isOnDisk(int piece);
        void close(const QString &reason);
        void giveWay();

        QPointer<SessionImpl> m_session;
        lt::torrent_handle m_handle;
        InfoHash m_infoHash;
        Path m_folder;              // empty for a torrent from the list
        std::shared_ptr<SampleBlocks> m_blocks;
        QSet<int> m_raised;         // pieces that libtorrent was told about, so it's interested in the ones who have them
        QHash<int, bool> m_onDisk;  // of a torrent from the list: pieces that are there already
        QSet<int> m_reading;
        QList<int> m_missing;       // pieces: what's wanted now, and isn't there
        int m_nudges = 0;
    };
}
