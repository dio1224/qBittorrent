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

#include "vpnline.h"

#include <chrono>

#include <QFile>
#include <QHostAddress>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QTimer>
#include <QUdpSocket>
#include <QtEndian>

#include "base/global.h"
#include "base/logger.h"

using namespace std::chrono_literals;

namespace
{
    const int ASK_PORT = 5351;              // of the VPN's own end
    const int HELD_FOR = 60;                // seconds Proton keeps a port for
    const std::chrono::seconds ASK_AGAIN = 45s;
    const std::chrono::seconds ASK_AFTER_SILENCE = 4s;
    const int GIVE_UP = 5;                  // answers that didn't come

    // The test copy has a VPN when a file says so: "lo0 127.0.0.1 48123". Or it takes the real one, with a port of its own beside the app that's in use: "real 48123"
    bool isTest()
    {
        return qEnvironmentVariableIsSet("SHAREWRIGHT_TEST_DIR");
    }

    QStringList testLine()
    {
        QFile file {qEnvironmentVariable("SHAREWRIGHT_TEST_DIR") + u"/vpn.txt"_s};
        return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()).split(u' ', Qt::SkipEmptyParts) : QStringList();
    }
}

Net::VpnLine *Net::VpnLine::m_instance = nullptr;

Net::VpnLine::VpnLine(QObject *parent)
    : QObject(parent)
    , m_isWanted {u"BitTorrent/Session/OnlyThroughVPN"_s, !isTest()}
    , m_lastPort {u"BitTorrent/Session/VPNPort"_s}
    , m_lastAddress {u"BitTorrent/Session/VPNAddress"_s}
    , m_lookTimer {new QTimer(this)}
    , m_askTimer {new QTimer(this)}
{
    Q_ASSERT(!m_instance);
    m_instance = this;

    m_lookTimer->setInterval(3s);
    m_askTimer->setSingleShot(true);
    connect(m_lookTimer, &QTimer::timeout, this, &VpnLine::look);
    connect(m_askTimer, &QTimer::timeout, this, &VpnLine::ask);
    look();
    m_lookTimer->start();
}

Net::VpnLine::~VpnLine()
{
    m_instance = nullptr;
}

Net::VpnLine *Net::VpnLine::instance()
{
    return m_instance;
}

bool Net::VpnLine::isWanted() const
{
    return m_isWanted;
}

void Net::VpnLine::setWanted(const bool isWanted)
{
    if (isWanted == m_isWanted)
        return;
    m_isWanted = isWanted;
    look();
    emit changed(true);
}

const Net::VpnLine::Line &Net::VpnLine::line() const
{
    return m_line;
}

bool Net::VpnLine::isWaiting() const
{
    return isWanted() && !m_line.isThere();
}

QString Net::VpnLine::name() const
{
    return m_line.isProton ? u"Proton VPN"_s : tr("the VPN");
}

// A tunnel that is up and has an address of its own. macOS has several without one for itself, and Tailscale's only leads to your own devices
Net::VpnLine::Line Net::VpnLine::found()
{
    if (isTest())
    {
        const QStringList parts = testLine();
        if (parts.isEmpty() || ((parts[0] != u"real") && (parts.size() < 2)))
            return {};
        if (parts[0] != u"real")
            return {.device = parts[0].trimmed(), .address = parts[1].trimmed(), .isProton = true, .port = ((parts.size() > 2) ? parts[2].toInt() : 0)};
    }

    static const QStringList kinds {u"utun"_s, u"ipsec"_s, u"ppp"_s, u"tun"_s, u"wg"_s};
    Line best;
    for (const QNetworkInterface &device : asConst(QNetworkInterface::allInterfaces()))
    {
        const QString name = device.name();
        if (!device.flags().testFlags(QNetworkInterface::IsUp | QNetworkInterface::IsRunning)
            || std::ranges::none_of(kinds, [&name](const QString &kind) { return name.startsWith(kind); }))
        {
            continue;
        }
        for (const QNetworkAddressEntry &entry : asConst(device.addressEntries()))
        {
            const QHostAddress address = entry.ip();
            if ((address.protocol() != QAbstractSocket::IPv4Protocol) || address.isLoopback() || address.isLinkLocal()
                || address.isInSubnet(QHostAddress(u"100.64.0.0"_s), 10))
            {
                continue;
            }
            const bool isProton = address.isInSubnet(QHostAddress(u"10.2.0.0"_s), 16);
            if (!best.isThere() || (isProton && !best.isProton))
                best = {.device = name, .address = address.toString(), .isProton = isProton};
        }
    }
    return best;
}

void Net::VpnLine::look()
{
    Line now = isWanted() ? found() : Line();
    if ((now.device == m_line.device) && (now.address == m_line.address))
        return;

    // after a restart of the app the port is still the same one
    if (now.isThere() && (now.port == 0) && (now.address == m_lastAddress) && !m_line.isThere())
        now.port = m_lastPort;
    m_line = now;
    m_unanswered = 0;
    if (m_line.isThere())
    {
        LogMsg(tr("Torrents go through %1 (%2)").arg(name(), m_line.device));
        m_askTimer->start(0ms);
    }
    else
    {
        m_askTimer->stop();
        if (isWanted())
            LogMsg(tr("There's no VPN. Torrents wait for it"), Log::WARNING);
    }
    emit changed(true);
}

void Net::VpnLine::ask()
{
    if (!m_line.isThere() || (isTest() && ((testLine().value(0) != u"real") || (testLine().size() > 1))))
        return;

    if (!m_socket || (m_socket->localAddress() != QHostAddress(m_line.address)))
    {
        delete m_socket;
        m_socket = new QUdpSocket(this);
        connect(m_socket, &QUdpSocket::readyRead, this, &VpnLine::read);
        m_socket->bind(QHostAddress(m_line.address));
    }

    if (++m_unanswered > GIVE_UP)
        setPort(0);
    // The router's language for this, NAT-PMP: version 0, what for, two empty bytes, the port here, the one wanted there (0: any), and for how long
    const QHostAddress other {m_line.address.section(u'.', 0, 2) + u".1"_s};
    for (const quint8 what : {quint8 {1}, quint8 {2}})      // UDP, TCP
    {
        QByteArray question(12, '\0');
        question[1] = static_cast<char>(what);
        qToBigEndian<quint16>(1, question.data() + 4);
        qToBigEndian<quint32>(HELD_FOR, question.data() + 8);
        m_socket->writeDatagram(question, other, ASK_PORT);
    }
    m_askTimer->start((m_unanswered > GIVE_UP) ? ASK_AGAIN : ASK_AFTER_SILENCE);
}

void Net::VpnLine::read()
{
    while (m_socket->hasPendingDatagrams())
    {
        const QByteArray answer = m_socket->receiveDatagram().data();
        if ((answer.size() < 16) || (answer[0] != 0) || (static_cast<quint8>(answer[1]) < 129))
            continue;
        const auto result = qFromBigEndian<quint16>(answer.constData() + 2);
        const auto port = qFromBigEndian<quint16>(answer.constData() + 10);
        m_unanswered = 0;
        m_askTimer->start(ASK_AGAIN);
        setPort((result == 0) ? port : 0);
    }
}

void Net::VpnLine::setPort(const int port)
{
    if (port == m_line.port)
        return;
    m_line.port = port;
    if (port > 0)
    {
        m_lastPort = port;
        m_lastAddress = m_line.address;
        LogMsg(tr("%1 gave port %2, so others can reach this Mac through it").arg(name(), QString::number(port)));
    }
    emit changed(false);
}
