/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2010  Christophe Dumez <chris@qbittorrent.org>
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

#include "proptabbar.h"

#include <QKeySequence>
#include <QShortcut>
#include <QSpacerItem>
#include <QWidget>

#include "base/global.h"
#include "gui/shell/controls.h"

namespace
{
    struct Tab
    {
        PropTabBar::PropertyTab tab;
        const char *name;
        QKeySequence key;
    };

    // What people look for comes first
    const QList<Tab> &tabs()
    {
        static const QList<Tab> list {
            {PropTabBar::MainTab, QT_TRANSLATE_NOOP("PropTabBar", "Overview"), (Qt::ALT | Qt::Key_G)},
            {PropTabBar::FilesTab, QT_TRANSLATE_NOOP("PropTabBar", "Files"), (Qt::ALT | Qt::Key_Z)},
            {PropTabBar::TrackersTab, QT_TRANSLATE_NOOP("PropTabBar", "Trackers"), (Qt::ALT | Qt::Key_C)},
            {PropTabBar::PeersTab, QT_TRANSLATE_NOOP("PropTabBar", "Peers"), (Qt::ALT | Qt::Key_R)},
            {PropTabBar::URLSeedsTab, QT_TRANSLATE_NOOP("PropTabBar", "Web Sources"), (Qt::ALT | Qt::Key_B)},
            {PropTabBar::SpeedTab, QT_TRANSLATE_NOOP("PropTabBar", "Speed"), (Qt::ALT | Qt::Key_D)}};
        return list;
    }

    int placeOf(const int tab)
    {
        for (int i = 0; i < tabs().size(); ++i)
        {
            if (tabs()[i].tab == tab)
                return i;
        }
        return -1;
    }
}

PropTabBar::PropTabBar(QWidget *parent)
    : QHBoxLayout(parent)
{
    QStringList names;
    for (const Tab &tab : tabs())
        names.append(tr(tab.name));
    m_bar = new SegmentedBar(names);
    m_bar->setAccessibleName(tr("What the panel shows"));
    m_button = new Pill({}, u"chevron.up"_s);
    m_button->setObjectName(u"panelButton"_s);
    addSpacing(34);
    addStretch();
    addWidget(m_bar);
    addStretch();
    addWidget(m_button);
    connect(m_bar, &SegmentedBar::clicked, this, [this](const int index) { setCurrentIndex(tabs()[index].tab); });
    // away with it, and back to what was there
    connect(m_button, &QAbstractButton::clicked, this, [this] { setCurrentIndex((m_currentIndex >= 0) ? -1 : m_lastIndex); });
    for (const Tab &tab : tabs())
    {
        auto *shortcut = new QShortcut(tab.key, m_bar);
        connect(shortcut, &QShortcut::activated, this, [this, index = tab.tab] { setCurrentIndex(index); });
    }
}

PropTabBar::~PropTabBar()
{
    delete m_bar;
    delete m_button;
}

int PropTabBar::currentIndex() const
{
    return m_currentIndex;
}

void PropTabBar::setCurrentIndex(int index)
{
    if (index >= tabs().size())
        index = 0;
    // If asked to hide or if the currently selected tab is clicked
    const bool isAway = (index < 0) || (m_currentIndex == index);
    if (isAway && (m_currentIndex < 0))
        return;
    const bool wasAway = m_currentIndex < 0;
    m_currentIndex = isAway ? -1 : index;
    if (!isAway)
        m_lastIndex = index;
    m_bar->setCurrent(placeOf(m_currentIndex));
    m_button->setSymbol(isAway ? u"chevron.up"_s : u"chevron.down"_s);
    m_button->setToolTip(isAway ? tr("Show Details") : tr("Hide Details"));
    if (isAway || wasAway)
        emit visibilityToggled(!isAway);
    if (!isAway)
        emit tabChanged(index);
}
