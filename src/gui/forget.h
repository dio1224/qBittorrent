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

#include "base/settingvalue.h"

class QWidget;

// Dio: everything that tells what was searched for or downloaded goes with one click: the searches with their results and pictures, the words that were typed
// in, the log, the folders that were picked, and where the search helper has been. Torrents, files, settings and feeds stay
class Forget final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Forget)

public:
    static Forget *instance();

    void ask(QWidget *parent);
    void all(bool isMediawrightToo);
    // It asks now and then, and is only told once
    bool takeForMediawright();

signals:
    void forgotten();

private:
    Forget();

    SettingValue<bool> m_storeMediawright;
};
