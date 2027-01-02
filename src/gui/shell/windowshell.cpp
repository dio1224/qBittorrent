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

#include "windowshell.h"

#include <algorithm>
#include <chrono>

#include <QAbstractItemView>
#include <QAction>
#include <QActionGroup>
#include <QBoxLayout>
#include <QCursor>
#include <QDesktopServices>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QRegularExpression>
#include <QTabWidget>
#include <QTimer>
#include <QUrl>
#include <QWindow>

#include "base/bittorrent/session.h"
#include "base/bittorrent/sessionstatus.h"
#include "base/global.h"
#include "base/net/vpnline.h"
#include "base/preferences.h"
#include "base/search/searchpluginmanager.h"
#include "base/settingvalue.h"
#include "base/utils/misc.h"
#include "gui/pictures/listviews.h"
#include "gui/pictures/look.h"
#include "gui/pictures/viewbar.h"
#include "gui/search/following.h"
#include "gui/search/searchwidget.h"
#include "gui/transferlistfilters/torrentkinds.h"
#include "gui/transferlistfilterswidget.h"
#include "gui/transferlistwidget.h"
#include "motion.h"
#include "nativetoolbar.h"
#include "shellstyle.h"
#include "storage.h"

using namespace std::chrono_literals;

namespace
{
    const int EDGE = 8;                 // around the sidebar
    const int LEAST_WIDTH = 190;
    const int MOST_WIDTH = 400;
    const int USUAL_WIDTH = 236;

    SettingValue<int> &widthSetting()
    {
        static SettingValue<int> value {u"Dio/Sidebar/Width"_s};
        return value;
    }

    SettingValue<bool> &isShownSetting()
    {
        static SettingValue<bool> value {u"Dio/Sidebar/Shown"_s};
        return value;
    }

    SettingValue<QStringList> &foldedSetting()
    {
        static SettingValue<QStringList> value {u"Dio/Sidebar/Folded"_s};
        return value;
    }

    SettingValue<QStringList> &statusesSetting()
    {
        static SettingValue<QStringList> value {u"Dio/Sidebar/Statuses"_s};
        return value;
    }

    // "Downloading (3)"
    std::pair<QString, QString> parted(const QString &text)
    {
        static const QRegularExpression regex {u"^(.*) \\((\\d+)\\)$"_s};
        const QRegularExpressionMatch match = regex.match(text);
        return match.hasMatch() ? std::pair(match.captured(1), match.captured(2)) : std::pair(text, QString());
    }

    struct Sign
    {
        QString symbol;
        Symbols::Tint tint = Symbols::Tint::Accent;
        bool isUsual = false;
    };

    // In the order of StatusFilterWidget
    const QList<Sign> &statusSigns()
    {
        using enum Symbols::Tint;
        static const QList<Sign> signs {
            {u"tray.full"_s, Accent, true}, {u"arrow.down.circle"_s, Accent, true}, {u"arrow.up.circle"_s, Accent, true}, {u"checkmark.circle"_s, Accent, true}, {u"play.circle"_s, Accent}
            , {u"pause.circle"_s, Accent, true}, {u"bolt.circle"_s, Accent}, {u"moon.zzz"_s, Accent}, {u"hourglass"_s, Accent}, {u"arrow.up.circle.dotted"_s, Accent}
            , {u"arrow.down.circle.dotted"_s, Accent}, {u"magnifyingglass.circle"_s, Accent}, {u"folder.circle"_s, Accent}, {u"exclamationmark.circle"_s, Red}};
        return signs;
    }

    // These are worth a row as soon as there's one
    bool needsAttention(const int status)
    {
        return status >= 11;
    }
}

// The sidebar on its piece of paper, and the page beside it
class ShellFrame final : public QWidget
{
public:
    ShellFrame(Sidebar *sidebar, QWidget *pages, QWidget *parent)
        : QWidget(parent)
        , m_sidebar {sidebar}
        , m_pages {pages}
        , m_foot {new StorageBars(this)}
        , m_handle {new QWidget(this)}
        , m_width {std::clamp(widthSetting().get(USUAL_WIDTH), LEAST_WIDTH, MOST_WIDTH)}
        , m_open {isShownSetting().get(true) ? 1.0 : 0.0}
    {
        setObjectName(u"shellFrame"_s);
        setAttribute(Qt::WA_ContentsMarginsRespectsSafeArea, false);
        pages->setParent(this);
        sidebar->setParent(this);
        pages->show();
        sidebar->setVisible(m_open.now() > 0);
        m_foot->setVisible(m_open.now() > 0);
        connect(m_foot, &StorageBars::heightChanged, this, &ShellFrame::place);
        m_handle->setCursor(Qt::SplitHCursor);
        m_handle->installEventFilter(this);
        m_handle->raise();
        m_open.onChange([this](double) { place(); });
        m_open.onDone([this]
        {
            m_sidebar->setVisible(m_open.now() > 0);
            m_foot->setVisible(m_open.now() > 0);
        });
    }

    std::function<void (double x)> moved;       // the sidebar's edge

    bool isOpen() const { return m_open.goal() > 0.5; }

    void setOpen(const bool isOpen)
    {
        isShownSetting() = isOpen;
        if (isOpen)
        {
            m_sidebar->show();
            m_foot->show();
        }
        m_open.go((isOpen ? 1 : 0), 360);
        place();
    }

    double edge() const { return m_width * m_open.now(); }

    // in the bar at the top, with nothing of the page there
    bool isBarAt(const QPoint &pos) const { return (pos.y() < std::max(m_top, 28)) && !childAt(pos); }

    void setTop(const int top)
    {
        if (top == m_top)
            return;
        m_top = top;
        place();
    }

    void place()
    {
        const int x = qRound(edge());
        const int left = x - m_width + EDGE;
        // in a low window the list needs the room more
        const int foot = (height() > 420) ? m_foot->neededHeight() : 0;
        m_sidebar->setGeometry(left, (EDGE + 44), (m_width - EDGE), std::max(0, (height() - (2 * EDGE) - 44 - 6 - foot)));
        m_foot->setGeometry(left, (height() - EDGE - foot), (m_width - EDGE), foot);
        m_pages->setGeometry(x, m_top, (width() - x), std::max(0, (height() - m_top)));
        m_handle->setGeometry((x - 3), (EDGE + 44), 7, std::max(0, (height() - EDGE - 44)));
        m_handle->setVisible(x > 0);
        if (moved)
            moved(x);
        update();
    }

protected:
    void resizeEvent(QResizeEvent *) override { place(); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter {this};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillRect(rect(), Shell::content(palette()));
        const int x = qRound(edge());
        if (x <= 0)
            return;
        const QRectF paper {static_cast<double>(x - m_width + EDGE), static_cast<double>(EDGE), static_cast<double>(m_width - EDGE), (height() - (2.0 * EDGE))};
        Shell::paintPanel(&painter, paper, palette());
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_handle)
        {
            if (event->type() == QEvent::MouseMove)
            {
                const int wanted = mapFromGlobal(static_cast<QMouseEvent *>(event)->globalPosition().toPoint()).x();
                m_width = std::clamp(wanted, LEAST_WIDTH, MOST_WIDTH);
                place();
                return true;
            }
            if (event->type() == QEvent::MouseButtonRelease)
                widthSetting() = m_width;
            if (event->type() == QEvent::MouseButtonDblClick)
            {
                m_width = USUAL_WIDTH;
                widthSetting() = m_width;
                place();
                return true;
            }
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    Sidebar *m_sidebar = nullptr;
    QWidget *m_pages = nullptr;
    StorageBars *m_foot = nullptr;
    QWidget *m_handle = nullptr;
    int m_width = USUAL_WIDTH;
    int m_top = Shell::BAR_HEIGHT;
    Motion::Value m_open;
};

WindowShell::WindowShell(const Parts &parts)
    : QObject(parts.window)
    , m_parts {parts}
    , m_sidebar {new Sidebar}
    , m_updateTimer {new QTimer(this)}
{
    const QStringList folded = foldedSetting().get({u"tracker"_s, u"trackerstatus"_s});
    m_folded = QSet<QString>(folded.cbegin(), folded.cend());
    if (const QStringList statuses = statusesSetting().get(); !statuses.isEmpty())
    {
        for (const QString &status : statuses)
            m_statuses.insert(status.toInt());
    }
    else
    {
        for (int i = 0; i < statusSigns().size(); ++i)
        {
            if (statusSigns()[i].isUsual)
                m_statuses.insert(i);
        }
    }

    parts.window->setWindowFlag(Qt::ExpandedClientAreaHint);
    parts.window->setWindowFlag(Qt::NoTitleBarBackgroundHint);
    parts.window->setAttribute(Qt::WA_ContentsMarginsRespectsSafeArea, false);
    parts.pages->setProperty("noTabs", true);
    parts.pages->tabBar()->hide();
    parts.pages->setDocumentMode(true);
    if (QWidget *central = parts.window->centralWidget())
        central->setAttribute(Qt::WA_ContentsMarginsRespectsSafeArea, false);
    parts.layout->setContentsMargins(0, 0, 0, 0);
    parts.layout->setSpacing(0);
    parts.layout->removeWidget(parts.pages);
    m_frame = new ShellFrame(m_sidebar, parts.pages, parts.window);
    parts.layout->addWidget(m_frame);
    parts.filters->hide();

    m_sidebarAction = new QAction(this);
    m_sidebarAction->setShortcut(Qt::META | Qt::CTRL | Qt::Key_S);
    connect(m_sidebarAction, &QAction::triggered, this, [this] { showSidebar(!m_frame->isOpen()); });
    m_customizeAction = new QAction(tr("Customize Toolbar\u2026"), this);
    connect(m_customizeAction, &QAction::triggered, this, [this] { m_toolbar->customize(); });
    m_downloadAction = new QAction(tr("Download"), this);
    m_againAction = new QAction(tr("Search Again"), this);

    m_updateTimer->setSingleShot(true);
    m_updateTimer->setInterval(30ms);
    connect(m_updateTimer, &QTimer::timeout, this, &WindowShell::update);
    connect(m_sidebar, &Sidebar::activated, this, &WindowShell::activate);
    connect(m_sidebar, &Sidebar::menuRequested, this, &WindowShell::showMenu);
    connect(m_sidebar, &Sidebar::foldRequested, this, &WindowShell::fold);
    connect(m_sidebar, &Sidebar::closeRequested, this, [this](const QString &id)
    {
        if (m_search && id.startsWith(u"search/"))
            m_search->closeTab(id.sliced(7));
    });
    connect(parts.filters, &TransferListFiltersWidget::sectionsChanged, this, &WindowShell::watchFilters);
    watchFilters();
    connect(BitTorrent::Session::instance(), &BitTorrent::Session::statsUpdated, this, &WindowShell::updateTitle);
    connect(parts.list->model(), &QAbstractItemModel::rowsInserted, this, &WindowShell::updateSoon);
    connect(parts.list->model(), &QAbstractItemModel::rowsRemoved, this, &WindowShell::updateSoon);
    connect(parts.list->model(), &QAbstractItemModel::modelReset, this, &WindowShell::updateSoon);
    connect(parts.list->selectionModel(), &QItemSelectionModel::selectionChanged, this, &WindowShell::updateSoon);
    parts.window->installEventFilter(this);

    m_toolbar = new NativeToolbar(parts.window);
    NativeToolbar::letMove(parts.window, [this](const QPoint &pos) { return m_frame->isBarAt(m_frame->mapFrom(m_parts.window, pos)); });
    m_frame->moved = [this](const double x) { m_toolbar->setEdge(x); };
    showSidebar(m_frame->isOpen());
    update();
}

WindowShell::~WindowShell() = default;

QAction *WindowShell::sidebarAction() const
{
    return m_sidebarAction;
}

QAction *WindowShell::customizeAction() const
{
    return m_customizeAction;
}

void WindowShell::showSidebar(const bool isShown)
{
    m_sidebarAction->setText(isShown ? tr("Hide Sidebar") : tr("Show Sidebar"));
    m_sidebarAction->setToolTip(m_sidebarAction->text());
    if (isShown != m_frame->isOpen())
        m_frame->setOpen(isShown);
}

bool WindowShell::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == m_parts.window) && (event->type() == QEvent::Show) && !m_toolbar->isInstalled())
        buildToolbar();
    if ((watched == m_parts.window) && ((event->type() == QEvent::Show) || (event->type() == QEvent::Resize) || (event->type() == QEvent::WindowStateChange)))
        QTimer::singleShot(0, this, [this] { m_toolbar->setEdge(m_frame->edge()); });
    return QObject::eventFilter(watched, event);
}

// ---- The toolbar

void WindowShell::buildToolbar()
{
    const auto action = [this](const QString &name) { return m_parts.actions.value(name); };
    m_toolbar->addButton({.id = u"sidebar"_s, .action = m_sidebarAction, .symbol = u"sidebar.leading"_s});
    m_toolbar->addGroup(u"run"_s, tr("Resume and Pause"), {{.id = u"start"_s, .action = action(u"actionStart"_s), .symbol = u"play"_s}
        , {.id = u"stop"_s, .action = action(u"actionStop"_s), .symbol = u"pause"_s}});
    m_toolbar->addButton({.id = u"delete"_s, .action = action(u"actionDelete"_s), .symbol = u"trash"_s});
    m_toolbar->addButton({.id = u"reveal"_s, .action = action(u"actionOpenDestinationFolder"_s), .symbol = u"folder"_s});
    if (QAction *send = action(u"actionSendToMediawright"_s))
        m_toolbar->addButton({.id = u"send"_s, .action = send, .symbol = u"arrow.up.forward.app"_s});
    m_toolbar->addButton({.id = u"download"_s, .action = m_downloadAction, .symbol = u"arrow.down"_s});
    m_toolbar->addButton({.id = u"again"_s, .action = m_againAction, .symbol = u"arrow.clockwise"_s});

    const QList<QAction *> views = m_parts.views->menuActions();
    m_toolbar->addGroup(u"views"_s, tr("View"), {{.id = u"icons"_s, .action = views[0], .symbol = u"square.grid.2x2"_s}
        , {.id = u"list"_s, .action = views[1], .symbol = u"list.bullet"_s}, {.id = u"gallery"_s, .action = views[2], .symbol = u"squares.below.rectangle"_s}}, true);
    m_toolbar->addMenu(u"arrange"_s, tr("Group and Sort"), u"square.grid.3x1.below.line.grid.1x2"_s, m_parts.views->arrangeMenu(m_parts.window));
    m_toolbar->addSlider(u"size"_s, tr("Size of the Pictures"));
    connect(m_toolbar, &NativeToolbar::sliderMoved, m_parts.views, &ViewBar::setSizePart);
    connect(m_parts.views, &ViewBar::updated, this, &WindowShell::updateSoon);

    m_speedMenu = new QMenu(m_parts.window);
    connect(m_speedMenu, &QMenu::aboutToShow, this, &WindowShell::fillSpeedMenu);
    fillSpeedMenu();
    m_toolbar->addMenu(u"speed"_s, tr("Speed and Connection"), u"gauge.with.dots.needle.50percent"_s, m_speedMenu);

    m_toolbar->addSearch(u"search"_s, tr("Search"));
    connect(m_toolbar, &NativeToolbar::searchEdited, this, [this](const QString &text)
    {
        if (page() != Page::Downloads)
            return;
        m_listFilter = text;
        emit listFilterChanged(text);
    });
    connect(m_toolbar, &NativeToolbar::searchEntered, this, [this](const QString &text)
    {
        if ((page() == Page::Search) && m_search && !text.trimmed().isEmpty())
            m_search->search(text.trimmed());
        else if (page() == Page::Downloads)
            m_parts.list->setFocus();
        m_toolbar->leaveSearch();
    });
    connect(m_toolbar, &NativeToolbar::visibilityChanged, this, &WindowShell::toolbarShown);

    auto *add = new QMenu(m_parts.window);
    add->addAction(action(u"actionDownloadFromURL"_s));
    add->addAction(action(u"actionOpen"_s));
    add->addSeparator();
    add->addAction(action(u"actionCreateTorrent"_s));
    m_toolbar->addMenu(u"add"_s, tr("Add"), u"plus"_s, add, true);

    // not there from the start, but one can put them in
    const auto more = [this, &action](const QString &id, const QString &name, const QString &symbol)
    {
        if (QAction *one = action(name))
            m_toolbar->addButton({.id = id, .action = one, .symbol = symbol});
    };
    more(u"openlink"_s, u"actionDownloadFromURL"_s, u"link"_s);
    more(u"openfile"_s, u"actionOpen"_s, u"document"_s);
    more(u"create"_s, u"actionCreateTorrent"_s, u"document.badge.plus"_s);
    m_toolbar->addGroup(u"queue"_s, tr("Queue"), {{.id = u"top"_s, .action = action(u"actionTopQueuePos"_s), .symbol = u"arrow.up.to.line"_s}
        , {.id = u"up"_s, .action = action(u"actionIncreaseQueuePos"_s), .symbol = u"arrow.up"_s}
        , {.id = u"down"_s, .action = action(u"actionDecreaseQueuePos"_s), .symbol = u"arrow.down"_s}
        , {.id = u"bottom"_s, .action = action(u"actionBottomQueuePos"_s), .symbol = u"arrow.down.to.line"_s}});
    more(u"slow"_s, u"actionUseAlternativeSpeedLimits"_s, u"tortoise"_s);
    more(u"limits"_s, u"actionSetGlobalSpeedLimits"_s, u"speedometer"_s);
    more(u"statistics"_s, u"actionStatistics"_s, u"chart.bar"_s);
    more(u"settings"_s, u"actionOptions"_s, u"gearshape"_s);
    more(u"lock"_s, u"actionLock"_s, u"lock"_s);

    using Bar = NativeToolbar;
    m_toolbar->install({u"room"_s, u"sidebar"_s, u"title"_s, Bar::SPRING, u"run"_s, u"delete"_s, u"reveal"_s, u"send"_s, u"download"_s, u"again"_s, Bar::SPACE
        , u"views"_s, u"arrange"_s, Bar::SPACE, u"size"_s, Bar::SPACE, u"speed"_s, Bar::SPACE, u"search"_s, u"add"_s});
    m_toolbar->setEdge(m_frame->edge());

    if (QWindow *window = m_parts.window->windowHandle())
    {
        const auto fit = [this, window] { m_frame->setTop(window->safeAreaMargins().top()); };
        connect(window, &QWindow::safeAreaMarginsChanged, this, fit);
        fit();
    }
    update();
}

void WindowShell::showToolbar(const bool isShown)
{
    if (m_toolbar->isInstalled())
        m_toolbar->setVisible(isShown);
}

// Asked again while it's there already, what's found so far is searched
void WindowShell::focusSearch()
{
    const bool isSearch = (page() == Page::Search) && m_search;
    if (isSearch && m_search->currentTab().isEmpty())
        m_search->showTab({});
    else if (isSearch && m_toolbar->isSearchFocused())
    {
        m_toolbar->leaveSearch();
        m_search->focusFilter();
    }
    else
        m_toolbar->focusSearch();
}

void WindowShell::newSearch()
{
    if (!m_search)
        return;
    m_toolbar->leaveSearch();
    m_parts.pages->setCurrentWidget(m_search);
    m_search->showTab({});
    update();
}

bool WindowShell::isSearchShown() const
{
    return page() == Page::Search;
}

void WindowShell::setListFilter(const QString &text)
{
    m_listFilter = text;
    if (page() == Page::Downloads)
        m_toolbar->setSearchText(text);
}

void WindowShell::fillSpeedMenu()
{
    using Utils::Misc::friendlyUnit;
    const auto *session = BitTorrent::Session::instance();
    const BitTorrent::SessionStatus &status = session->status();
    const auto *pref = Preferences::instance();
    const auto action = [this](const QString &name) { return m_parts.actions.value(name); };
    m_speedMenu->clear();
    const auto say = [this](const QString &text) { m_speedMenu->addAction(text)->setEnabled(false); };
    const auto limited = [](const int limit) { return (limit > 0) ? tr(", at most %1").arg(friendlyUnit(limit, true)) : QString(); };
    m_speedMenu->addSection(tr("Now"));
    say(tr("Downloading %1%2").arg(friendlyUnit(status.payloadDownloadRate, true), limited(session->downloadSpeedLimit())));
    say(tr("Uploading %1%2").arg(friendlyUnit(status.payloadUploadRate, true), limited(session->uploadSpeedLimit())));
    m_speedMenu->addSection(tr("Since the App Was Opened"));
    say(tr("%1 downloaded").arg(friendlyUnit(status.totalPayloadDownload)));
    say(tr("%1 uploaded").arg(friendlyUnit(status.totalPayloadUpload)));
    m_speedMenu->addSection(tr("Connection"));
    if (const auto *vpn = Net::VpnLine::instance(); vpn->isWaiting())
        say(tr("Waiting for the VPN. Torrents only go through it"));
    else if (vpn->isWanted())
    {
        say(tr("Only through %1").arg(vpn->name()));
        say((vpn->line().port <= 0) ? tr("Turn on its port forwarding to reach more people") : status.hasIncomingConnections ? tr("Others can reach you") : tr("Nobody has reached you yet"));
    }
    else
        say(!session->isListening() ? tr("Offline: the port can't be opened") : status.hasIncomingConnections ? tr("Online") : tr("Online, but nobody can reach you directly"));
    if (session->isDHTEnabled())
        say(tr("%1 DHT nodes").arg(status.dhtNodes));
    // the same number as at the foot of the sidebar: two that differ by what macOS clears away by itself are a riddle
    const QList<Storage::Disk> disks = Storage::instance()->disks();
    if (const auto mac = std::ranges::find(disks, u"mac"_s, &Storage::Disk::id); (mac != disks.cend()) && (mac->free > 0))
        say(tr("%1 free on the Mac").arg(friendlyUnit(mac->free, false, 0)));
    else if (const qint64 free = session->freeDiskSpace(); free > 0)
        say(tr("%1 free on the disk").arg(friendlyUnit(free)));
    if (pref->isStatusbarExternalIPDisplayed())
    {
        for (const QString &address : {session->lastExternalIPv4Address(), session->lastExternalIPv6Address()})
        {
            if (!address.isEmpty())
                say(tr("Address %1").arg(address));
        }
    }
    m_speedMenu->addSeparator();
    m_speedMenu->addAction(action(u"actionUseAlternativeSpeedLimits"_s));
    m_speedMenu->addAction(action(u"actionSetGlobalSpeedLimits"_s));
    m_speedMenu->addSeparator();
    m_speedMenu->addAction(action(u"actionPauseSession"_s));
    m_speedMenu->addAction(action(u"actionResumeSession"_s));
    m_speedMenu->addAction(action(u"actionStatistics"_s));
}

void WindowShell::updateToolbar()
{
    if (!m_toolbar->isInstalled())
        return;
    const Page now = page();
    const bool isTab = (now == Page::Search) && m_search && !m_search->currentTab().isEmpty();
    for (const QString &id : {u"run"_s, u"delete"_s, u"reveal"_s, u"send"_s, u"queue"_s})
        m_toolbar->setShown(id, (now == Page::Downloads));
    for (const QString &id : {u"download"_s, u"again"_s})
        m_toolbar->setShown(id, isTab);
    const bool hasViews = m_parts.views->views() && ((now == Page::Downloads) || isTab);
    for (const QString &id : {u"views"_s, u"arrange"_s, u"size"_s})
        m_toolbar->setShown(id, hasViews);
    m_toolbar->setSlider(m_parts.views->sizePart(), m_parts.views->hasSize());
    m_toolbar->setShown(u"search"_s, ((now == Page::Downloads) || isTab));
    if (now == Page::Downloads)
    {
        m_toolbar->setSearchHint(tr("Find in Downloads"));
        m_toolbar->setSearchText(m_listFilter);
    }
    else if (isTab)
    {
        m_toolbar->setSearchHint(tr("Search Sites"));
        const QString id = m_search->currentTab();
        for (const SearchWidget::Tab &tab : m_search->tabs())
        {
            if (tab.id == id)
                m_toolbar->setSearchText(tab.pattern);
        }
    }
    m_parts.views->setVisible(false);
}

void WindowShell::updateTitle()
{
    if (!m_toolbar->isInstalled())
        return;
    QString title;
    QStringList facts;
    switch (page())
    {
    case Page::Downloads:
        {
            title = m_chosen.isEmpty() ? tr("All Downloads") : m_chosen.join(u" \u00B7 "_s);
            const int count = m_parts.list->model()->rowCount();
            const int selected = static_cast<int>(m_parts.list->selectionModel()->selectedRows().size());
            facts.append((selected > 1) ? tr("%1 of %2 selected").arg(QString::number(selected), QString::number(count))
                : (count == 1) ? tr("1 item") : tr("%1 items").arg(count));
        }
        break;
    case Page::Search:
        {
            title = tr("New Search");
            const QString id = m_search ? m_search->currentTab() : QString();
            for (const SearchWidget::Tab &tab : (id.isEmpty() ? QList<SearchWidget::Tab>() : m_search->tabs()))
            {
                if (tab.id != id)
                    continue;
                title = tab.pattern;
                if (const Following::Page *one = tab.isFollowed ? Following::instance()->page(tab.id) : nullptr)
                {
                    title = one->user;
                    facts.append((tab.shown == 1) ? tr("1 release") : tr("%1 releases").arg(tab.shown));
                    if (!one->fresh.isEmpty())
                        facts.append(tr("%1 new").arg(one->fresh.size()));
                    if (one->isLooking)
                        facts.append(tr("Checking"));
                    continue;
                }
                const QString found = (tab.shown == tab.total) ? ((tab.total == 1) ? tr("1 result") : tr("%1 results").arg(tab.total))
                    : tr("%1 of %2 results").arg(QString::number(tab.shown), QString::number(tab.total));
                facts.append(tab.isBusy ? ((tab.total > 0) ? tr("Searching, %1 so far").arg(found) : tr("Searching")) : (tab.total == 0) ? tr("Nothing found") : found);
            }
        }
        break;
    case Page::Feeds:
        title = tr("Feeds");
        break;
    case Page::Log:
        title = tr("Log");
        break;
    }
    const auto *session = BitTorrent::Session::instance();
    const BitTorrent::SessionStatus &status = session->status();
    if (session->isPaused())
        facts.append(tr("Paused"));
    else if (Net::VpnLine::instance()->isWaiting())
        facts.append(tr("Waiting for the VPN"));
    if (status.payloadDownloadRate > 0)
        facts.append(u"\u2193 "_s + Utils::Misc::friendlyUnit(status.payloadDownloadRate, true));
    if (status.payloadUploadRate > 0)
        facts.append(u"\u2191 "_s + Utils::Misc::friendlyUnit(status.payloadUploadRate, true));
    m_toolbar->setTitle(title, facts.join(u" \u00B7 "_s));
}

// ---- The sidebar

void WindowShell::watchFilters()
{
    for (const TransferListFiltersWidget::Section &section : asConst(m_parts.filters->sections()))
    {
        const QAbstractItemModel *model = section.view->model();
        connect(model, &QAbstractItemModel::dataChanged, this, &WindowShell::updateSoon, Qt::UniqueConnection);
        connect(model, &QAbstractItemModel::rowsInserted, this, &WindowShell::updateSoon, Qt::UniqueConnection);
        connect(model, &QAbstractItemModel::rowsRemoved, this, &WindowShell::updateSoon, Qt::UniqueConnection);
        connect(model, &QAbstractItemModel::modelReset, this, &WindowShell::updateSoon, Qt::UniqueConnection);
        connect(section.view->selectionModel(), &QItemSelectionModel::currentChanged, this, &WindowShell::updateSoon, Qt::UniqueConnection);
    }
    updateSoon();
}

void WindowShell::setSearch(SearchWidget *search)
{
    if (m_search)
        disconnect(m_search, nullptr, this, nullptr);
    m_search = search;
    if (search)
    {
        connect(search, &SearchWidget::tabsChanged, this, &WindowShell::updateSoon);
        connect(search, &QObject::destroyed, this, &WindowShell::updateSoon);
        const QList<QAction *> actions = search->tabActions();
        const auto follow = [this](QAction *mine, QAction *theirs)
        {
            disconnect(mine, nullptr, this, nullptr);
            connect(mine, &QAction::triggered, theirs, &QAction::trigger);
            const auto copy = [mine, theirs]
            {
                mine->setText(theirs->text());
                mine->setToolTip(theirs->toolTip());
                mine->setEnabled(theirs->isEnabled());
            };
            connect(theirs, &QAction::changed, mine, copy);
            copy();
        };
        follow(m_downloadAction, actions[0]);
        follow(m_againAction, actions[1]);
    }
    emit searchReplaced(search);
    updateSoon();
}

void WindowShell::setFeeds(QWidget *feeds)
{
    m_feeds = feeds;
    updateSoon();
}

void WindowShell::setLog(QWidget *log)
{
    m_log = log;
    updateSoon();
}

WindowShell::Page WindowShell::page() const
{
    const QWidget *current = m_parts.pages->currentWidget();
    if (m_search && (current == m_search))
        return Page::Search;
    if (m_feeds && (current == m_feeds))
        return Page::Feeds;
    if (m_log && (current == m_log))
        return Page::Log;
    return Page::Downloads;
}

void WindowShell::pageChanged()
{
    update();
}

void WindowShell::updateSoon()
{
    if (!m_updateTimer->isActive())
        m_updateTimer->start();
}

void WindowShell::update()
{
    QList<Sidebar::Row> rows = filterRows();
    // searches come right after the downloads
    if (m_search)
    {
        const auto place = std::ranges::find_if(rows, [](const Sidebar::Row &row) { return row.isHeading && (row.id != u"heading/status") && (row.id != u"heading/library"); });
        qsizetype at = std::distance(rows.begin(), place);
        for (const Sidebar::Row &row : asConst(followedRows() + searchRows()))
            rows.insert(at++, row);
    }
    if (m_feeds || m_log)
    {
        rows.append({.id = u"heading/more"_s, .name = tr("More"), .isHeading = true, .isFolded = isFolded(u"more"_s)});
        if (!isFolded(u"more"_s))
        {
            if (m_feeds)
            {
                const auto [name, count] = parted(m_parts.pages->tabText(m_parts.pages->indexOf(m_feeds)));
                rows.append({.id = u"page/feeds"_s, .name = tr("Feeds"), .detail = ((count == u"0") ? QString() : count), .symbol = u"dot.radiowaves.up.forward"_s, .isChosen = (page() == Page::Feeds)});
            }
            if (m_log)
                rows.append({.id = u"page/log"_s, .name = tr("Log"), .symbol = u"text.alignleft"_s, .isChosen = (page() == Page::Log)});
        }
    }
    if (page() == Page::Downloads)
    {
        // each section looks the way it was left
        QStringList places;
        for (const Sidebar::Row &row : asConst(rows))
        {
            if (row.isChosen && (m_filterOf.value(row.id).row() + (row.id.startsWith(u"status/") ? 0 : 1) > 0))
                places.append(row.id);
        }
        Look::of(Look::Where::Downloads)->setPlace(places.join(u'|'));
    }
    m_sidebar->setRows(rows);
    updateToolbar();
    updateTitle();
    emit updated();
}

bool WindowShell::isFolded(const QString &key) const
{
    return m_folded.contains(key);
}

QList<Sidebar::Row> WindowShell::filterRows()
{
    QList<Sidebar::Row> rows;
    m_filterOf.clear();
    m_chosen.clear();
    const bool isHere = (page() == Page::Downloads);
    const QList<TransferListFiltersWidget::Section> sections = m_parts.filters->sections();
    const auto isAll = [](const QModelIndex &index) { return !index.isValid() || ((index.row() == 0) && !index.parent().isValid()); };
    const bool isOther = std::ranges::any_of(sections, [&isAll](const TransferListFiltersWidget::Section &section)
    {
        return (section.key != u"status") && !isAll(section.view->currentIndex());
    });
    const bool hidesEmpty = Preferences::instance()->getHideZeroStatusFilters();

    for (const TransferListFiltersWidget::Section &section : sections)
    {
        const bool isStatus = (section.key == u"status");
        const bool isTracker = section.key.startsWith(u"tracker");
        const bool isLibrary = (section.key == u"library");
        const QAbstractItemModel *model = section.view->model();
        const QModelIndex current = section.view->currentIndex();
        QList<Sidebar::Row> own;
        const std::function<void (const QModelIndex &, int, const QString &)> add = [&](const QModelIndex &parent, const int depth, const QString &path)
        {
            for (int i = 0; i < model->rowCount(parent); ++i)
            {
                const QModelIndex index = model->index(i, 0, parent);
                const auto [name, count] = parted(index.data().toString());
                const bool isChosen = isHere && (index == current) && (isStatus ? ((i != 0) || !isOther) : !isAll(index));
                if (isChosen)
                    m_chosen.append((isStatus && (i == 0)) ? tr("All Downloads") : name);
                const QString id = section.key + u'/' + path + name;
                m_filterOf.insert(id, index);
                if (!isStatus && isAll(index))
                    continue;
                const bool isEmpty = (count == u"0");
                if (isStatus && !isChosen && (i != 0) && !(m_statuses.contains(i) ? !(hidesEmpty && isEmpty) : (needsAttention(i) && !isEmpty)))
                    continue;
                // "Uncategorized" and the trackers' complaints
                const bool isSpecial = !isStatus && !isLibrary && !parent.isValid() && (i < (isTracker ? 5 : 2)) && (!isTracker || !name.contains(u'.'));
                if ((isSpecial || isLibrary) && isEmpty && !isChosen)
                    continue;
                // without categories of your own there's nothing to tell apart
                if ((section.key == u"category") && isSpecial && !isChosen && (model->rowCount() <= 2))
                    continue;

                Sidebar::Row row {.id = id, .name = ((isStatus && (i == 0)) ? tr("All Downloads") : name), .detail = (isEmpty ? QString() : count), .depth = depth, .isChosen = isChosen};
                if (isStatus)
                {
                    row.symbol = statusSigns().value(i).symbol;
                    row.tint = statusSigns().value(i).tint;
                }
                else if (isLibrary)
                    row.symbol = TorrentKinds::symbolOf(static_cast<TorrentKinds::Kind>(i - 1));
                else if (section.key == u"category")
                    row.symbol = isSpecial ? u"questionmark.folder"_s : u"folder"_s;
                else if (isSpecial)
                    row.symbol = (i == 1) ? u"icloud.slash"_s : u"exclamationmark.icloud"_s;
                else
                {
                    row.icon = index.data(Qt::DecorationRole).value<QIcon>();
                    if (row.icon.isNull() || (row.icon.name() == u"antenna.radiowaves.left.and.right"))
                        row.symbol = u"antenna.radiowaves.left.and.right"_s;
                }
                own.append(row);
                add(index, (depth + 1), (path + name + u'/'));
            }
        };
        add({}, 0, {});
        if (own.isEmpty())
            continue;
        const bool isShut = isFolded(section.key);
        rows.append({.id = (u"heading/"_s + section.key), .name = section.title, .isHeading = true, .isFolded = isShut});
        for (const Sidebar::Row &row : asConst(own))
        {
            // what's chosen can be seen, even so
            if (!isShut || row.isChosen)
                rows.append(row);
        }
    }
    return rows;
}

// Groups and uploaders, with how much of theirs is new
QList<Sidebar::Row> WindowShell::followedRows() const
{
    const auto *following = Following::instance();
    if (!following || following->pages().isEmpty())
        return {};
    const QString current = (page() == Page::Search) ? m_search->currentTab() : u"-"_s;
    const bool isShut = isFolded(u"follow"_s);
    QList<Sidebar::Row> rows;
    rows.append({.id = u"heading/follow"_s, .name = tr("Following"), .isHeading = true, .isFolded = isShut});
    for (const Following::Page &one : following->pages())
    {
        const qsizetype fresh = one.fresh.size();
        if (isShut && (one.id != current))
            continue;
        QString tip = one.isPerson() ? tr("%1 on %2").arg(one.user, SearchPluginManager::instance()->pluginFullName(one.site)) : tr("Everything from %1").arg(one.user);
        if (fresh > 0)
            tip += u'\n' + ((fresh == 1) ? tr("1 new release") : tr("%1 new releases").arg(fresh));
        rows.append({.id = (u"follow/"_s + one.id), .name = one.user, .detail = ((fresh > 0) ? QString::number(fresh) : QString())
            , .symbol = (one.isPerson() ? u"person.crop.circle"_s : u"person.2"_s), .tip = tip, .isChosen = (one.id == current), .isBusy = one.isLooking});
    }
    return rows;
}

QList<Sidebar::Row> WindowShell::searchRows() const
{
    const QString current = (page() == Page::Search) ? m_search->currentTab() : u"-"_s;
    QList<Sidebar::Row> rows;
    rows.append({.id = u"heading/search"_s, .name = tr("Searches"), .isHeading = true, .isFolded = isFolded(u"search"_s)});
    rows.append({.id = u"search/"_s, .name = tr("New Search"), .symbol = u"magnifyingglass"_s, .isChosen = current.isEmpty()});
    const QList<SearchWidget::Tab> tabs = m_search->tabs();
    // the newest first
    for (auto tab = tabs.crbegin(); tab != tabs.crend(); ++tab)
    {
        if (tab->isFollowed || (isFolded(u"search"_s) && (tab->id != current)))
            continue;
        rows.append({.id = (u"search/"_s + tab->id), .name = tab->pattern, .detail = ((tab->shown > 0) ? QString::number(tab->shown) : QString())
            , .symbol = (tab->isPerson ? u"person.crop.circle"_s : u"text.magnifyingglass"_s), .tip = (tab->tip.isEmpty() ? tab->pattern : tab->tip), .isChosen = (tab->id == current), .isBusy = tab->isBusy, .canClose = true});
    }
    return rows;
}

void WindowShell::activate(const QString &id, const Qt::KeyboardModifiers modifiers)
{
    const auto show = [this](QWidget *page)
    {
        if (!page || (m_parts.pages->currentWidget() == page))
            return;
        Motion::crossFade(m_parts.pages, [this, page] { m_parts.pages->setCurrentWidget(page); });
    };
    if (id.startsWith(u"search/"))
    {
        if (!m_search)
            return;
        const QString tab = id.sliced(7);
        show(m_search);
        m_search->showTab(tab);
    }
    else if (id.startsWith(u"follow/"))
    {
        if (!m_search)
            return;
        show(m_search);
        m_search->showFollowed(id.sliced(7));
    }
    else if (id == u"page/feeds")
    {
        show(m_feeds);
    }
    else if (id == u"page/log")
    {
        show(m_log);
    }
    else if (const auto iter = m_filterOf.constFind(id); (iter != m_filterOf.cend()) && iter->isValid())
    {
        const QModelIndex index = *iter;
        const bool isAdded = modifiers.testFlag(Qt::ControlModifier);       // the Command key
        for (const TransferListFiltersWidget::Section &section : asConst(m_parts.filters->sections()))
        {
            const QModelIndex all = section.view->model()->index(0, 0);
            if (section.view->model() == index.model())
                section.view->setCurrentIndex((isAdded && (section.view->currentIndex() == index)) ? all : index);
            else if (!isAdded && (section.view->currentIndex() != all))
                section.view->setCurrentIndex(all);
        }
        show(m_parts.downloads);
    }
    update();
}

void WindowShell::fold(const QString &id)
{
    const QString key = id.section(u'/', 1);
    if (!m_folded.remove(key))
        m_folded.insert(key);
    foldedSetting() = QStringList(m_folded.cbegin(), m_folded.cend());
    update();
}

void WindowShell::showMenu(const QString &id, const QPoint &globalPos)
{
    if (id.startsWith(u"search/") || (id == u"heading/search"))
    {
        if (!m_search)
            return;
        if (const QString tab = id.startsWith(u"search/") ? id.sliced(7) : QString(); !tab.isEmpty())
            return m_search->showTabMenu(tab);
        auto *menu = new QMenu(m_parts.window);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->addAction(tr("New Search"), this, [this] { activate(u"search/"_s, {}); });
        menu->addAction(tr("Search Sites\u2026"), m_search, &SearchWidget::pluginsButtonClicked);
        menu->popup(globalPos);
        return;
    }
    if (id.startsWith(u"follow/") || (id == u"heading/follow"))
    {
        auto *following = Following::instance();
        if (!following)
            return;
        auto *menu = new QMenu(m_parts.window);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        if (id == u"heading/follow")
        {
            menu->addAction(tr("Check All Now"), following, &Following::lookAll);
            menu->popup(globalPos);
            return;
        }
        const QString which = id.sliced(7);
        const Following::Page *one = following->page(which);
        if (!one)
            return menu->deleteLater();
        menu->addAction(tr("Open"), this, [this, id] { activate(id, {}); });
        QAction *look = menu->addAction(tr("Check Now"), following, [following, which] { following->look(which, true); });
        look->setEnabled(!one->isLooking);
        if (one->address.startsWith(u"http"))
            menu->addAction(tr("Open %1's Page").arg(QString(one->user).replace(u'&', u"&&"_s)), this, [address = one->address] { QDesktopServices::openUrl(QUrl(address)); });
        menu->addSeparator();
        menu->addAction(tr("Stop Following"), following, [following, which] { following->stop(which); }, Qt::QueuedConnection);
        menu->popup(globalPos);
        return;
    }
    if (id == u"heading/status")
    {
        // which of them are always there
        auto *menu = new QMenu(m_parts.window);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        menu->addSection(tr("Show in Sidebar"));
        const QAbstractItemModel *model = m_parts.filters->sections().first().view->model();
        for (int i = 1; i < model->rowCount(); ++i)
        {
            QAction *action = menu->addAction(parted(model->index(i, 0).data().toString()).first, this, [this, i](const bool isOn)
            {
                if (isOn)
                    m_statuses.insert(i);
                else
                    m_statuses.remove(i);
                QStringList list {u"0"_s};
                for (const int status : asConst(m_statuses))
                    list.append(QString::number(status));
                statusesSetting() = list;
                update();
            });
            action->setCheckable(true);
            action->setChecked(m_statuses.contains(i));
        }
        menu->popup(globalPos);
        return;
    }
    for (const TransferListFiltersWidget::Section &section : asConst(m_parts.filters->sections()))
    {
        if (id == (u"heading/"_s + section.key))
        {
            section.view->setCurrentIndex(section.view->model()->index(0, 0));
            emit section.view->customContextMenuRequested({});
        }
        else if (id.startsWith(section.key + u'/'))
        {
            activate(id, {});
            emit section.view->customContextMenuRequested({});
        }
    }
}
