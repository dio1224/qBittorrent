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
#include "sampleserver.h"

#include <algorithm>

#include <QCoreApplication>
#include <QHostAddress>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>

#include "base/global.h"
#include "sample.h"

namespace
{
    const qint64 MOST_WAITING = 4 * 1024 * 1024;    // written, but not taken yet
    const qint64 CHUNK = 1024 * 1024;
    const qint64 READ_AHEAD = 12 * 1024 * 1024;
    // a still only needs a little, right there; what's sent and not used was loaded for nothing
    const qint64 STILL_WAITING = 48 * 1024;
    const qint64 STILL_CHUNK = 32 * 1024;
    const qint64 STILL_AHEAD = 224 * 1024;
    const qint64 STILL_FARTHEST = 2 * 1024 * 1024;

    QByteArray head(const QByteArray &status, const QByteArray &type, const qint64 length, const QByteArray &more = {})
    {
        return "HTTP/1.1 " + status + "\r\nContent-Type: " + type + "\r\nContent-Length: " + QByteArray::number(length)
            + "\r\nConnection: close\r\nAccept-Ranges: bytes\r\nCache-Control: no-store\r\n" + more + "\r\n";
    }
}

SampleServer *SampleServer::instance()
{
    static SampleServer *server = new SampleServer(qApp);
    return server;
}

SampleServer::SampleServer(QObject *parent)
    : QObject(parent)
    , m_server {new QTcpServer(this)}
{
    for (int i = 0; i < 4; ++i)
        m_key += QString::number(QRandomGenerator::system()->generate64(), 36);
    connect(m_server, &QTcpServer::newConnection, this, [this]
    {
        while (QTcpSocket *socket = m_server->nextPendingConnection())
        {
            connect(socket, &QAbstractSocket::disconnected, socket, &QObject::deleteLater);
            connect(socket, &QIODevice::readyRead, this, [this, socket] { read(socket); });
        }
    });
    m_server->listen(QHostAddress::LocalHost);
}

QString SampleServer::partsAddress(const Sample *sample, const int file) const
{
    return u"http://127.0.0.1:%1/%2/parts/%3/%4"_s.arg(QString::number(m_server->serverPort()), m_key, sample->key(), QString::number(file));
}

QString SampleServer::windowAddress(const Sample *sample, const int file, const qint64 head, const VideoIndex::Part &part) const
{
    return partsAddress(sample, file) + u"-%1-%2-%3"_s.arg(QString::number(head), QString::number(part.from), QString::number(part.to));
}

QString SampleServer::clipAddress(const Sample *sample) const
{
    return u"http://127.0.0.1:%1/%2/clip/%3/index.m3u8"_s.arg(QString::number(m_server->serverPort()), m_key, sample->key());
}

void SampleServer::read(QTcpSocket *socket)
{
    if (socket->property("answered").toBool())
    {
        socket->readAll();
        return;
    }

    const QByteArray asked = socket->property("asked").toByteArray() + socket->readAll();
    socket->setProperty("asked", asked);
    if (!asked.contains("\r\n\r\n"))
    {
        if (asked.size() > 16384)
            socket->abort();
        return;
    }
    socket->setProperty("answered", true);

    const auto refuse = [socket](const QByteArray &status)
    {
        socket->write(head(status, "text/plain", 0));
        socket->disconnectFromHost();
    };

    static const QRegularExpression first {u"^(GET|HEAD) /(\\w+)/(parts|clip)/(\\w+)/([\\w.-]+)(?:\\?\\S*)? HTTP"_s};
    const QString text = QString::fromLatin1(asked);
    const QRegularExpressionMatch match = first.match(text);
    if (!match.hasMatch() || (match.captured(2) != m_key))
        return refuse("404 Not Found");
    Sample *sample = Sample::byKey(match.captured(4));
    if (!sample)
        return refuse("404 Not Found");
    const bool onlyHead = (match.captured(1) == u"HEAD");

    if (match.captured(3) == u"clip")
    {
        sample->clipFile(match.captured(5), socket, [socket, onlyHead, text](const QByteArray &data, const QString &type)
        {
            if (type.isEmpty())
            {
                socket->write(head("404 Not Found", "text/plain", 0));
            }
            else
            {
                // Apple's player asks for parts of parts
                static const QRegularExpression range {u"\\r\\nRange: *bytes=(\\d+)-(\\d*)"_s, QRegularExpression::CaseInsensitiveOption};
                if (const QRegularExpressionMatch part = range.match(text); part.hasMatch() && (part.captured(1).toLongLong() < data.size()))
                {
                    const qint64 from = part.captured(1).toLongLong();
                    const qint64 to = part.captured(2).isEmpty() ? (data.size() - 1) : std::min<qint64>(part.captured(2).toLongLong(), (data.size() - 1));
                    socket->write(head("206 Partial Content", type.toLatin1(), (to - from + 1), "Content-Range: bytes " + QByteArray::number(from)
                            + '-' + QByteArray::number(to) + '/' + QByteArray::number(data.size()) + "\r\n"));
                    if (!onlyHead)
                        socket->write(data.mid(from, (to - from + 1)));
                }
                else
                {
                    socket->write(head("200 OK", type.toLatin1(), data.size()));
                    if (!onlyHead)
                        socket->write(data);
                }
            }
            socket->disconnectFromHost();
        });
        return;
    }

    const QStringList wanted = match.captured(5).split(u'-');
    const int file = wanted.first().toInt();
    const Sample::File *found = sample->fileOf(file);
    if (!found)
        return refuse("404 Not Found");
    qint64 size = 0;
    for (const VideoIndex::Part &part : asConst(found->parts))
        size += part.to - part.from;

    if (sample->m_work == Sample::Work::Stills)
        socket->setSocketOption(QAbstractSocket::SendBufferSizeSocketOption, 65536);

    if (wanted.size() == 4)
    {
        const qint64 begin = std::clamp<qint64>(wanted[1].toLongLong(), 0, size);
        const VideoIndex::Part window {.from = std::clamp<qint64>(wanted[2].toLongLong(), 0, size), .to = std::clamp<qint64>(wanted[3].toLongLong(), 0, size)};
        if (window.from >= window.to)
            return refuse("404 Not Found");
        // no "Accept-Ranges": it only goes forward
        socket->write("HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nConnection: close\r\nCache-Control: no-store\r\n\r\n");
        if (onlyHead)
            socket->disconnectFromHost();
        else
            new PartsReader(sample, file, {{.from = 0, .to = begin}, window}, socket);
        return;
    }

    static const QRegularExpression range {u"\\r\\nRange: *bytes=(\\d+)-(\\d*)"_s, QRegularExpression::CaseInsensitiveOption};
    const QRegularExpressionMatch part = range.match(text);
    const qint64 from = part.hasMatch() ? part.captured(1).toLongLong() : 0;
    const qint64 to = (part.hasMatch() && !part.captured(2).isEmpty()) ? std::min(part.captured(2).toLongLong(), (size - 1)) : (size - 1);
    if (from > to)
        return refuse("416 Range Not Satisfiable");
    socket->write(head((part.hasMatch() ? "206 Partial Content" : "200 OK"), "application/octet-stream", (to - from + 1)
        , (part.hasMatch() ? ("Content-Range: bytes " + QByteArray::number(from) + '-' + QByteArray::number(to) + '/' + QByteArray::number(size) + "\r\n") : QByteArray())));
    if (onlyHead)
        socket->disconnectFromHost();
    else
        new PartsReader(sample, file, {{.from = from, .to = (to + 1)}}, socket);
}

PartsReader::PartsReader(Sample *sample, const int file, const QList<VideoIndex::Part> &parts, QTcpSocket *socket)
    : QObject(socket)
    , m_sample {sample}
    , m_socket {socket}
    , m_file {file}
    , m_parts {parts}
{
    sample->m_readers.append(this);
    connect(socket, &QIODevice::bytesWritten, this, &PartsReader::feed);
    connect(sample, &QObject::destroyed, socket, &QAbstractSocket::abort);
    attach();
}

void PartsReader::attach()
{
    if (m_sample && m_sample->m_torrent)
        connect(m_sample->m_torrent, &BitTorrent::SampleTorrent::arrived, this, &PartsReader::feed);
    feed();
}

PartsReader::~PartsReader()
{
    if (m_sample && m_sample->m_readers.removeOne(this))
        m_sample->wantSoon();
}

QList<VideoIndex::Part> PartsReader::needs() const
{
    if (!m_sample)
        return {};
    // the longer it goes on reading, the more it will still want
    qint64 left = (m_sample->m_work == Sample::Work::Clip) ? READ_AHEAD : std::clamp((m_sent / 2), STILL_AHEAD, STILL_FARTHEST);
    QList<VideoIndex::Part> places;
    for (const VideoIndex::Part &part : m_parts)
    {
        if (left <= 0)
            break;
        qint64 to = std::min(part.to, (part.from + left));
        // a clip from a stretch that's on the disk: nothing beyond that is loaded ahead of time
        if ((m_sample->m_work == Sample::Work::Clip) && (part.from < m_sample->m_until))
            to = std::min(to, m_sample->m_until);
        places += m_sample->neededFor(m_file, part.from, to);
        left -= to - part.from;
    }
    return places;
}

void PartsReader::feed()
{
    if (!m_sample || !m_sample->m_torrent || (m_socket->state() != QAbstractSocket::ConnectedState))
        return;

    const bool isStill = (m_sample->m_work == Sample::Work::Stills);
    while (!m_parts.isEmpty() && (m_socket->bytesToWrite() < (isStill ? STILL_WAITING : MOST_WAITING)))
    {
        VideoIndex::Part &part = m_parts.first();
        if (part.from >= part.to)
        {
            m_parts.removeFirst();
            continue;
        }
        const QByteArray data = m_sample->shownAt(m_file, part.from, std::min((isStill ? STILL_CHUNK : CHUNK), (part.to - part.from)));
        if (data.isEmpty())
        {
            if (!m_sample->isComing(m_file, part.from))
                m_socket->disconnectFromHost();     // that's all there is
            break;
        }
        m_socket->write(data);
        part.from += data.size();
        m_sent += data.size();
    }
    m_sample->wantSoon();
    if (m_parts.isEmpty())
        m_socket->disconnectFromHost();
}
