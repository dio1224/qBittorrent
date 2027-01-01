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


#include "twinfinder.h"

#include <algorithm>
#include <chrono>
#include <utility>

#include <QCoreApplication>
#include <QRegularExpression>
#include <QTimer>

#include "base/global.h"
#include "base/search/searchpluginmanager.h"
#include "gui/search/listing.h"
#include "gui/search/releaseinfo.h"
#include "pictures.h"

using namespace std::chrono_literals;

namespace
{
    const qsizetype MOST_LISTED = 30'000;
    const int MOST_SEARCHES = 6;            // for one list, by itself
    const auto LONGEST = 25s;
    const auto REST = 7s;                   // the same sites are asked again only after that
    const qint64 AT_ONCE = 6;               // milliseconds: names take a while to read, and a search finds thousands

    bool isWay(const QString &link)
    {
        static const QRegularExpression file {u"^https?://\\S+\\.torrent(\\?|$)"_s, QRegularExpression::CaseInsensitiveOption};
        return link.startsWith(u"magnet:?"_s, Qt::CaseInsensitive) || file.match(link).hasMatch();
    }

    // The same as in dio_artwork.py
    bool isPrivate(const QString &name)
    {
        static const QRegularExpression words {u"\\bxxx\\b|\\b(onlyfans|manyvids|brazzers|jav)\\b"_s, QRegularExpression::CaseInsensitiveOption};
        static const QRegularExpression scene {u"^\\[?[\\w' ]{3,40}\\]?[ -]+\\(?\\d\\d[ .-]\\d\\d[ .-]\\d\\d\\b"_s, QRegularExpression::UseUnicodePropertiesOption};
        static const QRegularExpression dots {u"(?<!\\d)\\.|\\.(?!\\d)|_"_s};
        const QString plain = QString(name).replace(dots, u" "_s).simplified();
        return words.match(plain).hasMatch() || scene.match(plain).hasMatch();
    }
}

ReleaseKey ReleaseKey::of(const QString &name)
{
    static const QRegularExpression ending {u"\\.(mkv|mp4|avi|m4v|ts|iso|torrent)$"_s, QRegularExpression::CaseInsensitiveOption};
    // "[YTS.MX]", "[rarbg]", "-[eztv.re]", "ext.to": where it was put up, not what it is
    static const QRegularExpression mark {u"(\\s*[-_]?\\s*[\\[(](?:www\\.)?[\\w-]{2,20}(?:\\.(?:com|net|org|to|mx|lt|am|ag|re|wf|tf|gg|bz|ch|in|io|me|cc|rs|se|pw))+[\\])]|\\s*[-_]?\\s*[\\[(](?:rarbg|rartv|eztv|ettv|etmovies|tgx|yts|yify)[\\])])+\\s*$"_s
        , QRegularExpression::CaseInsensitiveOption};
    static const QRegularExpression front {u"^\\s*(?:\\[\\s*)?(?:www\\.[\\w.-]+\\.\\w{2,4})(?:\\s*\\])?\\s*-*\\s*"_s, QRegularExpression::CaseInsensitiveOption};
    QString plain = QString(name).remove(ending).remove(front).simplified();
    plain.remove(mark);

    const ReleaseInfo release = parseRelease(name);
    ReleaseKey key;
    key.name = Listing::normalizedName(plain);
    key.title = normalizeTitle(release.names.title);
    key.year = release.names.year;
    key.season = release.names.season;
    key.episode = release.names.episode;
    key.resolution = release.resolution;
    key.isVideo = (release.names.kind == ReleaseInfo::Kind::Video) && !key.title.isEmpty() && ((key.year > 0) || (key.season >= 0)) && !isPrivate(name);
    return key;
}

bool ReleaseKey::isSameWork(const ReleaseKey &other) const
{
    return isVideo && other.isVideo && (title == other.title) && (season == other.season) && (episode == other.episode) && (resolution == other.resolution)
        && ((year == other.year) || ((season >= 0) && ((year == 0) || (other.year == 0))));
}

bool ReleaseKey::isSameName(const ReleaseKey &other) const
{
    if (name.isEmpty() || other.name.isEmpty())
        return false;
    if (name == other.name)
        return true;
    // some sites cut long names off
    const QString &shorter = (name.size() < other.name.size()) ? name : other.name;
    const QString &longer = (name.size() < other.name.size()) ? other.name : name;
    return (shorter.size() >= 25) && ((shorter.size() * 10) >= (longer.size() * 7)) && longer.startsWith(shorter);
}

QString ReleaseKey::query() const
{
    if (!isVideo)
        return {};
    if ((season >= 0) && (episode >= 0))
        return title + u" S%1E%2"_s.arg(season, 2, 10, u'0').arg(episode, 2, 10, u'0');
    if (season >= 0)
        return title + u" S%1"_s.arg(season, 2, 10, u'0');
    return title + u' ' + QString::number(year);
}

TwinFinder *TwinFinder::instance()
{
    static TwinFinder *one = new TwinFinder;
    return one;
}

TwinFinder::TwinFinder()
    : QObject(qApp)
    , m_work {new QTimer(this)}
    , m_rest {new QTimer(this)}
    , m_limit {new QTimer(this)}
{
    connect(m_work, &QTimer::timeout, this, &TwinFinder::work);
    m_rest->setSingleShot(true);
    connect(m_rest, &QTimer::timeout, this, &TwinFinder::next);
    m_limit->setSingleShot(true);
    connect(m_limit, &QTimer::timeout, this, &TwinFinder::finish);
}

void TwinFinder::learn(const QList<SearchResult> &results)
{
    for (const SearchResult &result : results)
    {
        if (isWay(result.fileUrl))
            m_fresh.append(result);
    }
    if (!m_fresh.isEmpty() && !m_work->isActive())
        m_work->start(0);
}

// A little at a time, so that nothing else has to wait
void TwinFinder::work()
{
    QElapsedTimer since;
    since.start();
    while (!m_fresh.isEmpty() && (since.elapsed() < AT_ONCE))
    {
        const qsizetype count = std::min<qsizetype>(20, m_fresh.size());
        read(m_fresh.first(count));
        m_fresh.remove(0, count);
    }
    QStringList news;
    bool isLeft = !m_fresh.isEmpty();
    for (auto iter = m_lists.begin(); iter != m_lists.end(); ++iter)
    {
        while ((iter->taken < iter->wishes.size()) && (since.elapsed() < AT_ONCE))
        {
            const Wish &wish = iter->wishes.at(iter->taken++);
            if (m_cases.contains(wish.page))
                continue;
            if (!take(wish).twin.link.isEmpty())
                news.append(wish.page);
        }
        isLeft = isLeft || (iter->taken < iter->wishes.size());
    }
    if (!isLeft)
    {
        m_work->stop();
        if (!m_rest->isActive() && !m_handler)
            m_rest->start(50);
    }
    for (const QString &page : asConst(news))
        emit found(page);
}

void TwinFinder::read(const QList<SearchResult> &results)
{
    QList<Listed> fresh;
    for (const SearchResult &result : results)
    {
        fresh.append({.key = ReleaseKey::of(result.fileName), .size = result.fileSize, .seeds = static_cast<int>(std::max<qlonglong>(0, result.nbSeeders)), .link = result.fileUrl
            , .site = result.engineName});
    }
    if (fresh.isEmpty())
        return;
    // the oldest searches go first, all at once
    if ((m_count + fresh.size()) > MOST_LISTED)
    {
        m_listed.clear();
        m_count = 0;
    }
    for (const Listed &one : asConst(fresh))
        m_listed[one.key.title].append(one);
    m_count += fresh.size();

    // only what has the same title can be the same
    QSet<QString> titles;
    for (const Listed &one : asConst(fresh))
        titles.insert(one.key.title);
    QStringList news;
    for (auto iter = m_cases.begin(); iter != m_cases.end(); ++iter)
    {
        if (!titles.contains(iter->key.title))
            continue;
        bool isNew = false;
        for (const Listed &one : asConst(fresh))
            isNew = match(*iter, one) || isNew;
        if (isNew)
            news.append(iter.key());
    }
    for (const QString &page : asConst(news))
        emit found(page);
}

// Is this one better than what it has?
bool TwinFinder::match(Case &one, const Listed &listed) const
{
    const bool isNamed = one.key.isSameName(listed.key);
    const bool areSizesKnown = (one.wish.size > 0) && (listed.size > 0);
    // sites round sizes, and some count in thousands. Called differently, but the same film to the last kilobytes: that's the same one, too
    const bool isSame = (areSizesKnown && one.key.isSameWork(listed.key) && Listing::sizesClose(one.wish.size, listed.size, 0.0001)) || (isNamed && (areSizesKnown ? Listing::sizesClose(one.wish.size, listed.size, 0.025) || Listing::sizesClose(one.wish.size, qRound64(listed.size * 1.0737), 0.012)
        || Listing::sizesClose(one.wish.size, qRound64(listed.size / 1.0737), 0.012) : (one.key.name == listed.key.name)));
    if (!isSame && !(areSizesKnown && one.key.isSameWork(listed.key) && Listing::sizesClose(one.wish.size, listed.size, 0.006)))
        return false;
    const bool hasOne = !one.twin.link.isEmpty();
    if (hasOne && ((one.twin.isSame != isSame) ? one.twin.isSame : (one.twin.seeds >= listed.seeds)))
        return false;
    // stills are on their way already: another source for them wouldn't make them come sooner
    const bool isNews = !hasOne || (isSame && !one.twin.isSame);
    one.twin = {.link = listed.link, .site = listed.site, .seeds = listed.seeds, .isSame = isSame};
    return isNews;
}

void TwinFinder::tryAll(Case &one)
{
    for (const Listed &listed : asConst(m_listed[one.key.title]))
        match(one, listed);
}

TwinFinder::Case &TwinFinder::take(const Wish &wish)
{
    const auto known = m_cases.find(wish.page);
    if (known != m_cases.end())
        return *known;
    Case one {.wish = wish, .key = ReleaseKey::of(wish.name), .twin = {}, .queries = {}};
    if (const QString query = one.key.query(); !query.isEmpty())
        one.queries.append(query);
    tryAll(one);
    return *m_cases.insert(wish.page, one);
}

void TwinFinder::want(const QObject *who, const QList<Wish> &wishes, const bool isInFront)
{
    if (!m_lists.contains(who))
    {
        if (wishes.isEmpty())
            return;
        connect(who, &QObject::destroyed, this, [this, who]
        {
            m_lists.remove(who);
            m_asked.remove(who);
        });
    }
    m_lists[who] = {.wishes = wishes, .taken = 0, .isInFront = isInFront};
    if (!wishes.isEmpty() && !m_work->isActive())
        m_work->start(0);
}

void TwinFinder::wantNow(const Wish &wish)
{
    Case &one = take(wish);
    one.isAsked = true;
    one.isOver = false;
    if (one.twin.isSame)
    {
        emit over(wish.page);
        return;
    }
    // by all of its name, as the same torrent is called the same
    static const QRegularExpression signs {u"[^\\p{L}\\p{N}'+]+"_s, QRegularExpression::UseUnicodePropertiesOption};
    const QString whole = QString(one.wish.name).replace(signs, u" "_s).simplified().section(u' ', 0, 13);
    if (!whole.isEmpty() && !one.queries.contains(whole))
        one.queries.append(whole);
    if (!m_handler && !m_rest->isActive())
        next();
}

void TwinFinder::forget()
{
    m_listed.clear();
    m_count = 0;
    m_fresh.clear();
    m_cases.clear();
    m_done.clear();
    m_asked.clear();
    for (List &list : m_lists)
        list = {.wishes = {}, .taken = 0, .isInFront = false};
}

TwinFinder::Twin TwinFinder::of(const QString &page) const
{
    return m_cases.value(page).twin;
}

bool TwinFinder::isLooking(const QString &page) const
{
    const auto iter = m_cases.constFind(page);
    return (iter != m_cases.cend()) && iter->twin.link.isEmpty() && !iter->isOver && !iter->queries.isEmpty() && (m_handler || m_rest->isActive() || m_work->isActive());
}

void TwinFinder::next()
{
    if (m_handler || m_work->isActive())
        return;
    QString query;
    bool isAnime = false;
    const auto pick = [this, &query, &isAnime](const QString &page)
    {
        const auto iter = m_cases.find(page);
        if (iter == m_cases.end())
            return false;
        iter->queries.removeIf([this](const QString &q) { return m_done.contains(q); });
        if (iter->queries.isEmpty() || (iter->isAsked ? iter->twin.isSame : !iter->twin.link.isEmpty()))
            return false;
        query = iter->queries.first();
        isAnime = iter->wish.name.startsWith(u'[');
        return true;
    };
    // what somebody wants to have comes first
    for (auto iter = m_cases.cbegin(); (iter != m_cases.cend()) && query.isEmpty(); ++iter)
    {
        if (iter->isAsked && !iter->isOver)
            pick(QString(iter.key()));
    }
    const bool isOn = Pictures::instance()->isEnabled() && Pictures::instance()->areSearchStillsEnabled();
    for (const bool isInFront : {true, false})
    {
        for (auto iter = m_lists.cbegin(); (iter != m_lists.cend()) && query.isEmpty() && isOn; ++iter)
        {
            if ((iter->isInFront != isInFront) || (m_asked.value(iter.key()) >= MOST_SEARCHES))
                continue;
            for (const Wish &wish : iter->wishes)
            {
                if (pick(wish.page))
                {
                    ++m_asked[iter.key()];
                    break;
                }
            }
        }
    }
    // who could have it, and can be asked without a person
    auto *manager = SearchPluginManager::instance();
    QStringList plugins = (manager && !query.isEmpty()) ? manager->enabledPlugins() : QStringList();
    plugins.removeIf([manager, isAnime](const QString &name)
    {
        if (manager->usesHelper(name) || (name == u"mypornclub"))
            return true;
        const SearchPluginInfo *info = manager->pluginInfo(name);
        QStringList kinds = info ? info->supportedCategories : QStringList();
        kinds.removeAll(u"all"_s);
        if (kinds.contains(u"movies") || kinds.contains(u"tv"))
            return false;
        return (kinds.contains(u"anime") && !isAnime) || (kinds == QStringList {u"games"_s});
    });
    if (plugins.isEmpty() && !query.isEmpty())
    {
        // nobody to ask
        m_done.insert(query);
        m_rest->start(50);
        return;
    }
    settle();
    if (query.isEmpty())
        return emit changed();

    m_query = query;
    m_done.insert(query);
    m_since.start();
    m_handler = manager->startSearch(query, u"all"_s, plugins, true);
    m_handler->setParent(this);
    connect(m_handler, &SearchHandler::newSearchResults, this, [this](const QList<SearchResult> &results) { learn(results); });
    connect(m_handler, &SearchHandler::searchFinished, this, &TwinFinder::finish);
    connect(m_handler, &SearchHandler::searchFailed, this, &TwinFinder::finish);
    m_limit->start(LONGEST);
    emit changed();
}

void TwinFinder::finish()
{
    m_limit->stop();
    if (SearchHandler *handler = std::exchange(m_handler, nullptr))
    {
        handler->disconnect(this);
        handler->cancelSearch();
        handler->deleteLater();
    }
    m_query.clear();
    const qint64 rest = std::chrono::milliseconds(REST).count() - (m_since.isValid() ? m_since.elapsed() : 0);
    m_rest->start(static_cast<int>(std::max<qint64>(50, rest)));
}

// Which ones have nothing more to wait for
void TwinFinder::settle()
{
    QStringList ends;
    for (auto iter = m_cases.begin(); iter != m_cases.end(); ++iter)
    {
        const bool isLeft = std::ranges::any_of(asConst(iter->queries), [this](const QString &q) { return !m_done.contains(q); });
        if (iter->isOver || isLeft)
            continue;
        iter->isOver = true;
        ends.append(iter.key());
    }
    for (const QString &page : asConst(ends))
        emit over(page);
}
