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
#include <QSet>
#include <QString>

#include "base/search/searchhandler.h"
#include "releasekey.h"

class QTimer;

// Dio: the same torrent on another site. Some sites only hand out the way to a torrent when their own button is pressed, others want to see a person
// first. What has the same name and size elsewhere is the same torrent: its stills come from there, and it can be downloaded from there. Everything that any
// search finds is remembered for that. Other sites are only asked for films and shows, one search at a time with a rest in between, and one search answers for
// all the versions of a film.
class TwinFinder final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TwinFinder)

public:
    struct Wish
    {
        QString page;       // stands for the result
        QString name;
        qint64 size = 0;
    };

    struct Twin
    {
        QString link;       // a magnet or a torrent file. Empty when none is known
        QString site;
        int seeds = 0;
        bool isSame = false;    // by its name and size. Otherwise it's the same film, just as large: good enough for stills
    };

    static TwinFinder *instance();

    void learn(const QList<SearchResult> &results);
    // The most important first. What isn't among them any more isn't looked for
    void want(const QObject *who, const QList<Wish> &wishes, bool isInFront);
    // Somebody wants to have this one: it's looked for by its whole name as well, right away
    void wantNow(const Wish &wish);

    void forget();

    Twin of(const QString &page) const;
    bool isLooking(const QString &page) const;

signals:
    void found(const QString &page);
    // There's nothing more to come for this one
    void over(const QString &page);
    // A search has begun or ended
    void changed();

private:
    struct Listed
    {
        ReleaseKey key;
        qint64 size = 0;
        int seeds = 0;
        QString link;
        QString site;
    };

    struct Case
    {
        Wish wish;
        ReleaseKey key;
        Twin twin;
        QStringList queries;    // that are still to be asked
        bool isAsked = false;
        bool isOver = false;
    };

    struct List
    {
        QList<Wish> wishes;
        qsizetype taken = 0;        // so many of them are cases by now
        bool isInFront = false;
    };

    TwinFinder();

    Case &take(const Wish &wish);
    bool match(Case &one, const Listed &listed) const;
    void tryAll(Case &one);
    void read(const QList<SearchResult> &results);
    void work();
    void next();
    void finish();
    void settle();

    QHash<QString, Case> m_cases;                   // by page
    QHash<QString, QList<Listed>> m_listed;         // by the title of what it is
    qsizetype m_count = 0;
    QList<SearchResult> m_fresh;                    // found, and not looked at yet
    QHash<const QObject *, List> m_lists;
    QHash<const QObject *, int> m_asked;            // how many searches were begun for somebody's list
    QSet<QString> m_done;                           // queries
    QString m_query;
    SearchHandler *m_handler = nullptr;
    QTimer *m_work = nullptr;
    QTimer *m_rest = nullptr;
    QTimer *m_limit = nullptr;
    QElapsedTimer m_since;
};
