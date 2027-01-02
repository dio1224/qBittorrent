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

#include <QList>
#include <QPointer>
#include <QWidget>

class QAction;
class QMenu;
class QSlider;

class ListViews;
class ModeButtons;
class ViewButton;
class ViewOptions;

// Dio: how the list that's open is shown, in the toolbar: as icons, as a list or as a gallery, in which groups and order,
// and how large. The same is in the View menu
class ViewBar final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ViewBar)

public:
    explicit ViewBar(QWidget *parent = nullptr);

    // The list that's open; none: there's nothing here to show another way
    void setViews(ListViews *views);
    ListViews *views() const;

    QList<QAction *> menuActions() const;
    // The groups, the order and the options once more, for a button. A menu of the system's own only hangs in one place, so it gets its own
    QMenu *arrangeMenu(QWidget *parent);
    // For a slider of somebody else's: 0 to 1, and whether there's anything to change
    double sizePart() const;
    void setSizePart(double part);
    bool hasSize() const;

    void showOptions();

    static void fillGroupMenu(QMenu *menu, ListViews *views);
    static void fillSortMenu(QMenu *menu, ListViews *views);

signals:
    void updated();

private:
    void update();

    QPointer<ListViews> m_views;
    ModeButtons *m_modes = nullptr;
    ViewButton *m_groups = nullptr;
    QWidget *m_small = nullptr;
    QSlider *m_size = nullptr;
    QWidget *m_large = nullptr;
    ViewButton *m_more = nullptr;
    QList<QAction *> m_modeActions;
    QMenu *m_groupMenu = nullptr;
    QMenu *m_sortMenu = nullptr;
    QAction *m_optionsAction = nullptr;
    QPointer<ViewOptions> m_options;
};
