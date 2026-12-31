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

#include "base/path.h"

class QTimer;

class Sample;

// Dio: a few stills from the video of every search result, by themselves. Many results at a time: what's on screen first, then
// the ones that most people share. Each gets half a minute to be found, and the ones that nobody answered for get one more, longer
// try when all the others had their turn. The same torrent is only opened once, on however many sites it was found. They're
// deleted when no search shows the result any more.
class ResultStills final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ResultStills)

public:
    struct Wish
    {
        QString page;       // the pictures go to this one, see Pictures
        QString hash;       // of the torrent
        QString engine;
        QString link;       // a magnet or torrent link; without one it's found by its hash
        int seeds = -1;
        bool isInView = false;
    };

    enum class State
    {
        Unknown,
        Waiting,
        Working,
        Done,
        Failed
    };

    static ResultStills *instance();

    // The most important first. What isn't among them any more isn't begun
    void want(const QObject *who, const QList<Wish> &wishes, bool isInFront);
    // Somebody asked for this one: right away, whatever became of it before
    void makeNow(const Wish &wish);
    // Something else needs its torrent, as long as that exists
    void hold(const QString &page, const QObject *by);
    // Their search is gone, and so are the stills
    void forget(const QStringList &pages);

    State state(const QString &page) const;
    QString message(const QString &page) const;     // what it's doing, or why there are none
    bool isAskedFor(const QString &page) const;
    bool isOver(const QString &page) const;         // there won't be any

signals:
    void changed(const QString &page);

private:
    struct List
    {
        QList<Wish> wishes;
        bool isInFront = false;
    };

    struct Job
    {
        Wish wish;
        State state = State::Waiting;
        QSet<QString> pages;
        QList<Path> files;              // the new ones first, when somebody wanted others
        QList<Path> made;               // in this try, in the order of the film
        QString why;
        QString hash;                   // once it's known
        int tries = 0;
        int rounds = 0;                 // of asking for others
        bool isAsked = false;
        bool isHeld = false;
        Sample *maker = nullptr;
        QElapsedTimer since;            // this try
        QElapsedTimer quiet;            // since something came last
        qint64 received = 0;
        bool isOpen = false;            // it's known what's in it
    };

    ResultStills();

    static QString keyOf(const Wish &wish);
    void take(const Wish &wish);
    void nextSoon();
    void next();
    void begin(const QString &key);
    void check();
    void stop(Job &job, bool isInside);         // inside: it's the one that's telling this
    void end(const QString &key, const QString &why, bool isFinal, bool isInside = true);
    bool joinOther(const QString &key);
    void tell(const Job &job);

    QHash<const QObject *, List> m_lists;
    QHash<QString, Job> m_jobs;         // by torrent
    QHash<QString, QString> m_keys;     // page -> torrent
    QTimer *m_timer = nullptr;
    bool m_isNextDue = false;
};
