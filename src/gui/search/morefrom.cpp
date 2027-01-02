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

#include "morefrom.h"

#include <algorithm>

#include <QCoreApplication>
#include <QDesktopServices>
#include <QJsonObject>
#include <QMenu>
#include <QMetaObject>
#include <QRegularExpression>
#include <QUrl>

#include "base/global.h"
#include "base/search/searchpluginmanager.h"
#include "following.h"

namespace
{
    QString tr(const char *text)
    {
        return QCoreApplication::translate("MoreFrom", text);
    }

    QString shortened(const QString &text, const int most = 60)
    {
        return (text.size() > most) ? (text.left(most - 1).trimmed() + u'\u2026') : text;
    }

    // '&' would mark a letter
    QString forMenu(QString text)
    {
        return text.replace(u'&', u"&&"_s);
    }
}

QString MoreFrom::Uploader::siteOf(const QString &page)
{
    const auto hostOf = [](const QString &address)
    {
        const QString host = QUrl(address).host().toLower();
        return host.startsWith(u"www.") ? host.sliced(4) : host;
    };
    const QString host = hostOf(page);
    if (host.isEmpty())
        return {};
    const auto *manager = SearchPluginManager::instance();
    for (const QString &plugin : asConst(manager->allPlugins()))
    {
        if (const SearchPluginInfo *info = manager->pluginInfo(plugin); info && (hostOf(info->url) == host))
            return plugin;
    }
    return {};
}

bool MoreFrom::Uploader::isSame(const Uploader &other) const
{
    return (name.compare(other.name, Qt::CaseInsensitive) == 0) && (site == other.site);
}

QJsonObject MoreFrom::Uploader::toJson() const
{
    return {{u"name"_s, name}, {u"page"_s, page}, {u"site"_s, site}};
}

MoreFrom::Uploader MoreFrom::Uploader::fromJson(const QJsonObject &json)
{
    return {.name = json[u"name"_s].toString(), .page = json[u"page"_s].toString(), .site = json[u"site"_s].toString()};
}

QString MoreFrom::subjectOf(const ReleaseInfo::Names &names)
{
    using Kind = ReleaseInfo::Kind;
    const bool isByArtist = ((names.kind == Kind::Music) || (names.kind == Kind::Audiobook) || (names.kind == Kind::Book)) && !names.artist.isEmpty();
    const bool isAnyone = names.artist.startsWith(u"various", Qt::CaseInsensitive) || (names.artist.compare(u"va", Qt::CaseInsensitive) == 0);
    return (isByArtist && !isAnyone) ? names.artist : names.title;
}

QString MoreFrom::pattern() const
{
    const QString who = (site.isEmpty() || user.contains(u' ')) ? user : (u"user:"_s + user);
    if (subject.isEmpty())
        return who;
    if (user.isEmpty())
        return subject;
    return site.isEmpty() ? (subject + u' ' + who) : (who + u' ' + subject);
}

MoreFrom MoreFrom::fromPattern(const QString &pattern)
{
    static const QRegularExpression regex {u"(?:^|\\s)user:(\\S+)"_s, QRegularExpression::CaseInsensitiveOption};
    const QRegularExpressionMatch match = regex.match(pattern);
    if (!match.hasMatch())
        return {};
    return {.subject = QString(pattern).remove(match.capturedStart(), match.capturedLength()).simplified(), .user = match.captured(1), .site = u"*"_s};
}

MoreFrom::Plan MoreFrom::plan(const QStringList &plugins) const
{
    const auto *manager = SearchPluginManager::instance();
    // these sites have a list of everything somebody uploaded
    const QString inList = (user.isEmpty() || user.contains(u' ')) ? QString() : (u"user:"_s + user + (subject.isEmpty() ? QString() : (u' ' + subject)));
    const bool isAnywhere = (site == u"*");
    if (!site.isEmpty() && !isAnywhere)
        return {.queries = {((!inList.isEmpty() && manager->hasUserLists(site)) ? inList : (subject.isEmpty() ? user : subject))}, .plugins = {site}, .sitesOf = {}};

    // a group is part of the name, a person isn't
    Plan plan {.queries = {((isAnywhere && !subject.isEmpty()) ? subject : QString(subject + u' ' + user).trimmed())}, .plugins = plugins, .sitesOf = {}};
    QStringList withLists;
    for (const QString &plugin : plugins)
    {
        if (manager->hasUserLists(plugin))
            withLists.append(plugin);
    }
    if (!inList.isEmpty() && !withLists.isEmpty())
    {
        plan.queries.append(inList);
        plan.sitesOf.insert(inList, withLists);
    }
    return plan;
}

QList<std::pair<QString, MoreFrom>> MoreFrom::choices(const ReleaseInfo::Names &names, const QList<Uploader> &uploaders)
{
    const QString subject = subjectOf(names);
    const auto *manager = SearchPluginManager::instance();
    QList<std::pair<QString, MoreFrom>> list;
    if (!names.group.isEmpty())
    {
        if (!subject.isEmpty())
            list.append({tr("More %1 from %2").arg(shortened(subject), shortened(names.group)), MoreFrom {.subject = subject, .user = names.group, .site = {}}});
        list.append({tr("Everything from %1").arg(shortened(names.group)), MoreFrom {.subject = {}, .user = names.group, .site = {}}});
    }
    for (const Uploader &uploader : uploaders)
    {
        // a group's own account isn't somebody else
        if (uploader.name.isEmpty() || uploader.site.isEmpty() || !manager->pluginInfo(uploader.site) || (uploader.name.compare(names.group, Qt::CaseInsensitive) == 0))
            continue;
        const QString who = tr("%1 on %2").arg(shortened(uploader.name), manager->pluginFullName(uploader.site));
        if (!subject.isEmpty())
            list.append({tr("More %1 from %2").arg(shortened(subject), who), MoreFrom {.subject = subject, .user = uploader.name, .site = uploader.site}});
        if (manager->hasUserLists(uploader.site))
            list.append({tr("Everything from %1").arg(who), MoreFrom {.subject = {}, .user = uploader.name, .site = uploader.site}});
    }
    return list;
}

QList<MoreFrom::Who> MoreFrom::people(const ReleaseInfo::Names &names, const QList<Uploader> &uploaders)
{
    QList<Who> list;
    if (!Following::instance())
        return list;
    for (const auto &[label, more] : choices(names, uploaders))
    {
        if (!Following::isPossible(more))
            continue;
        const auto who = std::ranges::find_if(uploaders, [&more = more](const Uploader &uploader) { return (uploader.name == more.user) && (uploader.site == more.site); });
        list.append({.more = more
            , .name = (more.site.isEmpty() ? shortened(more.user) : tr("%1 on %2").arg(shortened(more.user), SearchPluginManager::instance()->pluginFullName(more.site)))
            , .page = ((!more.site.isEmpty() && (who != uploaders.cend())) ? who->page : QString())});
    }
    return list;
}

bool MoreFrom::Who::isFollowed() const
{
    return !Following::instance()->idOf(more).isEmpty();
}

QString MoreFrom::Who::label() const
{
    return (isFollowed() ? tr("Stop Following %1") : tr("Follow %1")).arg(name);
}

QString MoreFrom::Who::turn() const
{
    auto *following = Following::instance();
    if (const QString id = following->idOf(more); !id.isEmpty())
    {
        // its list, which this may have been chosen in, goes away with it
        QMetaObject::invokeMethod(following, [following, id] { following->stop(id); }, Qt::QueuedConnection);
        return tr("You don't follow %1 any more").arg(name);
    }
    following->follow(more, page);
    return tr("You follow %1 now").arg(name);
}

void MoreFrom::fillMenu(QMenu *menu, const ReleaseInfo::Names &names, const QList<Uploader> &uploaders, const std::function<void (const MoreFrom &)> &open)
{
    QString last;
    for (const auto &[label, more] : choices(names, uploaders))
    {
        const QString who = more.user + u'\n' + more.site;
        if (!last.isEmpty() && (who != last))
            menu->addSeparator();
        last = who;
        menu->addAction(forMenu(label), menu, [open, more = more] { open(more); });
    }
    // what comes out later, in the sidebar under Following
    if (const QList<Who> whole = menu->isEmpty() ? QList<Who>() : people(names, uploaders); !whole.isEmpty())
    {
        menu->addSeparator();
        for (const Who &who : whole)
            menu->addAction(forMenu(who.label()), menu, [who] { who.turn(); });
    }
    bool isFirst = !menu->isEmpty();
    for (const Uploader &uploader : uploaders)
    {
        if (!uploader.page.startsWith(u"http"))
            continue;
        if (isFirst)
            menu->addSeparator();
        isFirst = false;
        menu->addAction(forMenu(tr("Open %1's Page").arg(shortened(uploader.name))), menu, [page = uploader.page] { QDesktopServices::openUrl(QUrl(page)); });
    }
}
