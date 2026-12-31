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

#include "contents.h"

#include <chrono>
#include <utility>

#include <QCoreApplication>
#include <QTimer>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/torrentinfo.h"
#include "base/global.h"
#include "sample.h"

using namespace std::chrono_literals;

namespace
{
    const qint64 PATIENCE = 50'000;     // ms, for somebody to answer
}

Contents::Contents()
    : QObject(qApp)
    , m_timer {new QTimer(this)}
{
    m_timer->setInterval(1s);
    connect(m_timer, &QTimer::timeout, this, [this]
    {
        if (m_isLooking && (m_since.elapsed() > PATIENCE))
            fail(tr("Nobody who shares it answered"));
    });
}

Contents *Contents::instance()
{
    static auto *instance = new Contents;
    return instance;
}

QString Contents::torrentOf(const Wish &wish) const
{
    const QString known = m_torrents.value(wish.page);
    return known.isEmpty() ? wish.hash.toLower() : known;
}

Contents::State Contents::state(const Wish &wish) const
{
    if (m_known.contains(torrentOf(wish)))
        return State::Known;
    if (m_isLooking && (m_wish.page == wish.page))
        return State::Looking;
    return m_failed.contains(wish.page) ? State::Failed : State::Unknown;
}

QString Contents::message(const Wish &wish) const
{
    return (m_isLooking && (m_wish.page == wish.page)) ? m_message : m_failed.value(wish.page);
}

QList<Contents::File> Contents::files(const Wish &wish) const
{
    return m_known.value(torrentOf(wish));
}

void Contents::want(const Wish &wish)
{
    if (m_known.contains(torrentOf(wish)) || (m_isLooking && (m_wish.page == wish.page)))
        return;
    stop();
    m_failed.remove(wish.page);
    m_wish = wish;
    m_isLooking = true;
    m_message = tr("Getting the list");
    m_since.start();
    m_timer->start();
    begin();
    emit changed();
}

void Contents::letGo(const Wish &wish)
{
    if (m_isLooking && ((m_wish.page == wish.page) || (!wish.hash.isEmpty() && (torrentOf(m_wish) == torrentOf(wish)))))
        stop();
}

void Contents::begin()
{
    auto *reader = new Sample(this);
    m_reader = reader;
    connect(reader, &Sample::changed, this, [this, reader]
    {
        if (reader != m_reader)
            return;
        if (reader->state() == Sample::State::Failed)
        {
            // stills are being made from it, and that's how it's read, too
            if (reader->isElsewhere())
            {
                m_reader = nullptr;
                reader->deleteLater();
                QTimer::singleShot(1500ms, this, [this, page = m_wish.page]
                {
                    if (m_isLooking && !m_reader && (m_wish.page == page))
                        begin();
                });
                return;
            }
            return fail(reader->message());
        }
        if (reader->sources() > 0)
            m_message = (reader->sources() == 1) ? tr("Asking somebody who shares it") : tr("Asking %1 people who share it").arg(reader->sources());
        else if (reader->state() == Sample::State::Info)
            m_message = tr("Looking for somebody who shares it");
        emit changed();
    });
    reader->openResult(m_wish.engine, (m_wish.link.isEmpty() ? (u"magnet:?xt=urn:btih:"_s + m_wish.hash) : m_wish.link));
}

void Contents::stop()
{
    m_isLooking = false;
    m_message.clear();
    m_timer->stop();
    if (Sample *reader = std::exchange(m_reader, nullptr))
    {
        reader->disconnect(this);
        reader->deleteLater();
    }
}

void Contents::fail(const QString &why)
{
    m_failed[m_wish.page] = why;
    stop();
    emit changed();
}

void Contents::learn(const BitTorrent::InfoHash &hash, const BitTorrent::TorrentInfo &info)
{
    const QString torrent = hash.toTorrentID().toString();
    if (!m_known.contains(torrent))
    {
        QList<File> &files = m_known[torrent];
        const int count = info.filesCount();
        files.reserve(count);
        for (int i = 0; i < count; ++i)
            files.append({.path = info.filePath(i).data(), .size = info.fileSize(i)});
    }
    if (m_isLooking && ((m_reader && (m_reader->infoHash() == hash)) || (m_wish.hash.toLower() == torrent)))
    {
        m_torrents[m_wish.page] = torrent;
        m_failed.remove(m_wish.page);
        // it's in the middle of telling this
        QMetaObject::invokeMethod(this, [this, page = m_wish.page]
        {
            if (m_wish.page == page)
                stop();
            emit changed();
        }, Qt::QueuedConnection);
        return;
    }
    emit changed();
}
