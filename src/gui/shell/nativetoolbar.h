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
#include <memory>

#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class QAction;
class QMenu;
class QPoint;
class QWidget;

// The window's toolbar, the system's own one: with its glass, its menu for what doesn't fit, and its sheet for choosing what's in
// it. What a button does is up to an action of the app, which is in the menu bar as well
class NativeToolbar final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(NativeToolbar)

public:
    struct Button
    {
        QString id;
        QAction *action = nullptr;
        QString symbol;
    };

    // Room, and room that takes all there is
    static inline const QString SPACE = QStringLiteral("space");
    static inline const QString SPRING = QStringLiteral("spring");

    explicit NativeToolbar(QWidget *window);
    ~NativeToolbar() override;

    void addButton(const Button &button, bool isProminent = false);
    // Several that belong together on one piece of glass. Switch: one of them is on
    void addGroup(const QString &id, const QString &name, const QList<Button> &buttons, bool isSwitch = false);
    void addMenu(const QString &id, const QString &name, const QString &symbol, QMenu *menu, bool isProminent = false);
    void addSlider(const QString &id, const QString &name);
    void addSearch(const QString &id, const QString &name);
    // Usual: what's in it until somebody chooses something else. "room", the button for the sidebar and "title" are always there
    void install(const QStringList &usual);
    bool isInstalled() const;

    void setShown(const QString &id, bool isShown);
    void setTitle(const QString &title, const QString &subtitle);
    void setEdge(double x);
    bool isVisible() const;
    void setVisible(bool isVisible);
    void customize();

    void setSlider(double value, bool isEnabled);       // 0 to 1
    QString searchText() const;
    void setSearchText(const QString &text);
    void setSearchHint(const QString &hint);
    void setSearchMenu(QMenu *menu);
    // For a window without one: its buttons stand as far from the corner as in the main window, and its name isn't written there
    static void makeRoom(QWidget *window);
    // Where the bar at the top is empty a click goes through to the page under it. At the places that are free the window is moved instead
    static void letMove(QWidget *window, const std::function<bool (const QPoint &)> &isFree);

    void focusSearch();
    bool isSearchFocused() const;
    void leaveSearch();             // the keyboard goes back to the page

signals:
    void sliderMoved(double value);
    void searchEdited(const QString &text);     // with every letter
    void searchEntered(const QString &text);    // with Return
    void visibilityChanged(bool isVisible);

private:
    struct Private;
    std::unique_ptr<Private> d;
};
