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
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QSize>
#include <QString>
#include <QTemporaryDir>

#include "base/bittorrent/infohash.h"
#include "base/bittorrent/sampletorrent.h"
#include "base/path.h"
#include "videoindex.h"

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
// The torrent hands over just the bytes that are needed, ffmpeg turns them into a clip that the Mac's and the iPhone's own
// players show, or into pictures. A video inside a zip or a RAR is read right there. Nothing of it stays: it's all gone with
// this object.
class Sample final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Sample)

public:
    using Part = VideoIndex::Part;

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
        QList<Part> parts = {};     // where it is in the torrent: in one place, or in many when it's in an archive
        bool isPacked = false;      // compressed: "parts" is what to unpack
    };

    explicit Sample(QObject *parent = nullptr);
    ~Sample() override;

    static bool isPossible();       // ffmpeg is there
    static QString ffmpeg();
    static QString ffprobe();
    static Sample *byKey(const QString &key);

    // One of these first. A result's link is a magnet link, or what its search plugin makes a torrent of
    void openResult(const QString &engine, const QString &link);
    void openTorrent(const BitTorrent::Torrent *torrent);

    void setForPhone(bool forPhone);        // smaller, for the way to a phone
    void play(int file = -1, double at = -1);  // -1: the main file, and a spot past the opening
    // From different places of the main video, or of a few of them when there are many
    // Shift: 0 to 1, for other places than the last time
    void makeStills(int count, const Path &folder, const QString &prefix, double shift = 0);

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
    qint64 received() const;        // bytes, so far
    int stillsMade() const;
    int sources() const;            // the ones it's connected to
    bool isElsewhere() const;       // it failed because the torrent is open somewhere else, which passes
    QString account() const;        // for tests

    // A part of the clip, as soon as it's there; nothing when it won't come
    using Answer = std::function<void (const QByteArray &data, const QString &type)>;
    void clipFile(const QString &name, QObject *context, const Answer &answer);

signals:
    void changed();
    void stillReady(const Path &file, double at);
    void stillsDone(int count);

private:
    friend class PartsReader;
    friend class SampleServer;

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

    // Something that goes on when these bytes are there
    struct Look
    {
        QList<Part> needs;              // in the torrent
        std::function<void ()> again;
    };

    struct Archive
    {
        QString name;
        bool isZip = false;
        QList<Part> parts;              // its volumes, in order
        qint64 size = 0;
    };

    struct Still
    {
        int number = 0;
        double spot = 0;                // of the video, 0 to 1
        int picture = -1;               // of a film that knows where its pictures are
        bool isLater = false;           // it was dark at the first spot
        bool isPlain = false;           // without the graphics chip
    };

    // Stills from one video
    struct Take
    {
        int file = -1;
        Stream stream;
        VideoIndex::Film film;
        QSet<int> used;                 // pictures of it
        bool isOdd = false;             // it said where they are, but they aren't there
        QList<Still> plan;
        QList<Still> stills;            // still to be made
        QProcess *probe = nullptr;
        int running = 0;                // or on their way
        int made = 0;
        bool isOver = false;            // nothing can be had from it
        bool isPlain = false;
    };

    // Its picture is there, but not yet what kind of film it is
    struct WaitingStill
    {
        int take = 0;
        Still still;
        QByteArray data;
    };

    // One of a season that's being downloaded, as long as it isn't known which one a clip comes from
    struct Candidate
    {
        int file = -1;
        double share = 0;               // of it, in one piece
        VideoIndex::Film film;
        bool isDone = false;
        double most = 0;                // seconds that can be played without loading anything
    };

    void openDescriptor(const BitTorrent::TorrentDescriptor &descriptor);
    void useTorrent(BitTorrent::SampleTorrent *torrent);
    void readPaths(const BitTorrent::Torrent *torrent);
    void followDownload();
    void readContent();
    void openArchives(const QList<Archive> &archives);
    void readArchive(const Archive &archive);
    void haveContent();
    void startWork();
    void probe();
    Stream readProbe(const QByteArray &output) const;
    void openFile(int file);
    void startClip();

    // a clip from what's there already of a torrent from the list
    bool isPartly(int file) const;      // some of this one is there
    QList<Part> partsHere(int file, const QList<BitTorrent::SampleTorrent::Part> &onDisk) const;
    QList<VideoIndex::Stretch> stretchesOf(int file, VideoIndex::Film &film, const QList<BitTorrent::SampleTorrent::Part> &onDisk, QList<Part> &needs) const;
    void pickFile();
    bool findHere(double wish, bool isAsked);       // false while something for it is still missing
    void startClipProcess(bool asItIs);
    QStringList howMuchToRead() const;

    // stills
    void planStills();
    void openTake(int number);
    void probeTake(int number, const QByteArray &data = {});
    void startStills();
    void loadStill(int number, const Still &still);
    void openOtherwise(int number);
    void takeStill(int number, const Still &still, const QByteArray &data = {});
    void unpackStills(int number);

    // the bytes
    void lookAt(int file, const std::function<void ()> &then);
    void waitFor(const QList<Part> &needs, const std::function<void ()> &again);
    void takeArrived();
    const File *fileOf(int index) const;
    static QList<Part> placesOf(const QList<Part> &parts, qint64 from, qint64 to);
    QByteArray readParts(const QList<Part> &parts, qint64 from, qint64 most) const;
    QByteArray shownAt(int file, qint64 from, qint64 most) const;
    QList<Part> neededFor(int file, qint64 from, qint64 to) const;
    bool isComing(int file, qint64 from) const;
    void wantSoon();
    void updateWants();

    void stopProcess();
    void tick();
    void fail(const QString &why);
    void setState(State state, const QString &message);
    void answerWaiting();
    bool readClipFile(const QString &name, QByteArray &data, QString &type) const;
    QByteArray playlist() const;
    QString input(int file) const;
    QStringList readOptions(int file, const Still *still = nullptr, bool isProbe = false) const;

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
    bool m_isRead = false;          // it's known what's in it
    bool m_isElsewhere = false;
    int m_archivesLeft = 0;
    QString m_archiveTrouble;
    QList<PartsReader *> m_readers;
    QList<Look> m_looks;
    QHash<int, VideoIndex::Look> m_layouts;     // of the videos that were looked at
    QSet<int> m_indexing;           // of those, the ones whose index is needed now
    bool m_isWantDue = false;

    int m_wantedFile = -1;
    int m_file = -1;
    double m_wantedAt = -1;
    double m_at = 0;
    double m_most = 60;             // seconds of a clip from there
    QList<Candidate> m_candidates;
    int m_pick = 0;
    VideoIndex::Film m_film;        // the one a clip is taken from, when only some of it is there
    int m_filmOf = -1;
    qint64 m_until = -1;            // in the file: up to here nothing has to be loaded for the clip
    bool m_isLight = false;         // its beginning has to be loaded, so no more of that than it takes
    Stream m_stream;
    int m_planned = 0;
    int m_ready = 0;
    bool m_asItIs = false;

    int m_stillCount = 0;
    double m_stillShift = 0;
    int m_stillsMade = 0;
    bool m_isLastRound = false;
    QList<Take> m_takes;
    QList<WaitingStill> m_waitingStills;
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
    int m_sources = 0;
    QList<Waiting> m_waiting;
};
