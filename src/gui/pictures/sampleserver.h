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

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>

class QTcpServer;
class QTcpSocket;

class Sample;

// Dio: hands the parts of a torrent to ffmpeg as they arrive, and finished clips to the player. Only this computer can
// reach it, and only with the key that is part of every address.
class SampleServer final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SampleServer)

public:
    static SampleServer *instance();

    QString partsAddress(const Sample *sample, int file) const;
    QString clipAddress(const Sample *sample) const;

private:
    explicit SampleServer(QObject *parent);

    void read(QTcpSocket *socket);

    QTcpServer *m_server = nullptr;
    QString m_key;
};

// One open connection of ffmpeg: a file from some place on, waiting where parts are missing
class PartsReader final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(PartsReader)

public:
    PartsReader(Sample *sample, int file, qint64 from, qint64 to, QTcpSocket *socket);
    ~PartsReader() override;

    QList<int> needs() const;
    void attach();      // to the torrent the sample has now

private:
    void feed();
    qint64 fileStart() const;

    QPointer<Sample> m_sample;
    QTcpSocket *m_socket = nullptr;
    int m_file = -1;
    qint64 m_at = 0;
    qint64 m_end = 0;
};
