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

#include <QDateTime>
#include <QObject>

#include "base/settingvalue.h"

class QTimer;
class QUdpSocket;

// Dio: torrents only go through the VPN. A torrent app opens a line of its own on every network there is, so they went around it even while it was on
// (Jan 1, 2027: 20 GB in an evening). The VPN's tunnel is found by itself, also when it comes back under another name, and while there's none torrents wait.
// Proton hands out a port at which others can reach this Mac, and wants to be asked for it again every minute.
namespace Net
{
    class VpnLine final : public QObject
    {
        Q_OBJECT
        Q_DISABLE_COPY_MOVE(VpnLine)

    public:
        struct Line
        {
            QString device;         // "utun6"
            QString address;        // "10.2.0.2"
            bool isProton = false;
            int port = 0;           // where others can reach us, if there is one

            bool isThere() const { return !address.isEmpty(); }
        };

        explicit VpnLine(QObject *parent = nullptr);
        ~VpnLine() override;

        static VpnLine *instance();

        bool isWanted() const;
        void setWanted(bool isWanted);
        const Line &line() const;
        bool isWaiting() const;     // torrents are, because there's no VPN
        QString name() const;       // "Proton VPN"

    signals:
        void changed(bool isOther);     // isOther: another tunnel, or none any more, and not only another port

    private:
        static Line found();
        void look();
        void ask();
        void read();
        void setPort(int port);

        static VpnLine *m_instance;

        CachedSettingValue<bool> m_isWanted;
        CachedSettingValue<int> m_lastPort;
        CachedSettingValue<QString> m_lastAddress;
        Line m_line;
        QTimer *m_lookTimer = nullptr;
        QTimer *m_askTimer = nullptr;
        QUdpSocket *m_socket = nullptr;
        int m_unanswered = 0;
    };
}
