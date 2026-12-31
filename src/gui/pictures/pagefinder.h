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

#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

#include "gui/search/morefrom.h"

class SearchHandler;
struct SearchResult;

namespace BitTorrent
{
    class Torrent;
}

// Dio: the page of a download that came without one. The search sites are asked for its name, but only those that answer
// ordinary requests, and only the listing of the very same torrent counts.
class PageFinder final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(PageFinder)

public:
    struct Found
    {
        QString page;
        MoreFrom::Uploader uploader;
        bool isSure = false;        // the torrent itself is the same, not only its name and size
        int seeds = 0;
    };

    PageFinder(const BitTorrent::Torrent *torrent, QObject *parent);
    ~PageFinder() override;

signals:
    // The surest first
    void done(const QList<PageFinder::Found> &found);

private:
    void take(const QList<SearchResult> &results);
    void over(SearchHandler *handler);
    void finish();

    QSet<QString> m_hashes;
    QString m_name;
    qint64 m_size = 0;
    QList<Found> m_found;
    QList<SearchHandler *> m_handlers;
    bool m_isEnding = false;
    bool m_isDone = false;
};
