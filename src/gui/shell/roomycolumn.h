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

#include <QObject>
#include <QPointer>
#include <QSet>
#include <QString>

class QEvent;
class QTimer;
class QTreeView;

// One column of a list gets what the others leave: a name nobody can read is no use while there's room beside it (Dio, Jan 1). On wish the
// others are as wide as what's in them. What somebody has pulled to a width of his own stays that way.
class RoomyColumn final : public QObject
{
    Q_DISABLE_COPY_MOVE(RoomyColumn)

public:
    enum Others
    {
        AsTheyAre,
        FitWhatsInThem
    };

    RoomyColumn(QTreeView *view, int column, int least, Others others, const QString &id);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void look();
    void fit();

    QPointer<QTreeView> m_view;
    const int m_column;
    const int m_least;
    const Others m_others;
    const QString m_key;
    QSet<int> m_own;        // pulled by hand
    QTimer *m_timer = nullptr;
    bool m_isFitting = false;
    int m_rows = 0;
};
