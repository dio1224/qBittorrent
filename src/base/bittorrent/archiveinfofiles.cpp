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

#include "archiveinfofiles.h"

#include <algorithm>
#include <chrono>

#include <QTimer>
#include <QUrl>

#include "base/global.h"
#include "base/logger.h"
#include "base/path.h"
#include "base/settingvalue.h"
#include "downloadpriority.h"
#include "session.h"
#include "torrent.h"

using namespace BitTorrent;
using namespace std::chrono_literals;

namespace
{
    const qint64 WAIT_TIME = 5 * 60 * 1000;
    const qlonglong MAX_INFO_FILE_SIZE = 20 * 1024 * 1024;

    bool isDownloading(const Torrent *torrent)
    {
        switch (torrent->state())
        {
        case TorrentState::ForcedDownloading:
        case TorrentState::Downloading:
        case TorrentState::StalledDownloading:
            return true;
        default:
            return false;
        }
    }

    bool isFromInternetArchive(const Torrent *torrent)
    {
        const QList<QUrl> urls = torrent->urlSeeds();
        return std::any_of(urls.cbegin(), urls.cend(), [](const QUrl &url)
        {
            const QString host = url.host();
            return (host == u"archive.org") || host.endsWith(u".archive.org");
        });
    }

    bool isInfoFile(const QString &name)
    {
        return name.endsWith(u"_meta.xml") || name.endsWith(u"_meta.sqlite")
            || name.endsWith(u"_files.xml") || name.endsWith(u"_reviews.xml");
    }

    // The unfinished files, if every one of them is an info file of the site; otherwise nothing
    QList<int> missingInfoFiles(const Torrent *torrent)
    {
        const QList<DownloadPriority> priorities = torrent->filePriorities();
        const QList<qreal> progress = torrent->filesProgress();
        const int count = torrent->filesCount();
        if ((priorities.size() != count) || (progress.size() != count))
            return {};

        QList<int> missing;
        for (int i = 0; i < count; ++i)
        {
            if ((priorities.at(i) == DownloadPriority::Ignored) || (progress.at(i) >= 1) || (torrent->fileSize(i) <= 0))
                continue;
            if ((torrent->fileSize(i) > MAX_INFO_FILE_SIZE) || !isInfoFile(torrent->filePath(i).filename()))
                return {};
            missing.append(i);
        }

        // Nothing but info files in it: they are what was asked for
        return (missing.size() < count) ? missing : QList<int> {};
    }
}

ArchiveInfoFiles::ArchiveInfoFiles(QObject *parent)
    : QObject(parent)
    , m_timer {new QTimer(this)}
{
    m_clock.start();
    connect(m_timer, &QTimer::timeout, this, &ArchiveInfoFiles::check);
    m_timer->start(1min);
}

void ArchiveInfoFiles::check()
{
    const Session *session = Session::instance();
    if (!session)
        return;

    const SettingValue<bool> enabled {u"Dio/SkipArchiveInfoFiles"_s};
    if (!enabled.get(true) || session->isPaused())
    {
        m_waitingSince.clear();
        return;
    }

    const qint64 now = m_clock.elapsed();
    QHash<TorrentID, qint64> waitingSince;
    for (Torrent *torrent : asConst(session->torrents()))
    {
        if (!torrent->hasMetadata() || !isDownloading(torrent) || !isFromInternetArchive(torrent))
            continue;

        const QList<int> missing = missingInfoFiles(torrent);
        if (missing.isEmpty())
            continue;

        const qint64 since = m_waitingSince.value(torrent->id(), now);
        if ((now - since) < WAIT_TIME)
        {
            waitingSince.insert(torrent->id(), since);
            continue;
        }

        QList<DownloadPriority> priorities = torrent->filePriorities();
        for (const int index : missing)
            priorities[index] = DownloadPriority::Ignored;
        torrent->prioritizeFiles(priorities);
        LogMsg(tr("Everything in \"%1\" is complete except the Internet Archive's own info files, which the site has changed since. "
            "They are skipped so the download can finish. Files skipped: %2").arg(torrent->name(), QString::number(missing.size())));
    }
    m_waitingSince = waitingSince;
}
