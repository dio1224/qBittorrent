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

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

#include "resultstills.h"

namespace BitTorrent
{
    class InfoHash;
    class TorrentInfo;
}

class QTimer;

class Sample;

// Dio: which files are in a search result, before it's downloaded. The torrent itself says that: a site hands it over or, with a
// magnet link, somebody who shares it. It's asked for once and remembered until the app is closed.
class Contents final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Contents)

public:
    using Wish = ResultStills::Wish;

    struct File
    {
        QString path;
        qint64 size = 0;
    };

    enum class State
    {
        Unknown,
        Looking,
        Known,
        Failed
    };

    static Contents *instance();

    // Somebody looks at this one now. The one before isn't asked for any longer
    void want(const Wish &wish);
    // Something else needs its torrent, and will tell what's in it
    void letGo(const Wish &wish);
    // From whatever has just read a torrent
    void learn(const BitTorrent::InfoHash &hash, const BitTorrent::TorrentInfo &info);

    State state(const Wish &wish) const;
    QString message(const Wish &wish) const;        // what it's doing, or why there's no list
    QList<File> files(const Wish &wish) const;

signals:
    void changed();

private:
    Contents();

    QString torrentOf(const Wish &wish) const;
    void begin();
    void stop();
    void fail(const QString &why);

    QHash<QString, QList<File>> m_known;        // by torrent
    QHash<QString, QString> m_torrents;         // page -> torrent
    QHash<QString, QString> m_failed;           // page -> why
    Wish m_wish;                                // the one that's asked for
    bool m_isLooking = false;
    QString m_message;
    Sample *m_reader = nullptr;
    QElapsedTimer m_since;
    QTimer *m_timer = nullptr;
};
