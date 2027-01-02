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

#include <QHash>
#include <QList>
#include <QObject>
#include <QPersistentModelIndex>
#include <QPointer>
#include <QSet>
#include <QString>

#include "sidebar.h"

class NativeToolbar;
class QAction;
class QBoxLayout;
class QMainWindow;
class QMenu;
class QTabWidget;
class QTimer;
class SearchWidget;
class ShellFrame;
class TransferListFiltersWidget;
class TransferListWidget;
class ViewBar;

// The window around everything: the sidebar with what there is, the toolbar with what can be done with it, and the page that's
// chosen. The pages, the filters and the actions are the app's own; this only arranges them
class WindowShell final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(WindowShell)

public:
    struct Parts
    {
        QMainWindow *window = nullptr;
        QBoxLayout *layout = nullptr;           // where the pages are now
        QTabWidget *pages = nullptr;
        QWidget *downloads = nullptr;
        TransferListFiltersWidget *filters = nullptr;
        TransferListWidget *list = nullptr;
        ViewBar *views = nullptr;
        QHash<QString, QAction *> actions;
    };

    explicit WindowShell(const Parts &parts);
    ~WindowShell() override;

    // Pages that can be switched on and off
    void setSearch(SearchWidget *search);
    void setFeeds(QWidget *feeds);
    void setLog(QWidget *log);

    QAction *sidebarAction() const;
    QAction *customizeAction() const;
    void showToolbar(bool isShown);
    void focusSearch();
    void newSearch();
    bool isSearchShown() const;
    void setListFilter(const QString &text);
    void pageChanged();

signals:
    void listFilterChanged(const QString &text);
    void toolbarShown(bool isShown);
    void searchReplaced(SearchWidget *search);
    void updated();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    enum class Page
    {
        Downloads,
        Search,
        Feeds,
        Log
    };

    Page page() const;
    void buildToolbar();
    void updateSoon();
    void update();
    void updateToolbar();
    void updateTitle();
    QList<Sidebar::Row> filterRows();
    QList<Sidebar::Row> followedRows() const;
    QList<Sidebar::Row> searchRows() const;
    void activate(const QString &id, Qt::KeyboardModifiers modifiers);
    void showMenu(const QString &id, const QPoint &globalPos);
    void fold(const QString &id);
    bool isFolded(const QString &key) const;
    void showSidebar(bool isShown);
    void fillSpeedMenu();
    void watchFilters();

    Parts m_parts;
    ShellFrame *m_frame = nullptr;
    Sidebar *m_sidebar = nullptr;
    NativeToolbar *m_toolbar = nullptr;
    QPointer<SearchWidget> m_search;
    QPointer<QWidget> m_feeds;
    QPointer<QWidget> m_log;
    QAction *m_sidebarAction = nullptr;
    QAction *m_customizeAction = nullptr;
    QAction *m_downloadAction = nullptr;
    QAction *m_againAction = nullptr;
    QMenu *m_speedMenu = nullptr;
    QTimer *m_updateTimer = nullptr;
    QSet<QString> m_folded;
    QSet<int> m_statuses;               // the ones that are always there
    QHash<QString, QPersistentModelIndex> m_filterOf;
    QStringList m_chosen;               // names of the filters that are on
    QString m_listFilter;
};
