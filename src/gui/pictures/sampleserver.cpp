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
    const qint64 STILL_AHEAD = 3 * 1024 * 1024;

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

    static const QRegularExpression first {u"^(GET|HEAD) /(\\w+)/(parts|clip)/(\\w+)/([\\w.]+)(?:\\?\\S*)? HTTP"_s};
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

    const int file = match.captured(5).toInt();
    const QList<Sample::File> files = sample->files();
    const auto iter = std::ranges::find(files, file, &Sample::File::index);
    if (iter == files.cend())
        return refuse("404 Not Found");

    static const QRegularExpression range {u"\\r\\nRange: *bytes=(\\d+)-(\\d*)"_s, QRegularExpression::CaseInsensitiveOption};
    const QRegularExpressionMatch part = range.match(text);
    const qint64 from = part.hasMatch() ? part.captured(1).toLongLong() : 0;
    const qint64 to = (part.hasMatch() && !part.captured(2).isEmpty()) ? std::min(part.captured(2).toLongLong(), (iter->size - 1)) : (iter->size - 1);
    if (from > to)
        return refuse("416 Range Not Satisfiable");
    socket->write(head((part.hasMatch() ? "206 Partial Content" : "200 OK"), "application/octet-stream", (to - from + 1)
        , (part.hasMatch() ? ("Content-Range: bytes " + QByteArray::number(from) + '-' + QByteArray::number(to) + '/' + QByteArray::number(iter->size) + "\r\n") : QByteArray())));
    if (onlyHead)
        socket->disconnectFromHost();
    else
        new PartsReader(sample, file, from, to, socket);
}

PartsReader::PartsReader(Sample *sample, const int file, const qint64 from, const qint64 to, QTcpSocket *socket)
    : QObject(socket)
    , m_sample {sample}
    , m_socket {socket}
    , m_file {file}
    , m_at {from}
    , m_end {to}
{
    sample->m_readers.append(this);
    connect(socket, &QIODevice::bytesWritten, this, &PartsReader::feed);
    connect(sample, &QObject::destroyed, socket, &QAbstractSocket::abort);
    attach();
}

void PartsReader::attach()
{
    if (m_sample && m_sample->m_torrent)
        connect(m_sample->m_torrent, &BitTorrent::SampleTorrent::pieceReady, this, &PartsReader::feed);
    feed();
}

PartsReader::~PartsReader()
{
    if (m_sample && m_sample->m_readers.removeOne(this))
        m_sample->updateWants();
}

qint64 PartsReader::fileStart() const
{
    return m_sample->m_info.fileOffset(m_file);
}

QList<int> PartsReader::needs() const
{
    if (!m_sample || (m_at > m_end))
        return {};
    const qint64 length = m_sample->m_info.pieceLength();
    const int now = static_cast<int>((fileStart() + m_at) / length);
    const int last = static_cast<int>((fileStart() + m_end) / length);
    // a still only needs a little, right there
    const qint64 ahead = (m_sample->m_work == Sample::Work::Clip) ? std::clamp<qint64>((READ_AHEAD / length), 1, 32)
        : std::clamp<qint64>((STILL_AHEAD / length), 0, 6);
    QList<int> pieces;
    for (int index = now; (index <= last) && (index <= (now + ahead)); ++index)
        pieces.append(index);
    return pieces;
}

void PartsReader::feed()
{
    if (!m_sample || !m_sample->m_torrent || (m_socket->state() != QAbstractSocket::ConnectedState))
        return;

    const qint64 length = m_sample->m_info.pieceLength();
    while ((m_at <= m_end) && (m_socket->bytesToWrite() < MOST_WAITING))
    {
        const qint64 place = fileStart() + m_at;
        const int index = static_cast<int>(place / length);
        const QByteArray data = m_sample->m_torrent->piece(index);
        if (data.isEmpty())
        {
            if (!m_sample->m_torrent->isComing(index))
                m_socket->disconnectFromHost();     // that's all there is
            break;
        }
        const qint64 from = place - (index * length);
        const qint64 count = std::min({(data.size() - from), (m_end - m_at + 1), CHUNK});
        if (count <= 0)
            break;
        m_socket->write(data.constData() + from, count);
        m_at += count;
    }
    m_sample->updateWants();
    if (m_at > m_end)
        m_socket->disconnectFromHost();
}
