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

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <vector>

#include <libtorrent/extensions.hpp>
#include <libtorrent/peer_connection_handle.hpp>
#include <libtorrent/peer_request.hpp>
#include <libtorrent/span.hpp>
#include <libtorrent/torrent_info.hpp>

#include <QByteArray>
#include <QByteArrayView>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>

namespace BitTorrent
{
    class SamplePeer;

    // Dio: small parts of a torrent, from anywhere in it. libtorrent only loads whole pieces, and those can be 16 MB, while a
    // still needs half a megabyte. So this asks the ones who share the torrent for just the blocks (16 KB) that are needed.
    // They're kept in memory, nothing is written to the disk.
    // One half of it is for the app, the other is only used by the connections, in libtorrent's own thread.
    class SampleBlocks final : public QObject
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(SampleBlocks)

    public:
        // In bytes, counted from the beginning of the torrent; "to" isn't part of it
        struct Part
        {
            qint64 from = 0;
            qint64 to = 0;
        };

        // What its torrent does besides
        enum class Kind
        {
            Hidden,         // nothing, it's only open for this
            Asleep,         // it's in the list, but stopped: nothing either
            Downloading     // its download goes on
        };

        static std::shared_ptr<SampleBlocks> make();

        // ---- The app's half

        void setInfo(const std::shared_ptr<const lt::torrent_info> &info);
        void setKind(Kind kind);
        // The most urgent first; "asked" are the ones that the others are asked for, the rest comes from the disk. True when
        // there's something new to ask for
        bool want(const QList<Part> &parts, const QList<Part> &asked);
        bool isWaiting() const;         // something that's wanted isn't here
        // What is here from this place on, up to so much
        QByteArray read(qint64 from, qint64 most) const;
        bool has(qint64 from, qint64 to) const;
        void put(int piece, QByteArrayView data);       // from the disk
        void stop();
        void heard();                   // arrived() may be sent again
        qint64 received() const;
        int connected() const;
        int open() const;               // the ones who send when they're asked
        QString account() const;        // for tests: what was asked for and what came

        // ---- The connections' half

        void join(SamplePeer *peer);
        void leave(SamplePeer *peer, bool wasOpen);
        void opened(SamplePeer *peer);
        void closed(SamplePeer *peer);
        void refused(SamplePeer *peer, const lt::peer_request &request);
        bool take(SamplePeer *peer, const lt::peer_request &request, lt::span<const char> data);    // was it asked for that?
        bool isStopped() const;
        Kind kind() const;
        bool isWantedPiece(int piece) const;
        void ask(SamplePeer *peer);
        void askAll();

    signals:
        void arrived();                 // from libtorrent's thread; one at a time

    private:
        using Clock = std::chrono::steady_clock;

        struct Asked
        {
            std::vector<SamplePeer *> peers;
            Clock::time_point last;
        };

        SampleBlocks() = default;

        friend class SamplePeer;

        qint64 blockAt(qint64 place) const;
        qint64 blockOf(const lt::peer_request &request) const;
        lt::peer_request requestFor(qint64 block) const;
        void release(SamplePeer *peer);
        void dropUnwanted();

        mutable std::mutex m_mutex;     // for what both halves use
        std::shared_ptr<const lt::torrent_info> m_info;
        int m_perPiece = 1;             // blocks
        std::vector<qint64> m_wanted;       // from the others
        QSet<qint64> m_isWanted;            // from wherever
        QHash<qint64, QByteArray> m_have;
        QList<qint64> m_order;          // of m_have, the oldest first
        qint64 m_held = 0;
        std::atomic_bool m_isStopped = false;
        std::atomic<Kind> m_kind = Kind::Hidden;
        std::atomic_bool m_isTold = false;
        std::atomic_int m_connected = 0;
        std::atomic_int m_open = 0;
        std::atomic<qint64> m_received = 0;
        std::atomic_int m_askedCount = 0;
        std::atomic_int m_takenCount = 0;
        std::atomic_int m_twiceCount = 0;
        std::atomic_int m_strayCount = 0;

        // only the connections' half
        std::vector<SamplePeer *> m_peers;
        QHash<qint64, Asked> m_asked;
    };

    class SamplePeer final : public lt::peer_plugin
    {
    public:
        SamplePeer(const lt::peer_connection_handle &connection, const std::shared_ptr<SampleBlocks> &blocks);
        ~SamplePeer() override;

        bool isOpen() const;
        bool has(int piece) const;
        int room() const;               // for more requests
        void ask(qint64 block, const lt::peer_request &request);
        void cancel(qint64 block, const lt::peer_request &request);
        bool forget(qint64 block);      // it's no longer waited for
        std::vector<qint64> waiting() const;

    private:
        using Clock = std::chrono::steady_clock;

        struct Waiting
        {
            qint64 block = 0;
            Clock::time_point since;
        };

        bool on_handshake(lt::span<const char> data) override;
        void on_disconnect(const lt::error_code &error) override;
        bool on_choke() override;
        bool on_unchoke() override;
        bool on_piece(const lt::peer_request &request, lt::span<const char> data) override;
        bool on_reject(const lt::peer_request &request) override;
        bool write_request(const lt::peer_request &request) override;
        void tick() override;

        void begin();
        void goAway();
        void send(char kind, const lt::peer_request &request);

        lt::peer_connection_handle m_connection;
        std::shared_ptr<SampleBlocks> m_blocks;
        std::vector<Waiting> m_waiting;
        std::vector<lt::peer_request> m_heldBack;   // libtorrent's own, of a torrent that may be started for real meanwhile
        bool m_isOpen = false;
        bool m_isGone = false;
        bool m_isKnown = false;         // it answered, so it counts
        int m_limit = 16;
        int m_lately = 0;               // blocks since the last tick
        double m_pace = 0;              // blocks a second

        friend class SampleBlocks;
    };

    // Attached to a torrent that's opened for samples, or to one from the list for as long as that takes. After that it does nothing
    class SampleExtension final : public lt::torrent_plugin
    {
    public:
        explicit SampleExtension(const std::shared_ptr<SampleBlocks> &blocks);

    private:
        std::shared_ptr<lt::peer_plugin> new_connection(const lt::peer_connection_handle &connection) override;

        std::shared_ptr<SampleBlocks> m_blocks;
    };

    // How it gets there: what a torrent carries with it when it's added
    struct SampleTag
    {
        std::shared_ptr<SampleBlocks> blocks;
    };
}
