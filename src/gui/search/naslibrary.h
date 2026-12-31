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

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>

#include "plexlibrary.h"

class QThread;

// Dio: the movies and shows that are on the NAS, for the Ownership column. Mediawright knows which folders those are; other ones
// can be chosen here. Only the folders are read again and again: what a file is like is looked at once, as long as it stays
// the same.
class NasLibrary final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(NasLibrary)

public:
    static NasLibrary *instance();

    QStringList folders() const;
    bool isOwnChoice() const;                       // chosen here, not in Mediawright
    void setFolders(const QStringList &folders);    // none: Mediawright's again

    bool isReading() const;
    QString statusText() const;
    void refresh();
    void refreshIfStale();
    QList<PlexLibrary::Item> items() const;

signals:
    void changed();

private:
    // One file, and what's known about it
    struct Entry
    {
        qint64 size = 0;
        qint64 time = 0;
        bool isRead = false;
        int resolution = 0;
        int hdr = 0;
        int sourceTier = 2;
    };

    NasLibrary();

    static QHash<QString, Entry> findFiles(const QStringList &folders, const QHash<QString, Entry> &known, QStringList &away);
    static void readFile(const QString &path, Entry &entry);
    static bool makeItem(const QString &path, const QStringList &folders, const Entry &entry, QList<PlexLibrary::Item> &items);
    void take(const QHash<QString, Entry> &files, const QStringList &away, bool isFinal);
    void load();
    void save() const;

    QHash<QString, Entry> m_files;
    QList<PlexLibrary::Item> m_items;
    QStringList m_away;             // folders that couldn't be reached the last time
    int m_left = 0;                 // files that are still to be looked at
    QDateTime m_updated;
    QPointer<QThread> m_worker;
};
