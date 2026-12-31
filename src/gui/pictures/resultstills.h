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
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

class QTimer;

class Sample;

// Dio: a few stills from the files of search results whose pages show no pictures, by themselves: some results at a time, half
// a minute for each. They're kept, so the same result has them at once the next time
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
    State state(const QString &page) const;
    QString trouble(const QString &page) const;

signals:
    void changed(const QString &page);

private:
    struct List
    {
        QList<Wish> wishes;
        bool isInFront = false;
    };

    ResultStills();

    void next();
    void begin(const Wish &wish);
    void end(const QString &page, const QString &why);
    bool useKept(const Wish &wish);
    static QString prefix(const Wish &wish);

    QHash<const QObject *, List> m_lists;
    QHash<QString, State> m_states;
    QHash<QString, QString> m_troubles;
    QHash<QString, Sample *> m_working;
};
