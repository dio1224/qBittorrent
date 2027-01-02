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

#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>
#include <QStringList>

#include "base/path.h"
#include "base/search/searchhandler.h"
#include "morefrom.h"

class QTimer;

// Dio: release groups and uploaders you follow. What they have put out is looked for once a day, and when their list is opened. It's kept,
// and what wasn't there when you last looked is new. It's only a list: nothing is downloaded
class Following final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Following)

public:
    struct Page
    {
        QString id;
        QString user;
        QString site;           // of an uploader: the search plugin. Empty for a group
        QString address;        // the page with everything of theirs, if it's known
        qint64 added = 0;
        qint64 looked = 0;      // when that last worked, in seconds
        qint64 tried = 0;
        int count = 0;          // releases, each once
        QStringList fresh;      // what's new, by name as Listing::normalizedName() has it
        bool isLooking = false;

        MoreFrom more() const { return {.subject = {}, .user = user, .site = site}; }
        bool isPerson() const { return !site.isEmpty(); }
    };

    explicit Following(QObject *parent = nullptr);
    ~Following() override;

    static Following *instance();
    static bool isOne(const QString &id);           // it's one of these, not an ordinary search
    static QString listing(const SearchResult &result);     // the same one, whenever it's found

    const QList<Page> &pages() const;
    const Page *page(const QString &id) const;      // null: not any more
    QString idOf(const MoreFrom &more) const;       // empty: isn't followed
    // Only whole groups and people, not one show of theirs
    static bool isPossible(const MoreFrom &more);

    QString follow(const MoreFrom &more, const QString &address = {}, const QList<SearchResult> &known = {});
    void stop(const QString &id);
    // isAsked: you're there, so a site may check for a person. By itself it only asks the ones that answer without
    void look(const QString &id, bool isAsked);
    void lookIfOld(const QString &id);
    void lookAll();
    void seen(const QString &id);

    // The newest first
    QList<SearchResult> results(const QString &id) const;

signals:
    void changed();
    void arrived(const QString &id);                // there's something its list didn't have

private:
    struct Job
    {
        QString id;
        bool isAsked = false;
        MoreFrom::Plan plan;
        QStringList lists;                          // the queries for which a site shows everything of theirs
        QString running;
        QList<SearchResult> came;
        bool hasAnswer = false;
    };

    Page *find(const QString &id);
    void lookAround();
    void startNext();
    void goOn();
    void take();
    static QString nameOf(const SearchResult &result);
    Path fileOf(const QString &id) const;
    void load();
    void save() const;
    void saveResults(const QString &id, const QList<SearchResult> &results) const;

    static Following *m_instance;

    QList<Page> m_pages;
    QList<std::pair<QString, bool>> m_waiting;      // and whether they were asked for
    Job m_job;
    QPointer<SearchHandler> m_handler;
    QTimer *m_timer = nullptr;
};
