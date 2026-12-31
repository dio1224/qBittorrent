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

#include <functional>
#include <utility>

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

class QAction;
class QKeySequence;
class QMainWindow;
class QMenu;
class QMenuBar;
class SearchWidget;
class WindowShell;

// The menu bar, in the order every Mac app has it. The entries are the app's own actions; what was in it before is still in it
class Menus final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Menus)

public:
    struct Parts
    {
        QMainWindow *window = nullptr;
        QMenuBar *bar = nullptr;
        QMenu *windowMenu = nullptr;
        QMenu *plugins = nullptr;               // only when the app was built with them
        QHash<QString, QAction *> actions;
        QList<QAction *> views;
        QList<std::pair<QString, std::function<void ()>>> pages;    // to go to
        WindowShell *shell = nullptr;
    };

    explicit Menus(const Parts &parts);

    void setSearch(SearchWidget *search);
    // After another page or another search came up
    void update();

private:
    QAction *action(const QString &name) const;
    QAction *add(QMenu *menu, const QString &name) const;
    void addKey(QMenu *menu, const QString &text, const QKeySequence &key, const QString &symbol = {}) const;
    void fillEdit();

    Parts m_parts;
    QPointer<SearchWidget> m_search;
    QMenu *m_file = nullptr;
    QMenu *m_edit = nullptr;
    QMenu *m_searchMenu = nullptr;
    QAction *m_newSearch = nullptr;
    QAction *m_closeSearch = nullptr;
    QAction *m_again = nullptr;
    QAction *m_get = nullptr;
    QAction *m_sites = nullptr;
    QAction *m_extras = nullptr;
};
