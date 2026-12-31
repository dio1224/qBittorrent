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
#include <QDateTime>
#include <QDir>

#include "base/global.h"
#include "base/utils/fs.h"
#include "sessionimpl.h"

using namespace BitTorrent;

namespace
{
    // A player goes back and forth between a file's index and where it plays, so more than the last part is kept
    const qint64 MOST_HELD = 96 * 1024 * 1024;
    const int LEAST_KEPT = 4;
}

SampleTorrent::SampleTorrent(SessionImpl *session, const InfoHash &infoHash, const Path &folder)
    : QObject(session)
    , m_session {session}
    , m_infoHash {infoHash}
    , m_folder {folder}
{
}

SampleTorrent::~SampleTorrent()
{
    if (m_session)
        m_session->closeSample(this);
}

Path SampleTorrent::folder()
{
    static const Path path = []
    {
        const QDir temp {Utils::Fs::tempPath().data()};
        for (const QFileInfo &left : asConst(temp.entryInfoList({u"samples-*"_s}, (QDir::Dirs | QDir::NoDotAndDotDot))))
        {
            // another copy of the app may be running
            if (left.lastModified().daysTo(QDateTime::currentDateTime()) >= 1)
                Utils::Fs::removeDirRecursively(Path(left.absoluteFilePath()));
        }
        return Utils::Fs::tempPath() / Path(u"samples-%1"_s.arg(QCoreApplication::applicationPid()));
    }();
    return path;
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

QByteArray SampleTorrent::piece(const int index) const
{
    return m_pieces.value(index);
}

bool SampleTorrent::isComing(const int index) const
{
    if (!m_handle.is_valid())
        return false;
    try
    {
        return !isPaused() || m_handle.have_piece(lt::piece_index_t(index));
    }
    catch (const std::exception &)
    {
        return false;
    }
}

void SampleTorrent::want(const QList<int> &pieces)
{
    if (!m_handle.is_valid())
        return;

    try
    {
        for (const int index : asConst(m_wanted))
        {
            if (pieces.contains(index) || !m_asked.remove(index))
                continue;
            m_handle.reset_piece_deadline(lt::piece_index_t(index));
            if (isHidden())
                m_handle.piece_priority(lt::piece_index_t(index), lt::dont_download);
        }

        for (qsizetype i = 0; i < pieces.size(); ++i)
        {
            const int index = pieces[i];
            if (m_pieces.contains(index) || m_asked.contains(index))
                continue;
            m_asked.insert(index);
            if (isHidden())
                m_handle.piece_priority(lt::piece_index_t(index), lt::top_priority);
            m_handle.set_piece_deadline(lt::piece_index_t(index), static_cast<int>(i * 400), lt::torrent_handle::alert_when_available);
        }
        m_wanted = pieces;
    }
    catch (const std::exception &) {}  // it went away just now
}

SampleTorrent::Traffic SampleTorrent::traffic() const
{
    if (!m_handle.is_valid())
        return {};

    try
    {
        const lt::torrent_status status = m_handle.status({});
        return {.seeds = status.num_seeds, .peers = status.num_peers, .known = std::max(status.list_peers, status.list_seeds)
            , .speed = status.download_payload_rate, .received = status.total_payload_download};
    }
    catch (const std::exception &)
    {
        return {};
    }
}

void SampleTorrent::setHandle(const lt::torrent_handle &handle)
{
    m_handle = handle;
    if (hasMetadata())
        emit metadataReceived();
}

void SampleTorrent::handlePiece(const lt::read_piece_alert *alert)
{
    const int index = static_cast<int>(alert->piece);
    if (!m_asked.remove(index) || alert->error || !alert->buffer)
        return;  // no longer needed, or given up on

    m_pieces.insert(index, QByteArray(alert->buffer.get(), alert->size));
    m_order.append(index);
    m_held += alert->size;
    while ((m_held > MOST_HELD) && (m_order.size() > LEAST_KEPT))
        m_held -= m_pieces.take(m_order.takeFirst()).size();

    emit pieceReady(index);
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
