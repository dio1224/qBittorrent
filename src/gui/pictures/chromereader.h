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

#include <QDeadlineTimer>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>

class QJsonObject;
class QTcpServer;
class QTcpSocket;
class QTimer;

// Dio: pages of sites that check for a robot, the way your own Chrome shows them. The Mediawright extension opens them one after
// another in one small window and hands over what they show. When a site shows its check, it's left alone from then on: that is
// for you to answer
class ChromeReader final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ChromeReader)

public:
    static ChromeReader *instance();

    bool canRead(const QString &site) const;
    // The most important first
    void setWanted(const QStringList &pages);
    // A new search: you may have answered a site's check, or opened Chrome, since the last one
    void startAfresh();
    // What a search needs and couldn't get by itself, before any page for pictures. done() gets the page the way the site sent it, or
    // nothing, and whether the site wants to see a person first. It's called once, now or later
    using Done = std::function<void (const QString &html, bool isAsking)>;
    void fetch(const QString &page, Done done);
    // Where a search plugin asks for a page (see helpers.py). Empty when Chrome or its extension isn't there
    QString door();
    // In front of you, for a check that's yours to answer
    static void show(const QString &page);

signals:
    void pageRead(const QString &page, const QString &html);
    void pageFailed(const QString &page);
    void siteAsks(const QString &site);

private:
    ChromeReader();

    void open();
    void read(QTcpSocket *socket);
    void take(const QByteArray &data);
    void answer();
    void say(const QJsonObject &o);
    void over();
    QString nextPage();
    void finish(const QString &page, const QString &html, bool isAsking);
    void fetchFor(QTcpSocket *plugin, const QString &page);

    QTcpServer *m_server = nullptr;
    QString m_key;
    QString m_doorKey;
    struct Urgent
    {
        QString page;
        Done done;
    };
    QList<Urgent> m_urgent;
    Done m_done;                    // who waits for the page that's being read, when it's for a search
    QString m_pair;                 // the word the extension knows this Mac's apps by
    QStringList m_wanted;
    QSet<QString> m_asking;         // sites that showed their check
    QString m_page;                 // what's being read, and the word for it
    QString m_token;
    int m_deaf = 0;                 // how often nobody answered
    int m_old = 0;                  // how often an extension answered that doesn't know how to do this yet
    QDeadlineTimer m_rest;          // for it to take in its newer self
    bool m_isOpen = false;
    QPointer<QTcpSocket> m_waiting; // the extension, for the next one
    int m_idle = 0;
    QTimer *m_watch = nullptr;
    QTimer *m_hold = nullptr;
};
