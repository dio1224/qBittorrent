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

#include "following.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include <QDateTime>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>

#include "base/global.h"
#include "base/net/vpnline.h"
#include "base/profile.h"
#include "base/search/searchpluginmanager.h"
#include "base/utils/foreignapps.h"
#include "base/utils/fs.h"
#include "base/utils/io.h"
#include "listing.h"
#include "releaseinfo.h"

using namespace std::chrono_literals;

namespace
{
    const QString PREFIX = u"follow-"_s;
    const qint64 DAY = 23 * 3600;           // a little less, so it stays at the same time of the day
    const qint64 HOUR = 3600;
    const qsizetype MOST = 3000;

    bool isSameName(const QString &one, const QString &other)
    {
        return one.compare(other, Qt::CaseInsensitive) == 0;
    }

    qint64 now()
    {
        return QDateTime::currentSecsSinceEpoch();
    }

    QJsonObject toJson(const SearchResult &result)
    {
        QJsonObject json {{u"n"_s, result.fileName}, {u"l"_s, result.fileUrl}, {u"s"_s, result.fileSize}, {u"u"_s, result.nbSeeders}, {u"d"_s, result.nbLeechers}
            , {u"e"_s, result.engineName}, {u"h"_s, result.siteUrl}, {u"p"_s, result.descrLink}};
        if (result.pubDate.isValid())
            json[u"t"_s] = result.pubDate.toSecsSinceEpoch();
        if (!result.uploader.isEmpty())
            json[u"w"_s] = result.uploader;
        if (!result.uploaderUrl.isEmpty())
            json[u"a"_s] = result.uploaderUrl;
        return json;
    }

    SearchResult resultOf(const QJsonObject &json)
    {
        SearchResult result;
        result.fileName = json[u"n"_s].toString();
        result.fileUrl = json[u"l"_s].toString();
        result.fileSize = json[u"s"_s].toInteger();
        result.nbSeeders = json[u"u"_s].toInteger();
        result.nbLeechers = json[u"d"_s].toInteger();
        result.engineName = json[u"e"_s].toString();
        result.siteUrl = json[u"h"_s].toString();
        result.descrLink = json[u"p"_s].toString();
        if (const qint64 date = json[u"t"_s].toInteger(); date > 0)
            result.pubDate = QDateTime::fromSecsSinceEpoch(date);
        result.uploader = json[u"w"_s].toString();
        result.uploaderUrl = json[u"a"_s].toString();
        return result;
    }
}

Following *Following::m_instance = nullptr;

Following::Following(QObject *parent)
    : QObject(parent)
    , m_timer {new QTimer(this)}
{
    m_instance = this;
    load();
    m_timer->setInterval(5min);
    connect(m_timer, &QTimer::timeout, this, &Following::lookAround);
    m_timer->start();
}

Following::~Following()
{
    if (m_handler)
    {
        m_handler->disconnect(this);
        m_handler->cancelSearch();
    }
    m_instance = nullptr;
}

Following *Following::instance()
{
    return m_instance;
}

bool Following::isOne(const QString &id)
{
    return id.startsWith(PREFIX);
}

bool Following::isPossible(const MoreFrom &more)
{
    return more.subject.isEmpty() && !more.user.isEmpty();
}

const QList<Following::Page> &Following::pages() const
{
    return m_pages;
}

const Following::Page *Following::page(const QString &id) const
{
    const auto iter = std::ranges::find(m_pages, id, &Page::id);
    return (iter != m_pages.cend()) ? &*iter : nullptr;
}

Following::Page *Following::find(const QString &id)
{
    return const_cast<Page *>(std::as_const(*this).page(id));
}

QString Following::idOf(const MoreFrom &more) const
{
    if (!isPossible(more))
        return {};
    const auto iter = std::ranges::find_if(m_pages, [&more](const Page &page) { return isSameName(page.user, more.user) && (page.site == more.site); });
    return (iter != m_pages.cend()) ? iter->id : QString();
}

QString Following::follow(const MoreFrom &more, const QString &address, const QList<SearchResult> &known)
{
    if (!isPossible(more))
        return {};
    if (const QString id = idOf(more); !id.isEmpty())
        return id;

    qint64 number = QDateTime::currentMSecsSinceEpoch();
    while (page(PREFIX + QString::number(number)))
        ++number;
    Page added {.id = (PREFIX + QString::number(number)), .user = more.user, .site = more.site, .address = address, .added = now()};
    // what's in the list it was followed from
    QSet<QString> names;
    for (const SearchResult &result : known)
        names.insert(nameOf(result));
    added.count = static_cast<int>(names.size());
    saveResults(added.id, known);
    m_pages.append(added);
    std::ranges::sort(m_pages, [](const Page &left, const Page &right) { return left.user.compare(right.user, Qt::CaseInsensitive) < 0; });
    save();
    emit changed();
    look(added.id, true);
    return added.id;
}

void Following::stop(const QString &id)
{
    m_waiting.removeIf([&id](const std::pair<QString, bool> &one) { return one.first == id; });
    if (m_job.id == id)
    {
        if (m_handler)
        {
            m_handler->disconnect(this);
            m_handler->cancelSearch();
            m_handler->deleteLater();
            m_handler = nullptr;
        }
        m_job = {};
    }
    if (m_pages.removeIf([&id](const Page &page) { return page.id == id; }) > 0)
    {
        Utils::Fs::removeFile(fileOf(id));
        save();
        emit changed();
    }
    startNext();
}

void Following::seen(const QString &id)
{
    Page *page = find(id);
    if (!page || page->fresh.isEmpty())
        return;
    page->fresh.clear();
    save();
    emit changed();
}

void Following::lookAll()
{
    for (const Page &page : asConst(QList<Page>(m_pages)))
        look(page.id, true);
}

void Following::lookIfOld(const QString &id)
{
    if (const Page *page = this->page(id); page && ((now() - page->looked) > HOUR))
        look(id, true);
}

// Once a day, one after the other
void Following::lookAround()
{
    if (m_handler || !m_waiting.isEmpty() || Net::VpnLine::instance()->isWaiting())
        return;
    const auto iter = std::ranges::find_if(m_pages, [](const Page &page) { return ((now() - page.looked) > DAY) && ((now() - page.tried) > HOUR); });
    if (iter != m_pages.cend())
        look(iter->id, false);
}

void Following::look(const QString &id, const bool isAsked)
{
    Page *page = find(id);
    if (!page || page->isLooking || !Utils::ForeignApps::pythonInfo().isValid())
        return;
    page->isLooking = true;
    page->tried = now();
    m_waiting.append({id, isAsked});
    emit changed();
    startNext();
}

void Following::startNext()
{
    if (m_handler || !m_job.id.isEmpty() || m_waiting.isEmpty())
        return;
    const auto [id, isAsked] = m_waiting.takeFirst();
    const Page *page = this->page(id);
    if (!page)
        return startNext();
    m_job = {.id = id, .isAsked = isAsked, .plan = page->more().plan(SearchPluginManager::instance()->enabledPlugins())};
    for (const QString &query : asConst(m_job.plan.queries))
    {
        if (query.startsWith(u"user:"))
            m_job.lists.append(query);
    }
    goOn();
}

void Following::goOn()
{
    while (!m_job.plan.queries.isEmpty())
    {
        const QString query = m_job.plan.queries.takeFirst();
        QStringList plugins = m_job.plan.plugins;
        if (const auto iter = m_job.plan.sitesOf.constFind(query); iter != m_job.plan.sitesOf.cend())
            plugins.removeIf([&iter](const QString &plugin) { return !iter->contains(plugin); });
        if (plugins.isEmpty() || query.isEmpty())
            continue;

        m_job.running = query;
        SearchHandler *handler = SearchPluginManager::instance()->startSearch(query, u"all"_s, plugins, !m_job.isAsked);
        m_handler = handler;
        connect(handler, &SearchHandler::newSearchResults, this, [this](const QList<SearchResult> &results)
        {
            const Page *page = this->page(m_job.id);
            if (!page)
                return;
            const bool isList = m_job.lists.contains(m_job.running);
            for (SearchResult result : results)
            {
                if (result.fileUrl.isEmpty() || (result.nbSeeders < -1))
                    continue;
                // the list with everything of theirs doesn't always say whose it is
                if (isList && result.uploader.isEmpty())
                    result.uploader = page->user;
                const bool isGroups = page->site.isEmpty() || (page->site == u"*");
                if (isSameName(result.uploader, page->user) || (isGroups && isSameName(parseRelease(result.fileName).names.group, page->user)))
                    m_job.came.append(result);
            }
        });
        connect(handler, &SearchHandler::engineStatusesReported, this, [this](const QList<SearchEngineStatus> &statuses)
        {
            if (std::ranges::any_of(statuses, [](const SearchEngineStatus &status) { return (status.state == u"ok") || (status.state == u"empty"); }))
                m_job.hasAnswer = true;
        });
        const auto over = [this, handler]
        {
            // one that fails may say so twice
            if (m_handler != handler)
                return;
            handler->disconnect(this);
            handler->deleteLater();
            m_handler = nullptr;
            goOn();
        };
        connect(handler, &SearchHandler::searchFinished, this, over);
        connect(handler, &SearchHandler::searchFailed, this, over);
        return;
    }
    take();
}

// What came goes to what was there
void Following::take()
{
    const Job job = std::exchange(m_job, {});
    Page *page = find(job.id);
    if (!page)
        return startNext();
    page->isLooking = false;

    bool isMore = false;
    if (job.hasAnswer || !job.came.isEmpty())
    {
        QList<SearchResult> all = results(page->id);
        QHash<QString, qsizetype> places;
        QSet<QString> names;
        QSet<QString> sites;
        for (qsizetype i = 0; i < all.size(); ++i)
        {
            places.insert(listing(all.at(i)), i);
            names.insert(nameOf(all.at(i)));
            sites.insert(all.at(i).engineName);
        }
        const bool isFirst = (page->looked == 0);
        for (SearchResult result : job.came)
        {
            if (const auto iter = places.constFind(listing(result)); iter != places.cend())
            {
                SearchResult &known = all[*iter];
                known.nbSeeders = result.nbSeeders;
                known.nbLeechers = result.nbLeechers;
                if (result.fileSize > 0)
                    known.fileSize = result.fileSize;
                continue;
            }
            // A site that answers for the first time brings old ones, too
            const QString name = nameOf(result);
            const bool isNew = !isFirst && !names.contains(name)
                && (result.pubDate.isValid() ? (result.pubDate.toSecsSinceEpoch() > (page->looked - (3 * 24 * HOUR))) : sites.contains(result.engineName));
            if (isNew)
            {
                page->fresh.append(name);
                if (!result.pubDate.isValid())
                    result.pubDate = QDateTime::currentDateTime();
            }
            names.insert(name);
            places.insert(listing(result), all.size());
            all.append(result);
            isMore = true;
        }
        std::ranges::stable_sort(all, [](const SearchResult &left, const SearchResult &right)
        {
            return (left.pubDate.isValid() ? left.pubDate.toSecsSinceEpoch() : 0) > (right.pubDate.isValid() ? right.pubDate.toSecsSinceEpoch() : 0);
        });
        if (all.size() > MOST)
            all.resize(MOST);
        page->count = static_cast<int>(names.size());
        page->looked = now();
        saveResults(page->id, all);
    }
    save();
    const QString id = page->id;
    emit changed();
    if (isMore)
        emit arrived(id);
    startNext();
}

QString Following::listing(const SearchResult &result)
{
    return result.engineName + u'\n' + (result.descrLink.isEmpty() ? result.fileUrl : result.descrLink);
}

QString Following::nameOf(const SearchResult &result)
{
    const QString name = Listing::normalizedName(result.fileName);
    return (name.size() >= 8) ? name : listing(result);
}

QList<SearchResult> Following::results(const QString &id) const
{
    QList<SearchResult> list;
    const auto read = Utils::IO::readFile(fileOf(id), (64 * 1024 * 1024));
    if (!read)
        return list;
    const QJsonArray array = QJsonDocument::fromJson(read.value()).array();
    list.reserve(array.size());
    for (const QJsonValue &one : array)
        list.append(resultOf(one.toObject()));
    return list;
}

void Following::saveResults(const QString &id, const QList<SearchResult> &results) const
{
    QJsonArray array;
    for (const SearchResult &result : results)
        array.append(toJson(result));
    Utils::Fs::mkpath(fileOf(id).parentPath());
    Utils::IO::saveToFile(fileOf(id), QJsonDocument(array).toJson(QJsonDocument::Compact));
}

Path Following::fileOf(const QString &id) const
{
    return specialFolderLocation(SpecialFolder::Data) / Path(u"following"_s) / Path(id.isEmpty() ? u"list.json"_s : (id + u".json"));
}

void Following::load()
{
    const auto read = Utils::IO::readFile(fileOf({}), (16 * 1024 * 1024));
    if (!read)
        return;
    for (const QJsonValue &one : asConst(QJsonDocument::fromJson(read.value()).array()))
    {
        Page page {.id = one[u"id"_s].toString(), .user = one[u"user"_s].toString(), .site = one[u"site"_s].toString(), .address = one[u"address"_s].toString()
            , .added = one[u"added"_s].toInteger(), .looked = one[u"looked"_s].toInteger(), .tried = one[u"tried"_s].toInteger(), .count = one[u"count"_s].toInt()};
        for (const QJsonValue &name : asConst(one[u"fresh"_s].toArray()))
            page.fresh.append(name.toString());
        if (isOne(page.id) && !page.user.isEmpty())
            m_pages.append(page);
    }
}

void Following::save() const
{
    QJsonArray array;
    for (const Page &page : m_pages)
    {
        array.append(QJsonObject {{u"id"_s, page.id}, {u"user"_s, page.user}, {u"site"_s, page.site}, {u"address"_s, page.address}, {u"added"_s, page.added}
            , {u"looked"_s, page.looked}, {u"tried"_s, page.tried}, {u"count"_s, page.count}, {u"fresh"_s, QJsonArray::fromStringList(page.fresh)}});
    }
    Utils::Fs::mkpath(fileOf({}).parentPath());
    Utils::IO::saveToFile(fileOf({}), QJsonDocument(array).toJson(QJsonDocument::Compact));
}
