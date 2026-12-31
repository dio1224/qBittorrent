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

#include "pagefinder.h"

#include <algorithm>
#include <utility>

#include <QRegularExpression>
#include <QTimer>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "base/search/searchhandler.h"
#include "base/search/searchpluginmanager.h"
#include "gui/search/listing.h"
#include "gui/search/releaseinfo.h"

using namespace std::chrono_literals;

namespace
{
    // The way it's listed is usually the whole name. A site that wants fewer words finds it by what matters
    QStringList queriesFor(const QString &name)
    {
        static const QRegularExpression ending {u"\\.(mkv|mp4|avi|m4v|ts|iso|zip|rar|epub|pdf|mobi|m4b|mp3|flac|exe|torrent)$"_s, QRegularExpression::CaseInsensitiveOption};
        static const QRegularExpression signs {u"[^\\p{L}\\p{N}'+]+"_s, QRegularExpression::UseUnicodePropertiesOption};
        const QString whole = QString(name).remove(ending).replace(signs, u" "_s).simplified();

        const ReleaseInfo::Names names = parseRelease(name).names;
        QStringList words;
        if (!names.artist.isEmpty())
            words.append(names.artist);
        words.append(names.title);
        if ((names.season >= 0) && (names.episode >= 0))
            words.append(u"S%1E%2"_s.arg(names.season, 2, 10, u'0').arg(names.episode, 2, 10, u'0'));
        else if (names.season >= 0)
            words.append(u"S%1"_s.arg(names.season, 2, 10, u'0'));
        else if (names.year > 0)
            words.append(QString::number(names.year));
        words.append(names.group);
        const QString brief = words.join(u' ').replace(signs, u" "_s).simplified();

        QStringList queries {whole.section(u' ', 0, 15)};
        if ((brief.size() > 3) && (brief.compare(whole, Qt::CaseInsensitive) != 0))
            queries.append(brief);
        return queries;
    }
}

PageFinder::PageFinder(const BitTorrent::Torrent *torrent, QObject *parent)
    : QObject(parent)
    , m_name {Listing::normalizedName(torrent->name())}
    , m_size {torrent->hasMetadata() ? torrent->totalSize() : 0}
{
    if (const auto v1 = torrent->infoHash().v1(); v1.isValid())
        m_hashes.insert(v1.toString());
    m_hashes.insert(torrent->id().toString());

    auto *manager = SearchPluginManager::instance();
    QStringList plugins = manager->enabledPlugins();
    plugins.removeIf([manager](const QString &plugin) { return manager->usesHelper(plugin); });
    if (plugins.isEmpty())
    {
        QTimer::singleShot(0, this, &PageFinder::finish);
        return;
    }
    for (const QString &query : asConst(queriesFor(torrent->name())))
    {
        SearchHandler *handler = manager->startSearch(query, u"all"_s, plugins, true);
        handler->setParent(this);
        m_handlers.append(handler);
        connect(handler, &SearchHandler::newSearchResults, this, &PageFinder::take);
        connect(handler, &SearchHandler::searchFinished, this, [this, handler] { over(handler); });
        connect(handler, &SearchHandler::searchFailed, this, [this, handler] { over(handler); });
    }
    QTimer::singleShot(25s, this, &PageFinder::finish);
}

PageFinder::~PageFinder()
{
    for (SearchHandler *handler : asConst(m_handlers))
    {
        handler->disconnect(this);
        handler->cancelSearch();
    }
}

void PageFinder::take(const QList<SearchResult> &results)
{
    for (const SearchResult &result : results)
    {
        if (!result.descrLink.startsWith(u"http", Qt::CaseInsensitive))
            continue;
        const QString hash = Listing::infoHashOf(result.fileUrl);
        const bool isSure = !hash.isEmpty() && m_hashes.contains(hash);
        if (!isSure)
        {
            // another torrent, whatever it's called
            if (!hash.isEmpty())
                continue;
            const QString name = Listing::normalizedName(result.fileName);
            const bool isCut = (name.size() >= 25) && ((name.size() * 10) >= (m_name.size() * 6)) && m_name.startsWith(name);
            if ((name != m_name) && !isCut)
                continue;
            if ((m_size > 0) && !Listing::sizesClose(result.fileSize, m_size, 0.04))
                continue;
        }
        if (std::ranges::any_of(asConst(m_found), [&result](const Found &other) { return other.page == result.descrLink; }))
            continue;
        m_found.append({.page = result.descrLink, .uploader = {.name = result.uploader, .page = result.uploaderUrl, .site = result.engineName}
            , .isSure = isSure, .seeds = static_cast<int>(result.nbSeeders)});
    }
    // the others get a moment to come as well
    if (!m_found.isEmpty() && !m_isEnding)
    {
        m_isEnding = true;
        QTimer::singleShot(4s, this, &PageFinder::finish);
    }
}

void PageFinder::over(SearchHandler *handler)
{
    if (!m_handlers.removeOne(handler))
        return;
    handler->disconnect(this);
    handler->deleteLater();
    if (m_handlers.isEmpty())
        finish();
}

void PageFinder::finish()
{
    if (std::exchange(m_isDone, true))
        return;
    for (SearchHandler *handler : std::exchange(m_handlers, {}))
    {
        handler->disconnect(this);
        handler->cancelSearch();
        handler->deleteLater();
    }
    std::ranges::stable_sort(m_found, [](const Found &left, const Found &right)
    {
        return (left.isSure != right.isSure) ? left.isSure : (left.seeds > right.seeds);
    });
    emit done(m_found);
}
