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
#include <utility>

#include <QHash>
#include <QList>
#include <QMetaType>
#include <QString>
#include <QStringList>

#include "releaseinfo.h"

class QJsonObject;
class QMenu;

// Dio: more of what a group or a person has put out: only what belongs to one show, film, artist or author, or everything
struct MoreFrom
{
    // Somebody who uploads things to a site
    struct Uploader
    {
        QString name;
        QString page;           // with everything of theirs
        QString site;           // its search plugin

        static QString siteOf(const QString &page);     // the search plugin for this page's site
        bool isSame(const Uploader &other) const;
        QJsonObject toJson() const;
        static Uploader fromJson(const QJsonObject &json);
    };

    // The searches that find it
    struct Plan
    {
        QStringList queries;
        QStringList plugins;
        QHash<QString, QStringList> sitesOf;    // of the queries that aren't for all of the plugins
    };

    QString subject;            // "Game of Thrones", "Miles Davis"; empty: everything
    QString user;               // empty: whoever put it there
    QString site;               // of an uploader; "*" for one who was typed. Empty for a group, which is known by the names

    bool isEmpty() const { return user.isEmpty() && subject.isEmpty(); }
    // As it's typed in the search box: "Game of Thrones PB69", "user:TvTeam Game of Thrones"
    QString pattern() const;
    static MoreFrom fromPattern(const QString &pattern);
    Plan plan(const QStringList &plugins) const;

    // What's connected to it: the same show, the same artist
    static QString subjectOf(const ReleaseInfo::Names &names);
    // What there is for one result or download, and how a menu calls it. Nothing when nobody is known
    static QList<std::pair<QString, MoreFrom>> choices(const ReleaseInfo::Names &names, const QList<Uploader> &uploaders);
    // Who can be followed there: the group, and the uploaders whose site has a list of theirs. See following.h
    struct Who;
    static QList<Who> people(const ReleaseInfo::Names &names, const QList<Uploader> &uploaders);
    static void fillMenu(QMenu *menu, const ReleaseInfo::Names &names, const QList<Uploader> &uploaders, const std::function<void (const MoreFrom &more)> &open);
};

struct MoreFrom::Who
{
    MoreFrom more;
    QString name;               // "FraMeSToR", "TvTeam on 1337x"
    QString page;

    QString label() const;      // "Follow FraMeSToR", "Stop Following FraMeSToR"
    bool isFollowed() const;
    QString turn() const;       // does that, and says what it is now
};

Q_DECLARE_METATYPE(MoreFrom)
