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

#include <QString>

class QAction;

// The words on menus, buttons and pages the way the system's own apps put them. The texts themselves stay the app's: here
// some get a plainer name, and what stands on a menu or a button is written like on every other menu and button
namespace Wording
{
    // Only for English: other languages have words of their own
    void setOn(bool isOn);
    bool isOn();

    // What to say in place of one of the app's texts. Null when it stays as it is
    QString of(const char *context, const char *source);

    // As it stands on menus, buttons and columns: "Copy the Name", "Turn Off"
    QString title(const QString &text);
    // The same for one of the app's own texts only: names that people gave stay as they are
    QString titleOfOurs(const QString &text);

    // Menus, buttons and the titles of dialogs, wherever they come up
    void install();
}
