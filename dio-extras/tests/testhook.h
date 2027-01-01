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

#include <QElapsedTimer>
#include <QObject>
#include <QString>

class QJsonObject;
class QWidget;

// Dio: only in test builds (cmake -DDIO_TEST_HOOK=ON). A script works the window of a test copy with it and takes pictures
// of that window: it puts a list of steps in $SHAREWRIGHT_TEST_DIR/in.json and reads what came of them in out.json.
class TestHook final : public QObject
{
public:
    explicit TestHook(QObject *parent = nullptr);

private:
    void look();
    static void hide();
    QJsonObject perform(const QJsonObject &step);
    QWidget *find(const QJsonObject &step) const;

    QString m_folder;
    bool m_isBusy = false;
    QElapsedTimer m_since;      // the step that's being done
};
