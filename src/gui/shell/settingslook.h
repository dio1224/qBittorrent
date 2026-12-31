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

#include <QColor>
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

class QDialog;
class QDialogButtonBox;
class QIcon;
class QLabel;
class QLineEdit;
class QListWidget;
class QStackedWidget;
class Sidebar;

// The settings the way the system shows its own: the pages in a list on the left with a field to search in all of them, and the page
// that's chosen on the right. The pages and what's on them stay as they are
class SettingsLook final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SettingsLook)

public:
    struct Sign
    {
        QString symbol;
        QColor color;
    };

    // The list is still what says which page it is; it's only out of sight
    SettingsLook(QDialog *dialog, QListWidget *list, QStackedWidget *pages, QDialogButtonBox *buttons, const QList<Sign> &signs);

private:
    bool eventFilter(QObject *watched, QEvent *event) override;

    struct Spot
    {
        int page = 0;
        QPointer<QWidget> widget;
        int row = -1;               // in a table
        QString text;
    };

    void collect();
    void update();
    void activate(const QString &id);
    void show(const Spot &spot);

    QDialog *m_dialog = nullptr;
    QListWidget *m_list = nullptr;
    QStackedWidget *m_pages = nullptr;
    QList<QIcon> m_icons;
    Sidebar *m_sidebar = nullptr;
    QLineEdit *m_field = nullptr;
    QLabel *m_title = nullptr;
    QList<Spot> m_spots;
    QHash<QString, Spot> m_found;
};
