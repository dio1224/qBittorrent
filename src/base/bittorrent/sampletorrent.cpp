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
#include "sampletorrent.h"

#include <algorithm>

#include <libtorrent/alert_types.hpp>
#include <libtorrent/download_priority.hpp>
#include <libtorrent/torrent_status.hpp>

#include <QCoreApplication>

#include "base/global.h"
#include "base/utils/fs.h"
#include "extensiondata.h"
#include "sessionimpl.h"

using namespace BitTorrent;

SampleTorrent::SampleTorrent(SessionImpl *session, const InfoHash &infoHash, const Path &folder)
    : QObject(session)
    , m_session {session}
    , m_infoHash {infoHash}
    , m_folder {folder}
{
    m_blocks = SampleBlocks::make();
    connect(m_blocks.get(), &SampleBlocks::arrived, this, [this]
    {
        m_blocks->heard();
        emit arrived();
    });
}

SampleTorrent::~SampleTorrent()
{
    if (m_session)
        m_session->closeSample(this);
}

Path SampleTorrent::folder()
{
    return Utils::Fs::tempPath() / Path(u"samples-%1"_s.arg(QCoreApplication::applicationPid()));
}

QStringList SampleTorrent::trackers()
{
    return {u"udp://tracker.opentrackr.org:1337/announce"_s, u"udp://open.stealth.si:80/announce"_s, u"udp://tracker.torrent.eu.org:451/announce"_s
        , u"udp://open.demonii.com:1337/announce"_s, u"udp://exodus.desync.com:6969/announce"_s, u"udp://open.tracker.cl:1337/announce"_s
        , u"udp://tracker.theoks.net:6969/announce"_s, u"udp://tracker.qu.ax:6969/announce"_s, u"udp://explodie.org:6969/announce"_s
        , u"udp://tracker.dler.org:6969/announce"_s, u"udp://tracker-udp.gbitt.info:80/announce"_s, u"udp://tracker.t-rb.org:6969/announce"_s};
}

InfoHash SampleTorrent::infoHash() const
{
    return m_infoHash;
}

bool SampleTorrent::isHidden() const
{
    return !m_folder.isEmpty();
}

bool SampleTorrent::isPaused() const
{
    if (!m_session || m_session->isPaused())
        return true;
    return m_handle.is_valid() && (m_handle.flags() & lt::torrent_flags::paused);
}

bool SampleTorrent::hasMetadata() const
{
    return m_handle.is_valid() && m_handle.torrent_file();
}

TorrentInfo SampleTorrent::info() const
{
    if (!m_handle.is_valid())
        return {};
    const std::shared_ptr<const lt::torrent_info> info = m_handle.torrent_file();
    return info ? TorrentInfo(*info) : TorrentInfo();
}

QByteArray SampleTorrent::read(const qint64 from, const qint64 most) const
{
    return m_blocks->read(from, most);
}

bool SampleTorrent::has(const Part &part) const
{
    return m_blocks->has(part.from, part.to);
}

QList<SampleTorrent::Part> SampleTorrent::onDisk(const Part &part) const
{
    QList<Part> places;
    if (isHidden() || !m_handle.is_valid())
        return places;
    try
    {
        const std::shared_ptr<const lt::torrent_info> info = m_handle.torrent_file();
        if (!info)
            return places;
        // all of them at once: each question has to wait for libtorrent's own thread
        const lt::torrent_status status = m_handle.status(lt::torrent_handle::query_pieces);
        const qint64 length = info->piece_length();
        const qint64 end = std::min<qint64>(part.to, info->total_size());
        for (qint64 from = std::max<qint64>(0, part.from); from < end;)
        {
            const int piece = static_cast<int>(from / length);
            const qint64 next = std::min(end, ((piece + 1) * length));
            if (status.is_seeding || ((piece < status.pieces.size()) && status.pieces[lt::piece_index_t(piece)]))
            {
                if (!places.isEmpty() && (places.last().to == from))
                    places.last().to = next;
                else
                    places.append({.from = from, .to = next});
            }
            from = next;
        }
    }
    catch (const std::exception &) {}  // it went away just now
    return places;
}

bool SampleTorrent::isComing([[maybe_unused]] const qint64 from) const
{
    return m_handle.is_valid() && !isPaused();
}

bool SampleTorrent::isOnDisk(const int piece)
{
    if (isHidden())
        return false;
    if (const auto iter = m_onDisk.constFind(piece); iter != m_onDisk.cend())
        return *iter;
    return m_onDisk[piece] = m_handle.have_piece(lt::piece_index_t(piece));
}

void SampleTorrent::want(const QList<Part> &parts)
{
    if (!m_handle.is_valid())
        return;
    const std::shared_ptr<const lt::torrent_info> info = m_handle.torrent_file();
    if (!info)
        return;

    try
    {
        // what's on the disk already is read from there
        const qint64 length = info->piece_length();
        QList<Part> missing;
        QList<int> pieces;
        QList<int> reads;
        for (const Part &part : parts)
        {
            const qint64 to = std::min<qint64>(part.to, info->total_size());
            for (qint64 from = std::max<qint64>(0, part.from); from < to;)
            {
                const int piece = static_cast<int>(from / length);
                const qint64 next = std::min(to, ((piece + 1) * length));
                if (isOnDisk(piece))
                {
                    if (!m_blocks->has(from, next) && !m_reading.contains(piece) && !reads.contains(piece))
                        reads.append(piece);
                }
                else
                {
                    if (!pieces.contains(piece))
                        pieces.append(piece);
                    if (!missing.isEmpty() && (missing.last().to == from))
                        missing.last().to = next;
                    else
                        missing.append({.from = from, .to = next});
                }
                from = next;
            }
        }

        m_missing = pieces;
        // all of them count as wanted, or what is read is thrown away
        const bool isNew = m_blocks->want(parts, missing);
        for (const int piece : asConst(reads))
        {
            m_reading.insert(piece);
            m_handle.read_piece(lt::piece_index_t(piece));
        }

        // who has them gets to know that they're wanted. None is ever taken back: without anything to load a torrent counts
        // as finished, and is let go of by the others
        std::vector<std::pair<lt::piece_index_t, lt::download_priority_t>> changes;
        if (isHidden() && m_raised.isEmpty() && !pieces.isEmpty())
        {
            std::vector<lt::download_priority_t> all {static_cast<std::size_t>(info->num_pieces()), lt::dont_download};
            for (const int index : asConst(pieces))
            {
                m_raised.insert(index);
                all[static_cast<std::size_t>(index)] = lt::top_priority;
            }
            m_handle.prioritize_pieces(all);
        }
        for (const int index : asConst(pieces))
        {
            if (!isHidden() || m_raised.contains(index))
                continue;
            m_raised.insert(index);
            changes.emplace_back(lt::piece_index_t(index), lt::top_priority);
        }
        if (!changes.empty())
            m_handle.prioritize_pieces(changes);
        if (isNew)
            nudge();
    }
    catch (const std::exception &) {}  // it went away just now
}

// The connections live in libtorrent's own thread, and so does everything that's asked of them
void SampleTorrent::nudge()
{
    if (!m_handle.is_valid())
        return;
    try
    {
        // libtorrent asks the network that needs no trackers for one torrent every few seconds only
        if (++m_nudges; (m_nudges == 2) || (m_nudges == 24))
            m_handle.force_dht_announce();
        if (!m_blocks->isWaiting())
            return;
        // Nobody shares it, but there may be a site that serves it. Only libtorrent itself can ask that one, for whole pieces
        if (!isHidden() && ((m_nudges % 10) == 0) && (m_blocks->connected() == 0))
        {
            for (int i = 0; i < std::min<int>(8, static_cast<int>(m_missing.size())); ++i)
                m_handle.set_piece_deadline(lt::piece_index_t(m_missing[i]), 0);
        }
        m_handle.add_extension([blocks = m_blocks](const lt::torrent_handle &, LTClientData) -> std::shared_ptr<lt::torrent_plugin>
        {
            blocks->askAll();
            return {};
        });
    }
    catch (const std::exception &) {}
}

SampleTorrent::Traffic SampleTorrent::traffic() const
{
    if (!m_handle.is_valid())
        return {};

    try
    {
        const lt::torrent_status status = m_handle.status({});
        return {.seeds = status.num_seeds, .peers = m_blocks->connected(), .open = m_blocks->open(), .known = std::max(status.list_peers, status.list_seeds)
            , .speed = status.download_payload_rate, .received = (isHidden() ? status.total_payload_download : m_blocks->received())};
    }
    catch (const std::exception &)
    {
        return {};
    }
}

QString SampleTorrent::account() const
{
    return m_blocks->account();
}

void SampleTorrent::setHandle(const lt::torrent_handle &handle)
{
    m_handle = handle;
    if (hasMetadata())
        handleMetadata();
    else
        nudge();
}

void SampleTorrent::handleMetadata()
{
    m_blocks->setInfo(m_handle.torrent_file());
    emit metadataReceived();
}

void SampleTorrent::handlePiece(const lt::read_piece_alert *alert)
{
    const int index = static_cast<int>(alert->piece);
    if (!m_reading.remove(index))
        return;
    // somebody else has it, then
    if (alert->error || !alert->buffer)
        m_onDisk[index] = false;
    else
        m_blocks->put(index, QByteArrayView(alert->buffer.get(), alert->size));
    emit arrived();
}

void SampleTorrent::close(const QString &reason)
{
    if (m_session)
        m_session->closeSample(this);
    emit failed(reason);
}

void SampleTorrent::giveWay()
{
    if (m_session)
        m_session->closeSample(this);
    emit replaced();
}
