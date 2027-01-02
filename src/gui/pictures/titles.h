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

#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

#include "base/bittorrent/infohash.h"
#include "base/path.h"

class QTimer;

namespace BitTorrent
{
    class Torrent;
}

struct Picture;
struct ReleaseInfo;

// Dio: what a download is: the film or the show with its cast, the album with its tracks, the book, the game. It's looked up
// once, by its name and what's inside, with services that are open to everyone, and stays with its pictures for as long as the
// download is in the list. What search results are is looked up the same way, for as long as the app is open.
class Titles final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Titles)

public:
    enum class Art
    {
        Poster,         // or the cover
        Backdrop,       // wide
        Logo            // the title's own lettering
    };

    explicit Titles(QObject *parent = nullptr);
    ~Titles() override;

    static Titles *instance();

    // Looks it up unless that's been done. The one that somebody looks at also gets its pictures back, should they be missing
    void want(const BitTorrent::Torrent *torrent, bool isShown);
    // For a search result. All the versions of a film have the same id, so it's only looked up once. Not valid: its name doesn't say what it is
    static BitTorrent::TorrentID idOf(const ReleaseInfo &release);
    bool isKnown(const BitTorrent::TorrentID &id) const;        // or nobody knows it
    void wantResult(const QString &name, const ReleaseInfo &release);
    // "title", "year", "cast"..., see dio_titles.py. Empty when it isn't known
    QJsonObject of(const BitTorrent::TorrentID &id) const;
    bool isLooking(const BitTorrent::TorrentID &id) const;
    // Null until it's here, see artReady()
    QImage art(const BitTorrent::TorrentID &id, Art art);
    bool hasArt(const BitTorrent::TorrentID &id, Art art) const;
    // Where it's kept once it's here
    Path artFile(const BitTorrent::TorrentID &id, Art art) const;
    // It in the place of a still, for as long as there is none: the wide one when there is one. Empty when it isn't here
    QList<Picture> asStill(const BitTorrent::TorrentID &id) const;
    // The same for a download. What it is gets looked up the first time somebody looks at it
    QList<Picture> artOf(const BitTorrent::Torrent *torrent);
    bool isArtAsked(const BitTorrent::TorrentID &id) const;
    static QString nameOf(Art art);         // "poster"
    void forgetResults();                   // what was only looked up for searches

signals:
    void changed(const BitTorrent::TorrentID &id);
    void artReady(const BitTorrent::TorrentID &id);

private:
    struct Title
    {
        QJsonObject about;
        QString kind;               // it was taken for
        qint64 asked = 0;           // when
        bool knewFiles = false;     // what's inside was known then
        int rules = 1;              // names were understood by
        QString name = {};          // of a search result
        int failures = 0;           // in a row
    };

    void know(const QString &key, const QJsonObject &about, bool isGood);
    void askAgain(const BitTorrent::TorrentID &id);
    void fetchArt(const BitTorrent::TorrentID &id);
    void forget(const BitTorrent::TorrentID &id);
    void load();
    void save();
    void saveSoon();

    static Titles *m_instance;

    Path m_folder;
    QHash<BitTorrent::TorrentID, Title> m_titles;
    QSet<BitTorrent::TorrentID> m_asking;
    QSet<BitTorrent::TorrentID> m_results;  // these aren't downloads
    QSet<BitTorrent::TorrentID> m_artAsked;
    QSet<QString> m_fetching;               // files
    QSet<QString> m_missing;                // nobody has them any more
    QHash<QString, QImage> m_images;        // of the ones that were looked at last
    QStringList m_imageOrder;
    QSet<QString> m_reading;
    QTimer *m_saveTimer = nullptr;
};
