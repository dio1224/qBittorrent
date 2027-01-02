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

#include <functional>

#include <QList>
#include <QString>
#include <QStringList>

#include "gui/search/lookfor.h"

class QJsonObject;

namespace BitTorrent
{
    class Torrent;
}

struct ReleaseInfo;

// Dio: everything the panel under the list can say about a download, and which of it somebody wants to see
namespace AboutFacts
{
    enum class Group
    {
        About,          // the film, the album
        Release,        // this version of it
        Download,
        Sharing,
        Technical
    };

    struct Kind
    {
        QString key;
        QString label;
        Group group = Group::About;
        bool isUsual = false;       // shown unless somebody takes it away
    };

    // A name in a text that leads somewhere
    struct Spot
    {
        int from = 0;
        int length = 0;
        LookFor look;
    };

    // A label and what it says
    struct Fact
    {
        QString key;
        QString label;
        QString text;
        QString link;               // a web address, "folder:" or "user:"
        int lines = 2;              // at most
        QList<Spot> spots;
        QStringList faces;          // of the ones in the spots, as web addresses. Empty: there are none
    };

    // What others thought of it
    struct Score
    {
        QString by;                 // "IMDb", "Rotten Tomatoes", "Audience". Empty: just the stars
        QString value;              // "7.2", "85%"
        QString link;               // the page that says so

        QString text() const;
    };

    // An episode, a track or a chapter
    struct Part
    {
        QString number;
        QString name;
        QString detail;             // how long it is, or when it was on
        QString more;               // who else plays on it
        bool isMain = false;        // the one that was downloaded
        bool isHeading = false;     // "Disc 2"
        LookFor look;
    };

    // What stands at the top
    struct Head
    {
        QString title;
        LookFor titleLook;
        QString second;             // "S2, E3 \u00B7 The Name of the Episode", the artist
        QList<Spot> secondSpots;
        bool isByName = false;      // the second line is whoever made it, and stands out
        QStringList facts;          // "Drama, Fantasy", "2011", "58 min"
        QList<Score> scores;
        QStringList badges;         // "4K", "Dolby Vision"
        QString story;
        QString symbol;             // for when there's no picture
        bool isSquare = false;      // a cover, not a poster
        QString partsTitle;
        LookFor partsLook;
        QList<Part> parts;
    };

    // What it's about: a download, or a search result whose files may be known already
    struct Thing
    {
        QString name;
        std::function<QStringList ()> files;        // with their folders
        std::function<QString ()> largest;          // of them
    };

    const QList<Kind> &kinds();
    QString groupTitle(Group group);

    bool isShown(const QString &key);
    void setShown(const QString &key, bool isShown);
    bool isUsual();                 // nothing was changed
    void showUsual();

    // About: see Titles::of()
    Head headOf(const Thing &thing, const QJsonObject &about, const ReleaseInfo &release);
    Head headOf(const BitTorrent::Torrent *torrent, const QJsonObject &about, const ReleaseInfo &release);
    QList<Fact> factsOf(const QString &torrentName, const QJsonObject &about, const ReleaseInfo &release);      // of the film, the album
    QList<Fact> factsOf(const BitTorrent::Torrent *torrent, const QJsonObject &about, const ReleaseInfo &release);
}
