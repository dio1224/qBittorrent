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
#include <QJsonArray>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QWidget>

// How much room is left on this Mac and on the NAS. Looked at now and then, away from the window: a NAS that dropped off can keep one waiting
class Storage final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Storage)

public:
    struct Disk
    {
        QString id;             // "mac" or "nas"
        qint64 free = 0;        // what the Finder says
        qint64 total = 0;
        qint64 now = 0;         // without what macOS would clear away first

        bool operator==(const Disk &) const = default;
        QString name() const;
        double used() const;
        bool isLow() const;     // not enough for one large movie, or nearly full
        QString rest() const;   // what's to say about the difference
    };

    static Storage *instance();

    QList<Disk> disks() const;
    QJsonArray toJson() const;  // for the phone

signals:
    void changed();

private:
    Storage();

    void look();
    void ask(const QString &id, const QString &path);
    void take(const QString &id, const Disk &disk);

    QList<Disk> m_disks;
    QSet<QString> m_waiting;
};

// Both of them as bars, at the foot of the sidebar
class StorageBars final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(StorageBars)

public:
    explicit StorageBars(QWidget *parent = nullptr);

    int neededHeight() const;

signals:
    void heightChanged();

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    int m_count = 0;
};
