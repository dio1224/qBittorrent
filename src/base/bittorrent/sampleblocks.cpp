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

#include "sampleblocks.h"

#include <algorithm>
#include <array>

#include <libtorrent/download_priority.hpp>

#include "base/global.h"

using namespace BitTorrent;
using namespace std::chrono_literals;

namespace
{
    const int BLOCK = 16 * 1024;
    const qint64 MOST_HELD = 96LL * 1024 * 1024;
    const int MOST_ASKED = 3;               // of them at once for the same block
    const auto PATIENCE = 900ms;            // then somebody else is asked for it, too
    const auto LOST = 20s;
    const int LEAST_WAITING = 16;           // blocks on their way from one of them
    const int MOST_WAITING = 160;
    const int TURN = 8;                     // blocks of a part before it's the next part's turn

    // A site that serves the files as they are, instead of somebody who shares them. libtorrent asks it for whole pieces,
    // and what comes is looked at on the way
    class SampleSite final : public lt::peer_plugin
    {
    public:
        explicit SampleSite(const std::shared_ptr<SampleBlocks> &blocks)
            : m_blocks {blocks}
        {
        }

    private:
        bool on_piece(const lt::peer_request &request, const lt::span<const char> data) override
        {
            if (!m_blocks->isStopped())
                m_blocks->take(nullptr, request, data);
            return false;
        }

        bool write_request(const lt::peer_request &request) override
        {
            return !m_blocks->isStopped() && (m_blocks->kind() == SampleBlocks::Kind::Asleep) && !m_blocks->isWantedPiece(static_cast<int>(request.piece));
        }

        std::shared_ptr<SampleBlocks> m_blocks;
    };
}

// ---- The app's half

std::shared_ptr<SampleBlocks> SampleBlocks::make()
{
    // the last one to let go of it may be libtorrent's thread
    return {new SampleBlocks, [](SampleBlocks *blocks) { blocks->deleteLater(); }};
}

void SampleBlocks::setInfo(const std::shared_ptr<const lt::torrent_info> &info)
{
    const std::lock_guard lock {m_mutex};
    m_info = info;
    m_perPiece = info ? std::max(1, ((info->piece_length() + BLOCK - 1) / BLOCK)) : 1;
}

void SampleBlocks::setKind(const Kind kind)
{
    m_kind = kind;
}

void SampleBlocks::put(const int piece, const QByteArrayView data)
{
    if (m_isStopped)
        return;
    {
        const std::lock_guard lock {m_mutex};
        if (!m_info)
            return;
        const qint64 first = static_cast<qint64>(piece) * m_perPiece;
        for (int i = 0; (static_cast<qint64>(i) * BLOCK) < data.size(); ++i)
        {
            // a piece may be large, and only some of it is wanted
            if (m_have.contains(first + i) || !m_isWanted.contains(first + i))
                continue;
            const QByteArray block = data.mid((static_cast<qsizetype>(i) * BLOCK), BLOCK).toByteArray();
            m_have.insert((first + i), block);
            m_order.append(first + i);
            m_held += block.size();
        }
    }
    if (!m_isTold.exchange(true))
        emit arrived();
}

// Only then a site is asked for it: it gives whole pieces, and that is a lot
bool SampleBlocks::isWantedPiece(const int piece) const
{
    const std::lock_guard lock {m_mutex};
    return std::ranges::any_of(m_wanted, [this, piece](const qint64 block) { return (block / m_perPiece) == piece; });
}

bool SampleBlocks::isStopped() const
{
    return m_isStopped;
}

SampleBlocks::Kind SampleBlocks::kind() const
{
    return m_kind;
}

qint64 SampleBlocks::blockAt(const qint64 place) const
{
    const qint64 length = m_info->piece_length();
    return ((place / length) * m_perPiece) + ((place % length) / BLOCK);
}

qint64 SampleBlocks::blockOf(const lt::peer_request &request) const
{
    return (static_cast<qint64>(static_cast<int>(request.piece)) * m_perPiece) + (request.start / BLOCK);
}

lt::peer_request SampleBlocks::requestFor(const qint64 block) const
{
    const lt::piece_index_t piece {static_cast<int>(block / m_perPiece)};
    const int start = static_cast<int>(block % m_perPiece) * BLOCK;
    return {.piece = piece, .start = start, .length = std::min(BLOCK, (m_info->piece_size_for_req(piece) - start))};
}

bool SampleBlocks::want(const QList<Part> &parts, const QList<Part> &asked)
{
    const std::lock_guard lock {m_mutex};
    if (!m_info)
        return false;

    struct Run
    {
        qint64 next = 0;
        qint64 last = 0;
    };
    const auto runsOf = [this](const QList<Part> &list)
    {
        std::vector<Run> runs;
        for (const Part &part : list)
        {
            const qint64 to = std::min<qint64>(part.to, m_info->total_size());
            if ((part.from >= 0) && (part.from < to))
                runs.push_back({.next = blockAt(part.from), .last = blockAt(to - 1)});
        }
        return runs;
    };

    QSet<qint64> isWanted;
    for (const Run &run : runsOf(parts))
    {
        for (qint64 block = run.next; block <= run.last; ++block)
            isWanted.insert(block);
    }
    std::vector<qint64> wanted;
    QSet<qint64> isListed;
    std::vector<Run> runs = runsOf(asked);
    bool isNew = false;
    for (bool isAny = true; isAny;)
    {
        isAny = false;
        for (Run &run : runs)
        {
            for (int i = 0; (i < TURN) && (run.next <= run.last); ++i, ++run.next)
            {
                isAny = true;
                if (isListed.contains(run.next))
                    continue;
                isListed.insert(run.next);
                wanted.push_back(run.next);
                if (!isNew && !m_have.contains(run.next) && !m_isWanted.contains(run.next))
                    isNew = true;
            }
        }
    }
    m_wanted = std::move(wanted);
    m_isWanted = std::move(isWanted);
    return isNew;
}

bool SampleBlocks::isWaiting() const
{
    const std::lock_guard lock {m_mutex};
    return std::ranges::any_of(m_wanted, [this](const qint64 block) { return !m_have.contains(block); });
}

QByteArray SampleBlocks::read(const qint64 from, const qint64 most) const
{
    const std::lock_guard lock {m_mutex};
    QByteArray data;
    if (!m_info || (from < 0))
        return data;

    const qint64 end = std::min<qint64>((from + most), m_info->total_size());
    for (qint64 place = from; place < end;)
    {
        const auto iter = m_have.constFind(blockAt(place));
        if (iter == m_have.cend())
            break;
        const qint64 inBlock = (place % m_info->piece_length()) % BLOCK;
        const qint64 count = std::min<qint64>((iter->size() - inBlock), (end - place));
        if (count <= 0)
            break;
        data.append((iter->constData() + inBlock), count);
        place += count;
    }
    return data;
}

bool SampleBlocks::has(const qint64 from, const qint64 to) const
{
    const std::lock_guard lock {m_mutex};
    if (!m_info || (from < 0))
        return false;
    const qint64 end = std::min<qint64>(to, m_info->total_size());
    for (qint64 place = from; place < end;)
    {
        if (!m_have.contains(blockAt(place)))
            return false;
        const qint64 inPiece = place % m_info->piece_length();
        place += std::min<qint64>((BLOCK - (inPiece % BLOCK)), (m_info->piece_length() - inPiece));
    }
    return true;
}

void SampleBlocks::stop()
{
    m_isStopped = true;
    const std::lock_guard lock {m_mutex};
    m_wanted.clear();
    m_isWanted.clear();
    m_have.clear();
    m_order.clear();
    m_held = 0;
}

void SampleBlocks::heard()
{
    m_isTold = false;
}

qint64 SampleBlocks::received() const
{
    return m_received;
}

int SampleBlocks::connected() const
{
    return m_connected;
}

int SampleBlocks::open() const
{
    return m_open;
}

QString SampleBlocks::account() const
{
    return u"asked %1 took %2 twice %3 stray %4"_s.arg(QString::number(m_askedCount), QString::number(m_takenCount), QString::number(m_twiceCount), QString::number(m_strayCount));
}

// ---- The connections' half

void SampleBlocks::join(SamplePeer *peer)
{
    m_peers.push_back(peer);
    ++m_connected;
}

void SampleBlocks::leave(SamplePeer *peer, const bool wasOpen)
{
    if (std::erase(m_peers, peer) == 0)
        return;
    --m_connected;
    if (wasOpen)
        --m_open;
    release(peer);
    askAll();
}

void SampleBlocks::opened(SamplePeer *peer)
{
    ++m_open;
    ask(peer);
}

void SampleBlocks::closed(SamplePeer *peer)
{
    --m_open;
    release(peer);
    askAll();
}

// What it was asked for isn't coming from it any more
void SampleBlocks::release(SamplePeer *peer)
{
    for (const qint64 block : peer->waiting())
    {
        peer->forget(block);
        if (const auto iter = m_asked.find(block); iter != m_asked.end())
        {
            std::erase(iter->peers, peer);
            if (iter->peers.empty())
                m_asked.erase(iter);
        }
    }
}

void SampleBlocks::refused(SamplePeer *peer, const lt::peer_request &request)
{
    qint64 block = 0;
    {
        const std::lock_guard lock {m_mutex};
        if (!m_info)
            return;
        block = blockOf(request);
    }
    if (!peer->forget(block))
        return;
    if (const auto iter = m_asked.find(block); iter != m_asked.end())
    {
        std::erase(iter->peers, peer);
        if (iter->peers.empty())
            m_asked.erase(iter);
    }
}

bool SampleBlocks::take(SamplePeer *peer, const lt::peer_request &request, const lt::span<const char> data)
{
    if (m_isStopped)
        return false;

    bool isNew = false;
    qint64 block = 0;
    {
        const std::lock_guard lock {m_mutex};
        if (!m_info || (data.size() <= 0))
            return false;
        block = blockOf(request);
        // the rest of its download isn't kept here
        if ((m_kind == Kind::Downloading) && !m_isWanted.contains(block))
            return false;
        ++m_takenCount;
        m_received += data.size();
        if (m_have.contains(block))
            ++m_twiceCount;
        else if (!m_isWanted.contains(block))
            ++m_strayCount;
        if (!m_have.contains(block))
        {
            isNew = true;
            m_have.insert(block, QByteArray(data.data(), data.size()));
            m_order.append(block);
            m_held += data.size();
            for (qsizetype i = 0; (m_held > MOST_HELD) && (i < m_order.size());)
            {
                if (m_isWanted.contains(m_order[i]))
                {
                    ++i;
                    continue;
                }
                m_held -= m_have.take(m_order.takeAt(i)).size();
            }
        }
    }

    const bool isAsked = peer && peer->forget(block);
    if (const auto iter = m_asked.find(block); iter != m_asked.end())
    {
        // the others needn't send it any more
        for (SamplePeer *other : iter->peers)
        {
            if ((other != peer) && other->forget(block))
                other->cancel(block, request);
        }
        m_asked.erase(iter);
    }

    if (isNew && !m_isTold.exchange(true))
        emit arrived();
    if (peer)
        ask(peer);
    return isAsked;
}

void SampleBlocks::ask(SamplePeer *peer)
{
    const int room = peer->room();
    if (m_isStopped || !peer->isOpen() || (room <= 0))
        return;

    const Clock::time_point now = Clock::now();
    std::vector<std::pair<qint64, lt::peer_request>> picks;
    {
        const std::lock_guard lock {m_mutex};
        if (!m_info)
            return;
        // what nobody was asked for yet, then what somebody else is slow with
        for (const bool isAgain : {false, true})
        {
            for (const qint64 block : m_wanted)
            {
                if (static_cast<int>(picks.size()) >= room)
                    break;
                if (m_have.contains(block))
                    continue;
                const auto asked = m_asked.constFind(block);
                if ((asked != m_asked.cend()) != isAgain)
                    continue;
                if (isAgain && ((static_cast<int>(asked->peers.size()) >= MOST_ASKED) || ((now - asked->last) < PATIENCE)
                    || (std::ranges::find(asked->peers, peer) != asked->peers.end())))
                {
                    continue;
                }
                if (peer->has(static_cast<int>(block / m_perPiece)))
                    picks.emplace_back(block, requestFor(block));
            }
        }
    }

    for (const auto &[block, request] : picks)
    {
        Asked &asked = m_asked[block];
        asked.peers.push_back(peer);
        asked.last = now;
        ++m_askedCount;
        peer->ask(block, request);
    }
}

// A frame that is there doesn't need the rest of what was asked for it
void SampleBlocks::dropUnwanted()
{
    std::vector<std::pair<qint64, lt::peer_request>> unwanted;
    {
        const std::lock_guard lock {m_mutex};
        if (!m_info)
            return;
        for (auto iter = m_asked.cbegin(); iter != m_asked.cend(); ++iter)
        {
            if (!m_isWanted.contains(iter.key()))
                unwanted.emplace_back(iter.key(), requestFor(iter.key()));
        }
    }
    for (const auto &[block, request] : unwanted)
    {
        for (SamplePeer *peer : m_asked.take(block).peers)
        {
            if (peer->forget(block))
                peer->cancel(block, request);
        }
    }
}

void SampleBlocks::askAll()
{
    if (m_isStopped)
        return;
    dropUnwanted();
    // the quickest get to choose first
    std::vector<SamplePeer *> peers = m_peers;
    std::ranges::stable_sort(peers, [](const SamplePeer *left, const SamplePeer *right) { return left->m_pace > right->m_pace; });
    for (SamplePeer *peer : peers)
        ask(peer);
}

// ---- One of the ones who share it

SamplePeer::SamplePeer(const lt::peer_connection_handle &connection, const std::shared_ptr<SampleBlocks> &blocks)
    : m_connection {connection}
    , m_blocks {blocks}
{
    // one that has been there for a while
    if (!connection.is_connecting() && !connection.in_handshake())
        begin();
}

void SamplePeer::begin()
{
    if (m_isKnown)
        return;
    m_isKnown = true;
    m_isOpen = !m_connection.has_peer_choked();
    m_blocks->join(this);
    if (m_isOpen)
        m_blocks->opened(this);
}

SamplePeer::~SamplePeer()
{
    goAway();
}

void SamplePeer::goAway()
{
    if (m_isGone)
        return;
    m_isGone = true;
    if (m_isKnown)
        m_blocks->leave(this, m_isOpen);
}

bool SamplePeer::isOpen() const
{
    return m_isOpen && !m_isGone;
}

bool SamplePeer::has(const int piece) const
{
    return m_connection.native_handle() && m_connection.has_piece(lt::piece_index_t {piece});
}

int SamplePeer::room() const
{
    return m_limit - static_cast<int>(m_waiting.size());
}

std::vector<qint64> SamplePeer::waiting() const
{
    std::vector<qint64> blocks;
    blocks.reserve(m_waiting.size());
    for (const Waiting &waiting : m_waiting)
        blocks.push_back(waiting.block);
    return blocks;
}

bool SamplePeer::forget(const qint64 block)
{
    return std::erase_if(m_waiting, [block](const Waiting &waiting) { return waiting.block == block; }) > 0;
}

void SamplePeer::send(const char kind, const lt::peer_request &request)
{
    if (m_isGone || !m_connection.native_handle() || m_connection.is_disconnecting())
        return;

    // <length 13> <kind> <piece> <start> <length>
    std::array<char, 17> message {0, 0, 0, 13, kind};
    int at = 5;
    for (const quint32 number : {static_cast<quint32>(static_cast<int>(request.piece)), static_cast<quint32>(request.start), static_cast<quint32>(request.length)})
    {
        for (const int shift : {24, 16, 8, 0})
            message[at++] = static_cast<char>((number >> shift) & 0xFF);
    }
    m_connection.send_buffer(message.data(), static_cast<int>(message.size()));
}

void SamplePeer::ask(const qint64 block, const lt::peer_request &request)
{
    m_waiting.push_back({.block = block, .since = Clock::now()});
    send(6, request);
}

void SamplePeer::cancel([[maybe_unused]] const qint64 block, const lt::peer_request &request)
{
    send(8, request);
}

bool SamplePeer::on_handshake([[maybe_unused]] const lt::span<const char> data)
{
    begin();
    return true;
}

void SamplePeer::on_disconnect([[maybe_unused]] const lt::error_code &error)
{
    goAway();
}

bool SamplePeer::on_choke()
{
    if (m_isOpen)
    {
        m_isOpen = false;
        m_blocks->closed(this);
    }
    return false;
}

bool SamplePeer::on_unchoke()
{
    if (!m_isOpen && m_isKnown)
    {
        m_isOpen = true;
        m_blocks->opened(this);
    }
    return false;
}

bool SamplePeer::on_piece(const lt::peer_request &request, const lt::span<const char> data)
{
    if (m_blocks->isStopped())
        return false;
    // some say no with an empty one
    if (data.size() <= 0)
    {
        m_blocks->refused(this, request);
        return m_blocks->kind() != SampleBlocks::Kind::Downloading;
    }
    ++m_lately;
    if (m_limit < MOST_WAITING)
        ++m_limit;
    const bool isAsked = m_blocks->take(this, request, data);
    switch (m_blocks->kind())
    {
    case SampleBlocks::Kind::Asleep:
        return isAsked;     // it may be for another sample of it
    case SampleBlocks::Kind::Downloading:
        return false;       // the download can use it, too
    default:
        return true;
    }
}

bool SamplePeer::on_reject(const lt::peer_request &request)
{
    if (m_blocks->isStopped())
        return false;
    m_blocks->refused(this, request);
    return m_blocks->kind() == SampleBlocks::Kind::Hidden;
}

// libtorrent would like whole pieces. It may think that it asked for them
bool SamplePeer::write_request(const lt::peer_request &request)
{
    if (m_blocks->isStopped() || (m_blocks->kind() == SampleBlocks::Kind::Downloading))
        return false;
    if (m_blocks->kind() == SampleBlocks::Kind::Asleep)
        m_heldBack.push_back(request);
    return true;
}

void SamplePeer::tick()
{
    if (m_isGone || !m_isKnown)
        return;
    // somebody started its download for real: libtorrent waits for these
    if (!m_heldBack.empty() && (m_blocks->isStopped() || (m_blocks->kind() == SampleBlocks::Kind::Downloading)))
    {
        for (const lt::peer_request &request : m_heldBack)
            send(6, request);
        m_heldBack.clear();
    }
    if (m_blocks->isStopped())
        return;

    m_pace = (m_pace + m_lately) / 2;
    m_lately = 0;
    // about two seconds' worth on their way is enough
    m_limit = std::min(m_limit, std::max(LEAST_WAITING, static_cast<int>(m_pace * 2)));

    const Clock::time_point now = Clock::now();
    if (std::ranges::any_of(m_waiting, [now](const Waiting &waiting) { return (now - waiting.since) > LOST; }))
        m_blocks->release(this);
    m_blocks->ask(this);
}

// ---- On its way into libtorrent

SampleExtension::SampleExtension(const std::shared_ptr<SampleBlocks> &blocks)
    : m_blocks {blocks}
{
}

std::shared_ptr<lt::peer_plugin> SampleExtension::new_connection(const lt::peer_connection_handle &connection)
{
    if (m_blocks->isStopped())
        return {};
    if (connection.type() == lt::connection_type::bittorrent)
        return std::make_shared<SamplePeer>(connection, m_blocks);
    return std::make_shared<SampleSite>(m_blocks);
}
