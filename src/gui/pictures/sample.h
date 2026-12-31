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
#include <memory>

#include <QByteArray>
#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QString>
#include <QTemporaryDir>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/sampletorrent.h"
#include "base/path.h"

class QProcess;
class QTimer;
class QUrl;

namespace BitTorrent
{
    class Torrent;
    class TorrentDescriptor;
}

class PartsReader;

// Dio: plays up to a minute of a video or a track before (or while) its torrent is downloaded, and takes stills from it.
// The torrent hands over just the parts that are needed, ffmpeg turns them into a clip that the Mac's and the iPhone's own
// players show. Nothing of it stays: it's all gone with this object.
class Sample final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Sample)

public:
    enum class State
    {
        Link,       // getting the torrent itself
        Info,       // asking the others what's in it
        Loading,
        Ready,      // enough is there to play
        Failed
    };

    struct File
    {
        int index = -1;
        QString name;
        qint64 size = 0;
        bool isVideo = false;
    };

    explicit Sample(QObject *parent = nullptr);
    ~Sample() override;

    static bool isPossible();       // ffmpeg is there
    static QString ffmpeg();
    static Sample *byKey(const QString &key);

    // One of these first. A result's link is a magnet link, or what its search plugin makes a torrent of
    void openResult(const QString &engine, const QString &link);
    void openTorrent(const BitTorrent::Torrent *torrent);

    void setForPhone(bool forPhone);        // smaller, for the way to a phone
    void play(int file = -1, double at = -1);  // -1: the main file, and a spot past the opening
    void makeStills(int count, const Path &folder, const QString &prefix);

    QString key() const;
    State state() const;
    QString message() const;
    QString torrentName() const;
    BitTorrent::InfoHash infoHash() const;
    QList<File> files() const;
    int file() const;
    bool hasVideo() const;
    QSize videoSize() const;
    double length() const;          // of the file, in seconds; 0 until it's known
    double at() const;              // where the clip starts
    double clipLength() const;
    int partsReady() const;
    int partsPlanned() const;
    QUrl address() const;           // for a player on this computer

    // A part of the clip, as soon as it's there; nothing when it won't come
    using Answer = std::function<void (const QByteArray &data, const QString &type)>;
    void clipFile(const QString &name, QObject *context, const Answer &answer);

signals:
    void changed();
    void stillReady(const Path &file, double at);
    void stillsDone(int count);

private:
    friend class PartsReader;

    enum class Work { None, Clip, Stills };

    struct Stream
    {
        int video = -1;
        int audio = -1;
        QSize size;
        double sar = 1;
        bool hdr = false;
        bool dolbyVisionOnly = false;   // no ordinary picture underneath it
        bool interlaced = false;
        double length = 0;
        bool known = false;
    };

    struct Waiting
    {
        QString name;
        QPointer<QObject> context;
        Answer answer;
        QElapsedTimer since;
    };

    void openDescriptor(const BitTorrent::TorrentDescriptor &descriptor);
    void useTorrent(BitTorrent::SampleTorrent *torrent);
    void readPaths(const BitTorrent::Torrent *torrent);
    void followDownload();
    void readContent();
    void startWork();
    void probe();
    void readProbe();
    void startClip();
    void startClipProcess(bool asItIs);
    struct Still
    {
        int index = 0;
        bool isLater = false;       // it was dark at the first spot
        bool isPlain = false;       // without the graphics chip
    };

    void startStills();
    void takeStill(const Still &still);
    void stopProcess();
    void tick();
    void fail(const QString &why);
    void setState(State state, const QString &message);
    void answerWaiting();
    bool readClipFile(const QString &name, QByteArray &data, QString &type) const;
    QByteArray playlist() const;
    QString input() const;
    void updateWants();

    QString m_key;
    State m_state = State::Link;
    QString m_message;
    bool m_forPhone = false;
    Work m_work = Work::None;

    QPointer<BitTorrent::SampleTorrent> m_torrent;
    BitTorrent::TorrentInfo m_info;
    BitTorrent::InfoHash m_infoHash;
    QString m_name;
    PathList m_paths;               // where the files are, for a torrent from the list
    QList<bool> m_complete;
    QList<File> m_files;
    QList<PartsReader *> m_readers;

    int m_wantedFile = -1;
    int m_file = -1;
    double m_wantedAt = -1;
    double m_at = 0;
    Stream m_stream;
    int m_planned = 0;
    int m_ready = 0;
    bool m_asItIs = false;

    int m_stillCount = 0;
    int m_stillNext = 0;
    int m_stillsMade = 0;
    bool m_stillPlain = false;
    QList<QProcess *> m_stillProcesses;
    int m_turn = 0;
    Path m_stillFolder;
    QString m_stillPrefix;

    QProcess *m_process = nullptr;
    QByteArray m_processOutput;
    std::unique_ptr<QTemporaryDir> m_folder;
    QTimer *m_timer = nullptr;
    QElapsedTimer m_quiet;          // since something last arrived
    qint64 m_received = -1;
    QList<Waiting> m_waiting;
};
