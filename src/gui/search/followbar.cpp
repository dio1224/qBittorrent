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

#include "followbar.h"

#include <chrono>

#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QTimer>

#include "base/global.h"
#include "base/search/searchpluginmanager.h"
#include "gui/shell/controls.h"
#include "following.h"

using namespace std::chrono_literals;

namespace
{
    // "checked 2 hours ago"
    QString checked(const qint64 when)
    {
        const qint64 minutes = (QDateTime::currentSecsSinceEpoch() - when) / 60;
        if (minutes < 2)
            return FollowBar::tr("checked just now");
        if (minutes < 60)
            return FollowBar::tr("checked %1 minutes ago").arg(minutes);
        const qint64 hours = (minutes + 30) / 60;
        if (hours < 24)
            return (hours == 1) ? FollowBar::tr("checked 1 hour ago") : FollowBar::tr("checked %1 hours ago").arg(hours);
        const qint64 days = (hours + 12) / 24;
        return (days == 1) ? FollowBar::tr("checked 1 day ago") : FollowBar::tr("checked %1 days ago").arg(days);
    }
}

FollowBar::FollowBar(const MoreFrom &more, QWidget *parent)
    : QWidget(parent)
    , m_more {more}
    , m_line {new QLabel(this)}
    , m_look {new Pill(tr("Check Now"), u"arrow.clockwise"_s, this)}
    , m_follow {new Pill(tr("Follow"), u"plus"_s, this)}
    , m_stop {new Pill(tr("Stop Following"), {}, this)}
    , m_timer {new QTimer(this)}
{
    setObjectName(u"followBar"_s);
    m_line->setTextFormat(Qt::PlainText);
    m_line->setForegroundRole(QPalette::PlaceholderText);
    m_follow->setProminent(true);
    m_follow->setToolTip(tr("What comes out later is listed in the sidebar under Following"));
    m_look->setToolTip(tr("This also happens once a day by itself"));

    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(16, 4, 14, 2);
    row->setSpacing(8);
    row->addWidget(m_line, 1);
    row->addWidget(m_look);
    row->addWidget(m_stop);
    row->addWidget(m_follow);

    connect(m_follow, &QAbstractButton::clicked, this, &FollowBar::followRequested);
    connect(m_look, &QAbstractButton::clicked, this, [this]
    {
        auto *following = Following::instance();
        following->look(following->idOf(m_more), true);
    });
    connect(m_stop, &QAbstractButton::clicked, this, [this]
    {
        auto *following = Following::instance();
        following->stop(following->idOf(m_more));
    }, Qt::QueuedConnection);       // its list goes away with it, and this button too
    if (const auto *following = Following::instance())
        connect(following, &Following::changed, this, &FollowBar::showState);
    connect(m_timer, &QTimer::timeout, this, &FollowBar::showState);
    m_timer->start(1min);
    showState();
}

void FollowBar::showState()
{
    const auto *following = Following::instance();
    const Following::Page *page = following ? following->page(following->idOf(m_more)) : nullptr;
    QStringList facts;
    if (m_more.site.isEmpty())
        facts.append(tr("Release group"));
    else if (m_more.site != u"*")
        facts.append(tr("On %1").arg(SearchPluginManager::instance()->pluginFullName(m_more.site)));
    if (page)
    {
        if (page->isLooking)
            facts.append(tr("checking now"));
        else if (page->looked > 0)
            facts.append(checked(page->looked));
        else
            facts.append(tr("no site has answered yet"));
    }
    m_line->setText(facts.join(u" \u00B7 "_s));
    m_follow->setVisible(following && !page);
    m_stop->setVisible(page);
    m_look->setVisible(page);
    m_look->setEnabled(page && !page->isLooking);
}
