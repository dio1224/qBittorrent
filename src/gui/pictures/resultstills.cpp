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

#include "resultstills.h"

#include <chrono>

#include <QCoreApplication>
#include <QTimer>
#include <QUrl>

#include "base/bittorrent/session.h"
#include "base/global.h"
#include "base/path.h"
#include "pictures.h"
#include "sample.h"

using namespace std::chrono_literals;

namespace
{
    const int MOST_AT_ONCE = 6;
    const int STILLS = 3;
    const auto LONGEST = 30s;       // for one result (Dio, Dec 31)

    // For a torrent that is only known by its hash: where to ask first who shares it
    const QStringList TRACKERS {u"udp://tracker.opentrackr.org:1337/announce"_s, u"udp://open.demonii.com:1337/announce"_s, u"udp://open.stealth.si:80/announce"_s
        , u"udp://tracker.torrent.eu.org:451/announce"_s, u"udp://exodus.desync.com:6969/announce"_s};
}

ResultStills *ResultStills::instance()
{
    static ResultStills *one = new ResultStills;
    return one;
}

ResultStills::ResultStills()
    : QObject(qApp)
{
    connect(Pictures::instance(), &Pictures::switched, this, [this]
    {
        if (!Pictures::instance()->isEnabled() || !Pictures::instance()->areSearchStillsEnabled())
        {
            m_lists.clear();
            const QStringList pages = m_working.keys();
            for (const QString &page : pages)
            {
                end(page, {});
                m_states.remove(page);
            }
        }
    });
}

void ResultStills::want(const QObject *who, const QList<Wish> &wishes, const bool isInFront)
{
    if (!m_lists.contains(who))
        connect(who, &QObject::destroyed, this, [this, who] { m_lists.remove(who); });
    m_lists[who] = {.wishes = wishes, .isInFront = isInFront};
    next();
}

ResultStills::State ResultStills::state(const QString &page) const
{
    return m_states.value(page, State::Unknown);
}

QString ResultStills::trouble(const QString &page) const
{
    return m_troubles.value(page);
}

QString ResultStills::prefix(const Wish &wish)
{
    return u"auto-"_s + (wish.hash.isEmpty() ? QString::number(qHash(wish.link), 36) : wish.hash.toLower());
}

bool ResultStills::useKept(const Wish &wish)
{
    bool isAny = false;
    for (int i = 0; i < STILLS; ++i)
    {
        const Path file = Pictures::instance()->stillFolder() / Path(u"%1-%2.jpg"_s.arg(prefix(wish), QString::number(i)));
        if (!file.exists())
            continue;
        Pictures::instance()->addStill(wish.page, file);
        isAny = true;
    }
    return isAny;
}

void ResultStills::next()
{
    if (!Pictures::instance()->isEnabled() || !Pictures::instance()->areSearchStillsEnabled() || !Sample::isPossible())
        return;

    // the tab that's open comes before the others
    for (const bool isInFront : {true, false})
    {
        for (const List &list : asConst(m_lists))
        {
            if (list.isInFront != isInFront)
                continue;
            for (const Wish &wish : list.wishes)
            {
                const State state = m_states.value(wish.page, State::Unknown);
                if ((state != State::Unknown) && (state != State::Waiting))
                    continue;
                if (state == State::Unknown)
                {
                    if (useKept(wish))
                    {
                        m_states[wish.page] = State::Done;
                        emit changed(wish.page);
                        continue;
                    }
                    m_states[wish.page] = State::Waiting;
                }
                if (m_working.size() < MOST_AT_ONCE)
                    begin(wish);
            }
        }
    }
}

void ResultStills::begin(const Wish &wish)
{
    if (BitTorrent::Session::instance()->isPaused())
        return;

    const QString page = wish.page;
    m_states[page] = State::Working;
    auto *maker = new Sample(this);
    m_working[page] = maker;
    connect(maker, &Sample::stillReady, this, [page](const Path &file) { Pictures::instance()->addStill(page, file); });
    connect(maker, &Sample::stillsDone, this, [this, page](const int count) { end(page, ((count > 0) ? QString() : tr("No picture could be made from it"))); });
    connect(maker, &Sample::changed, this, [this, page, maker]
    {
        if (maker->state() == Sample::State::Failed)
            end(page, maker->message());
    });
    QTimer::singleShot(LONGEST, maker, [this, page] { end(page, tr("Nothing came from the ones who share it within half a minute")); });

    QString link = wish.link;
    if (link.isEmpty())
    {
        link = u"magnet:?xt=urn:btih:"_s + wish.hash;
        for (const QString &tracker : TRACKERS)
            link += u"&tr="_s + QString::fromLatin1(QUrl::toPercentEncoding(tracker));
    }
    maker->openResult(wish.engine, link);
    if (m_working.contains(page))
        maker->makeStills(STILLS, Pictures::instance()->stillFolder(), prefix(wish));
    emit changed(page);
}

void ResultStills::end(const QString &page, const QString &why)
{
    Sample *maker = m_working.take(page);
    if (!maker)
        return;
    maker->disconnect(this);
    maker->deleteLater();
    // some may be there although it didn't get to the end
    const bool isAny = !Pictures::instance()->ofPage(page).isEmpty();
    m_states[page] = isAny ? State::Done : State::Failed;
    if (!isAny && !why.isEmpty())
        m_troubles[page] = why;
    emit changed(page);
    QMetaObject::invokeMethod(this, &ResultStills::next, Qt::QueuedConnection);
}
