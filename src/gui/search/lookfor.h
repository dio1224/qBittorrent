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

#include <QMetaType>
#include <QString>
#include <QStringList>

class QJsonObject;

struct ReleaseInfo;

// Dio: what a click on a name looks for: the show, one of its episodes, whoever played in it. In a tab of its own, in the same
// quality as the one it was clicked at
struct LookFor
{
    QString pattern;            // "Game of Thrones S01E02", "Sean Bean"
    QString name;               // as it's said: "The Kingsroad"
    bool isPerson = false;      // or a studio. No site knows who played in what, so their films and shows are offered as well
    QStringList quality;        // "2160p", "DV", "REMUX"

    bool isEmpty() const { return pattern.isEmpty(); }
    // For the tab's own filters, where each of them can be changed or taken away
    QStringList filterRows() const;
    // "Find The Kingsroad in 2160p DV REMUX"
    QString tip() const;

    static QStringList qualityOf(const ReleaseInfo &release, const QString &name);
    // As release names spell it: "Dont Say a Word", "Spider Man No Way Home"
    static QString plain(const QString &title);
    // A film by its year, a season, an episode
    static LookFor movie(const QString &title, int year, const QStringList &quality);
    static LookFor show(const QString &title, int season, int episode, const QString &name, const QStringList &quality);
    static LookFor person(const QString &name, const QStringList &quality);

    // As it goes to the phone and comes back. Mediawright says it its own way: "kind", "title", "year", "season"...
    QJsonObject toJson() const;
    static LookFor fromJson(const QJsonObject &json);
};

Q_DECLARE_METATYPE(LookFor)
