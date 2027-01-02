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

#include "menus.h"

#include <QAction>
#include <QApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>

#include "base/global.h"
#include "gui/forget.h"
#include "gui/search/searchwidget.h"
#include "symbols.h"
#include "windowshell.h"

Menus::Menus(const Parts &parts)
    : QObject(parts.window)
    , m_parts {parts}
{
    QMenuBar *bar = parts.bar;
    bar->clear();
    const auto menu = [bar](const QString &title)
    {
        auto *one = new QMenu(title, bar);
        bar->addMenu(one);
        return one;
    };

    // File
    m_file = menu(tr("File"));
    m_newSearch = m_file->addAction(Symbols::icon(u"magnifyingglass"_s), tr("New Search"), this, [this]
    {
        if (m_search)
            m_parts.shell->newSearch();
    });
    m_newSearch->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_N), QKeySequence(Qt::CTRL | Qt::Key_T)});
    m_file->addSeparator();
    add(m_file, u"actionDownloadFromURL"_s);
    add(m_file, u"actionOpen"_s);
    if (QAction *create = add(m_file, u"actionCreateTorrent"_s))
        create->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_N);
    m_file->addSeparator();
    m_closeSearch = m_file->addAction(tr("Close Search"));
    add(m_file, u"actionCloseWindow"_s);
    m_file->addSeparator();
    add(m_file, u"actionPhone"_s);
    if (QAction *lock = action(u"actionLock"_s))
    {
        // it has a menu of its own behind it, so locking gets an entry in there
        QMenu *behind = lock->menu();
        auto *locks = m_file->addMenu(Symbols::icon(u"lock"_s), tr("Lock"));
        auto *now = locks->addAction(lock->text(), lock, &QAction::trigger);
        now->setShortcut(lock->shortcut());
        locks->addSeparator();
        if (behind)
            locks->addActions(behind->actions());
    }
    add(m_file, u"actionManageCookies"_s);
    // these find their way into the app's own menu
    add(m_file, u"actionOptions"_s);
    if (QAction *settings = action(u"actionOptions"_s))
        settings->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_Comma), QKeySequence(Qt::ALT | Qt::Key_O)});
    add(m_file, u"actionExit"_s);
    QAction *forget = m_file->addAction(Symbols::icon(u"clock.arrow.circlepath"_s), tr("Clear All History\u2026"), this, [window = parts.window] { Forget::instance()->ask(window); });
    forget->setMenuRole(QAction::ApplicationSpecificRole);

    fillEdit();

    // View
    QMenu *view = menu(tr("View"));
    for (qsizetype i = 0; i < parts.views.size(); ++i)
    {
        if (i == 3)
            view->addSeparator();
        // one with entries of its own only hangs in one place: it's dead wherever else it is
        if (parts.views[i]->menu())
        {
            for (QObject *place : asConst(parts.views[i]->associatedObjects()))
            {
                if (auto *former = qobject_cast<QMenu *>(place))
                    former->removeAction(parts.views[i]);
            }
        }
        view->addAction(parts.views[i]);
    }
    view->addSeparator();
    QMenu *pictures = view->addMenu(Symbols::icon(u"photo"_s), tr("Pictures"));
    for (const QString &name : {u"actionPicturesInLists"_s, u"actionArtwork"_s, u"actionSearchStills"_s})
        add(pictures, name);
    add(view, u"actionDetails"_s);
    view->addSeparator();
    view->addAction(parts.shell->sidebarAction());
    add(view, u"actionTopToolBar"_s);
    view->addAction(parts.shell->customizeAction());
    add(view, u"actionShowStatusbar"_s);
    add(view, u"actionSpeedInTitleBar"_s);
    view->addSeparator();
    add(view, u"actionSearchWidget"_s);
    add(view, u"actionRSSReader"_s);
    QMenu *log = view->addMenu(Symbols::icon(u"doc.text"_s), tr("Log"));
    add(log, u"actionExecutionLogs"_s);
    log->addSeparator();
    for (const QString &name : {u"actionNormalMessages"_s, u"actionInformationMessages"_s, u"actionWarningMessages"_s, u"actionCriticalMessages"_s})
        add(log, name);
    QMenu *go = view->addMenu(Symbols::icon(u"arrow.turn.down.right"_s), tr("Go To"));
    for (const auto &[name, how] : parts.pages)
        connect(go->addAction(name), &QAction::triggered, this, how);

    // Downloads
    QMenu *downloads = menu(tr("Downloads"));
    add(downloads, u"actionStart"_s);
    add(downloads, u"actionStop"_s);
    downloads->addSeparator();
    add(downloads, u"actionOpenDestinationFolder"_s);
    add(downloads, u"actionSendToMediawright"_s);
    downloads->addSeparator();
    QMenu *queue = downloads->addMenu(Symbols::icon(u"list.number"_s), tr("Queue"));
    for (const QString &name : {u"actionTopQueuePos"_s, u"actionIncreaseQueuePos"_s, u"actionDecreaseQueuePos"_s, u"actionBottomQueuePos"_s})
        add(queue, name);
    if (const QAction *top = action(u"actionTopQueuePos"_s))
    {
        const auto follow = [queue, top] { queue->menuAction()->setVisible(top->isVisible()); };
        connect(top, &QAction::changed, queue, follow);
        follow();
    }
    add(downloads, u"actionDelete"_s);
    downloads->addSeparator();
    add(downloads, u"actionPauseSession"_s);
    add(downloads, u"actionResumeSession"_s);
    add(downloads, u"actionUseAlternativeSpeedLimits"_s);
    add(downloads, u"actionSetGlobalSpeedLimits"_s);
    downloads->addSeparator();
    QMenu *finished = downloads->addMenu(Symbols::icon(u"checkmark.circle"_s), tr("When Downloads Finish"));
    for (const QString &name : {u"actionAutoShutdownDisabled"_s, u"actionAutoExit"_s, u"actionAutoSuspend"_s, u"actionAutoReboot"_s, u"actionAutoShutdown"_s})
        add(finished, name);
    add(downloads, u"actionStatistics"_s);

    // Search
    m_searchMenu = menu(tr("Search"));
    m_again = m_searchMenu->addAction(tr("Search Again"));
    m_again->setIcon(Symbols::icon(u"arrow.clockwise"_s));
    m_again->setShortcut(Qt::CTRL | Qt::ALT | Qt::Key_R);
    m_get = m_searchMenu->addAction(tr("Download the Selected Results"));
    m_get->setIcon(Symbols::icon(u"arrow.down.circle"_s));
    m_searchMenu->addSeparator();
    m_sites = m_searchMenu->addAction(Symbols::icon(u"puzzlepiece.extension"_s), tr("Search Sites\u2026"), this, [this]
    {
        if (m_search)
            m_search->pluginsButtonClicked();
    });
    connect(m_searchMenu, &QMenu::aboutToShow, this, &Menus::update);

    if (parts.windowMenu)
        bar->addMenu(parts.windowMenu);
    if (parts.plugins)
        bar->addMenu(parts.plugins);

    QMenu *help = menu(tr("Help"));
    add(help, u"actionDocumentation"_s);
    help->addSeparator();
    add(help, u"actionDonateMoney"_s);
    add(help, u"actionAbout"_s);

    update();
}

QAction *Menus::action(const QString &name) const
{
    return m_parts.actions.value(name);
}

QAction *Menus::add(QMenu *menu, const QString &name) const
{
    QAction *one = action(name);
    if (one)
        menu->addAction(one);
    return one;
}

// For whatever has the keyboard: the same as pressing the keys there
void Menus::addKey(QMenu *menu, const QString &text, const QKeySequence &key, const QString &symbol) const
{
    QAction *one = menu->addAction((symbol.isEmpty() ? QIcon() : Symbols::icon(symbol)), text);
    one->setShortcut(key);
    connect(one, &QAction::triggered, this, [key]
    {
        QWidget *widget = QApplication::focusWidget();
        if (!widget || key.isEmpty())
            return;
        for (const QEvent::Type type : {QEvent::KeyPress, QEvent::KeyRelease})
        {
            QKeyEvent event {type, key[0].key(), key[0].keyboardModifiers()};
            QCoreApplication::sendEvent(widget, &event);
        }
    });
}

void Menus::fillEdit()
{
    m_edit = new QMenu(tr("Edit"), m_parts.bar);
    m_parts.bar->addMenu(m_edit);
    addKey(m_edit, tr("Undo"), QKeySequence::Undo, u"arrow.uturn.backward"_s);
    addKey(m_edit, tr("Redo"), QKeySequence::Redo, u"arrow.uturn.forward"_s);
    m_edit->addSeparator();
    addKey(m_edit, tr("Cut"), QKeySequence::Cut, u"scissors"_s);
    addKey(m_edit, tr("Copy"), QKeySequence::Copy, u"document.on.document"_s);
    addKey(m_edit, tr("Paste"), QKeySequence::Paste, u"document.on.clipboard"_s);
    addKey(m_edit, tr("Select All"), QKeySequence::SelectAll);
    m_edit->addSeparator();
    QAction *find = m_edit->addAction(Symbols::icon(u"text.magnifyingglass"_s), tr("Find\u2026"), m_parts.shell, &WindowShell::focusSearch);
    find->setShortcuts({QKeySequence(QKeySequence::Find), QKeySequence(Qt::CTRL | Qt::Key_E)});
}

void Menus::setSearch(SearchWidget *search)
{
    if (m_search)
        disconnect(m_search, nullptr, this, nullptr);
    m_search = search;
    if (m_extras)
    {
        m_extras->menu()->deleteLater();
        m_extras = nullptr;
    }
    for (QAction *mine : {m_again, m_get, m_closeSearch})
        disconnect(mine, &QAction::triggered, nullptr, nullptr);
    if (search)
    {
        const QList<QAction *> theirs = search->tabActions();
        connect(m_get, &QAction::triggered, theirs[0], &QAction::trigger);
        connect(m_again, &QAction::triggered, theirs[1], &QAction::trigger);
        connect(m_closeSearch, &QAction::triggered, theirs[2], &QAction::trigger);
        for (const QAction *one : theirs)
            connect(one, &QAction::changed, this, &Menus::update);
        // the one behind the button can only be in one place at a time
        QMenu *extras = search->createExtrasMenu(m_searchMenu);
        extras->setTitle(tr("Extras"));
        extras->setIcon(Symbols::icon(u"ellipsis.circle"_s));
        m_extras = m_searchMenu->addMenu(extras);
    }
    update();
}

void Menus::update()
{
    const QList<QAction *> theirs = m_search ? m_search->tabActions() : QList<QAction *>();
    const bool isTab = m_search && m_parts.shell->isSearchShown() && theirs[2]->isEnabled();
    m_newSearch->setEnabled(m_search);
    m_sites->setEnabled(m_search);
    m_again->setEnabled(isTab);
    m_get->setEnabled(isTab && theirs[0]->isEnabled());
    m_closeSearch->setEnabled(isTab);
    if (m_search)
        m_again->setText(theirs[1]->text());
    // the same keys close what's in front: a search first, like a tab in a browser
    if (QAction *close = action(u"actionCloseWindow"_s))
        close->setShortcut(isTab ? QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_W) : QKeySequence(Qt::CTRL | Qt::Key_W));
    m_closeSearch->setShortcut(isTab ? QKeySequence(Qt::CTRL | Qt::Key_W) : QKeySequence());
}
