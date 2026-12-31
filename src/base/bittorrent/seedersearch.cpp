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

#include "seedersearch.h"

#include <chrono>

#include <QTimer>

#include "base/global.h"
#include "base/logger.h"
#include "base/settingvalue.h"
#include "session.h"
#include "torrent.h"
#include "trackerentrystatus.h"

using namespace BitTorrent;
using namespace std::chrono_literals;

namespace
{
    const qint64 LEAVE_ALONE_TIME = 60 * 60 * 1000;

    bool isLookingForData(const Torrent *torrent)
    {
        switch (torrent->state())
        {
        case TorrentState::ForcedDownloading:
        case TorrentState::Downloading:
        case TorrentState::ForcedDownloadingMetadata:
        case TorrentState::DownloadingMetadata:
        case TorrentState::StalledDownloading:
            return true;
        default:
            return false;
        }
    }
}

SeederSearch::SeederSearch(QObject *parent)
    : QObject(parent)
    , m_timer {new QTimer(this)}
{
    m_clock.start();
    connect(m_timer, &QTimer::timeout, this, &SeederSearch::check);
    m_timer->start(1min);
}

void SeederSearch::check()
{
    const Session *session = Session::instance();
    if (!session)
        return;

    const SettingValue<bool> enabled {u"Dio/SearchForSeeders"_s};
    if (!enabled.get(true) || session->isPaused())
    {
        m_timings.clear();
        return;
    }

    const qint64 now = m_clock.elapsed();
    m_leaveAloneUntil.removeIf([now](const QHash<QString, qint64>::iterator &it) { return it.value() <= now; });

    QHash<TorrentID, SeederSearchTiming> timings;
    QStringList names;
    int asked = 0;
    for (Torrent *torrent : asConst(session->torrents()))
    {
        if (!isLookingForData(torrent))
            continue;

        SeederSearchTiming timing = m_timings.value(torrent->id());
        if (timing.update(torrent->downloadPayloadRate(), now))
        {
            asked += ask(torrent, now);
            names += torrent->name();
        }
        timings.insert(torrent->id(), timing);
    }
    m_timings = timings;

    // one line for all of them, or the log is full of these
    if (names.size() == 1)
        LogMsg(tr("Looking for more seeders: \"%1\". Trackers asked: %2").arg(names.first(), QString::number(asked)));
    else if (names.size() > 1)
        LogMsg(tr("Looking for more seeders for %1 downloads. Trackers asked: %2").arg(QString::number(names.size()), QString::number(asked)));
}

int SeederSearch::ask(Torrent *torrent, const qint64 now)
{
    const QList<TrackerEntryStatus> trackers = torrent->trackers();
    const auto clockNow = AnnounceTimePoint::clock::now();

    int asked = 0;
    for (int i = 0; i < trackers.size(); ++i)
    {
        const TrackerEntryStatus &tracker = trackers.at(i);
        if (tracker.isUpdating)
            continue;

        const QString key = torrent->id().toString() + u' ' + tracker.url;
        if (m_leaveAloneUntil.contains(key))
            continue;

        // It answered with an error of its own (such as "too many requests"): leave it to its own schedule for an hour
        if (tracker.state == TrackerEndpointState::TrackerError)
        {
            m_leaveAloneUntil.insert(key, (now + LEAVE_ALONE_TIME));
            continue;
        }

        // Private trackers can ban for asking sooner than they allow
        if (torrent->isPrivate() && (tracker.minAnnounceTime > clockNow))
            continue;

        torrent->forceReannounce(i);
        ++asked;
    }

    if (!torrent->isPrivate())
        torrent->forceDHTAnnounce();

    return asked;
}
