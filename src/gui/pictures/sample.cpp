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
#include "sample.h"

#include <algorithm>
#include <cmath>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTimer>
#include <QUrl>

#include "base/bittorrent/downloadpriority.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/bittorrent/torrentdescriptor.h"
#include "base/global.h"
#include "base/logger.h"
#include "base/search/searchdownloadhandler.h"
#include "base/search/searchpluginmanager.h"
#include "base/utils/compare.h"
#include "base/utils/fs.h"
#include "base/utils/misc.h"
#include "sampleserver.h"

using namespace std::chrono_literals;

namespace
{
    const double LONGEST = 60;          // seconds of a clip
    const double PART = 2;              // seconds of one part of it
    const qint64 PATIENCE = 75 * 1000;  // without anything arriving
    const qint64 LONGEST_WAIT = 50 * 1000;  // for one part of a clip
    const int MOST_STILLS = 3;          // at the same time

    QHash<QString, Sample *> &samples()
    {
        static QHash<QString, Sample *> all;
        return all;
    }

    // ffmpeg may come with the app, or be installed
    QString program(const QString &name)
    {
        static QHash<QString, QString> found;
        if (const auto iter = found.constFind(name); iter != found.cend())
            return *iter;
        const QString own = QCoreApplication::applicationDirPath();
        const QStringList folders {QString(own + u"/../Helpers"), QString(own + u"/../Resources"), own, u"/opt/homebrew/bin"_s, u"/usr/local/bin"_s, u"/usr/bin"_s};
        for (const QString &folder : folders)
        {
            if (const QFileInfo file {folder + u'/' + name}; file.isFile() && file.isExecutable())
                return found[name] = file.absoluteFilePath();
        }
        return {};
    }

    double number(const QJsonValue &value)
    {
        return value.isString() ? value.toString().toDouble() : value.toDouble();
    }

    // "1/1", "16:15"
    double ratio(const QString &text)
    {
        const qsizetype middle = text.contains(u':') ? text.indexOf(u':') : text.indexOf(u'/');
        const double over = text.left(middle).toDouble();
        const double under = text.mid(middle + 1).toDouble();
        return ((middle > 0) && (over > 0) && (under > 0)) ? (over / under) : 1;
    }

    bool isExtra(const QString &path)
    {
        static const QRegularExpression pattern {u"(^|[ ._/\\-\\[(])(sample|trailer|extras?|featurettes?|behind the scenes|deleted scenes?)([ ._/\\-\\])]|$)"_s
            , QRegularExpression::CaseInsensitiveOption};
        return pattern.match(path).hasMatch();
    }

    bool isDark(const Path &file)
    {
        QImage image {file.data()};
        if (image.isNull())
            return true;
        image = image.scaled(16, 9).convertToFormat(QImage::Format_Grayscale8);
        int sum = 0;
        for (int y = 0; y < image.height(); ++y)
        {
            for (int x = 0; x < image.width(); ++x)
                sum += qGray(image.pixel(x, y));
        }
        return (sum / (image.width() * image.height())) < 14;
    }
}

bool Sample::isPossible()
{
    return !program(u"ffmpeg"_s).isEmpty() && !program(u"ffprobe"_s).isEmpty();
}

QString Sample::ffmpeg()
{
    return program(u"ffmpeg"_s);
}

Sample *Sample::byKey(const QString &key)
{
    return samples().value(key);
}

Sample::Sample(QObject *parent)
    : QObject(parent)
    , m_key {QString::number(QRandomGenerator::system()->generate64(), 36) + QString::number(QRandomGenerator::system()->generate64(), 36)}
    , m_timer {new QTimer(this)}
{
    samples().insert(m_key, this);
    m_message = tr("Getting the torrent...");
    connect(m_timer, &QTimer::timeout, this, &Sample::tick);
    m_timer->start(300ms);
    m_quiet.start();
}

Sample::~Sample()
{
    samples().remove(m_key);
    stopProcess();
    for (const Waiting &waiting : asConst(m_waiting))
    {
        if (waiting.context)
            waiting.answer({}, {});
    }
    m_readers.clear();
    delete m_torrent.data();
}

QString Sample::key() const { return m_key; }
Sample::State Sample::state() const { return m_state; }
QString Sample::message() const { return m_message; }
QString Sample::torrentName() const { return m_name; }
BitTorrent::InfoHash Sample::infoHash() const { return m_infoHash; }
QList<Sample::File> Sample::files() const { return m_files; }
int Sample::file() const { return m_file; }
bool Sample::hasVideo() const { return m_stream.video >= 0; }
QSize Sample::videoSize() const { return m_stream.size; }
double Sample::length() const { return m_stream.length; }
double Sample::at() const { return m_at; }
double Sample::clipLength() const { return (m_stream.length > 0) ? std::min(LONGEST, (m_stream.length - m_at)) : LONGEST; }
int Sample::partsReady() const { return m_ready; }
int Sample::partsPlanned() const { return m_planned; }
QUrl Sample::address() const { return QUrl(SampleServer::instance()->clipAddress(this)); }
void Sample::setForPhone(const bool forPhone) { m_forPhone = forPhone; }

void Sample::setState(const State state, const QString &message)
{
    if ((m_state == state) && (m_message == message))
        return;
    m_state = state;
    m_message = message;
    emit changed();
}

void Sample::fail(const QString &why)
{
    if (m_state == State::Failed)
        return;
    stopProcess();
    const bool wasStills = (m_work == Work::Stills);
    m_work = Work::None;
    setState(State::Failed, why);
    answerWaiting();
    if (wasStills)
        emit stillsDone(m_stillsMade);
}

// ---- Getting to the torrent

void Sample::openResult(const QString &engine, const QString &link)
{
    const auto use = [this](const QString &source)
    {
        const auto descriptor = Path(source).exists() ? BitTorrent::TorrentDescriptor::loadFromFile(Path(source)) : BitTorrent::TorrentDescriptor::parse(source);
        if (descriptor)
            openDescriptor(descriptor.value());
        else
            fail(tr("That site didn't hand over the torrent"));
    };

    if (link.startsWith(u"magnet:", Qt::CaseInsensitive))
        return use(link);

    SearchDownloadHandler *handler = SearchPluginManager::instance()->downloadTorrent(engine, link);
    connect(handler, &SearchDownloadHandler::downloadFinished, this, [this, use](const QString &source, [[maybe_unused]] const QString &error)
    {
        if (source.isEmpty())
            fail(tr("That site didn't hand over the torrent"));
        else
            use(source);
        // a torrent file that was saved for this isn't needed any more
        if (const Path file {source}; !source.startsWith(u"magnet:", Qt::CaseInsensitive) && file.exists() && source.startsWith(QDir::tempPath()))
            Utils::Fs::removeFile(file);
    });
    connect(handler, &SearchDownloadHandler::downloadFinished, handler, &QObject::deleteLater);
}

void Sample::openDescriptor(const BitTorrent::TorrentDescriptor &descriptor)
{
    auto *session = BitTorrent::Session::instance();
    m_infoHash = descriptor.infoHash();
    m_name = descriptor.name();
    if (const BitTorrent::Torrent *torrent = session->findTorrent(m_infoHash))
        return openTorrent(torrent);
    if (session->isPaused())
        return fail(tr("All torrents are paused, so nothing can be loaded. Resume them first"));

    BitTorrent::SampleTorrent *torrent = session->openSample(descriptor);
    if (!torrent)
        return fail(tr("This torrent is being opened somewhere else right now. Try again in a moment"));
    useTorrent(torrent);
}

void Sample::openTorrent(const BitTorrent::Torrent *torrent)
{
    m_infoHash = torrent->infoHash();
    m_name = torrent->name();
    readPaths(torrent);
    useTorrent(BitTorrent::Session::instance()->openSample(torrent));
}

void Sample::readPaths(const BitTorrent::Torrent *torrent)
{
    m_paths.clear();
    m_complete.clear();
    if (!torrent->hasMetadata())
        return;
    const QList<qreal> progress = torrent->filesProgress();
    const QList<BitTorrent::DownloadPriority> priorities = torrent->filePriorities();
    for (int i = 0; i < torrent->filesCount(); ++i)
    {
        const bool isWanted = (priorities.value(i) != BitTorrent::DownloadPriority::Ignored);
        m_paths.append(isWanted ? (torrent->actualStorageLocation() / torrent->actualFilePath(i)) : Path());
        m_complete.append(isWanted && (progress.value(i) >= 1));
    }
}

// Somebody liked the sample and downloads it now: go on with that torrent, without a break in what's playing
void Sample::followDownload()
{
    m_torrent = nullptr;
    m_quiet.start();
    auto *session = BitTorrent::Session::instance();
    const auto attach = [this, session](const BitTorrent::Torrent *torrent)
    {
        if (m_torrent || (torrent->infoHash() != m_infoHash) || !torrent->hasMetadata())
            return;
        disconnect(session, nullptr, this, nullptr);
        readPaths(torrent);
        useTorrent(session->openSample(torrent));
        for (PartsReader *reader : asConst(m_readers))
            reader->attach();
    };
    connect(session, &BitTorrent::Session::torrentAdded, this, attach);
    connect(session, &BitTorrent::Session::torrentMetadataReceived, this, attach);
}

void Sample::useTorrent(BitTorrent::SampleTorrent *torrent)
{
    m_torrent = torrent;
    connect(torrent, &BitTorrent::SampleTorrent::failed, this, &Sample::fail);
    connect(torrent, &BitTorrent::SampleTorrent::replaced, this, &Sample::followDownload);
    connect(torrent, &BitTorrent::SampleTorrent::metadataReceived, this, &Sample::readContent);
    m_quiet.start();
    if (torrent->hasMetadata())
        readContent();
    else
        setState(State::Info, tr("Asking who shares it what's inside..."));
}

void Sample::readContent()
{
    if (!m_torrent || !m_files.isEmpty())
        return;

    m_info = m_torrent->info();
    if (!m_info.isValid())
        return;
    if (m_name.isEmpty())
        m_name = m_info.name();

    for (int i = 0; i < m_info.filesCount(); ++i)
    {
        const Path path = m_info.filePath(i);
        if ((!m_paths.isEmpty() && m_paths.value(i).isEmpty()) || (m_info.fileSize(i) < 64 * 1024))
            continue;       // not wanted there, so it never comes
        static const QStringList playlists {u".m3u"_s, u".m3u8"_s, u".pls"_s, u".cue"_s};
        if (!Utils::Misc::isPreviewable(path) || playlists.contains(path.extension().toLower()))
            continue;
        static const QStringList sounds {u".mp3"_s, u".flac"_s, u".m4a"_s, u".aac"_s, u".ogg"_s, u".opus"_s, u".wav"_s, u".wma"_s, u".ape"_s, u".alac"_s, u".aiff"_s, u".aif"_s
            , u".ac3"_s, u".dts"_s, u".wv"_s, u".dsf"_s, u".dff"_s, u".m4b"_s, u".mka"_s, u".mp2"_s, u".oga"_s};
        m_files.append({.index = i, .name = path.toString(), .size = m_info.fileSize(i), .isVideo = !sounds.contains(path.extension().toLower())});
    }
    if (m_files.isEmpty())
        return fail(tr("There's no video or music in it"));

    const Utils::Compare::NaturalLessThan<Qt::CaseInsensitive> inOrder;
    std::ranges::stable_sort(m_files, [&inOrder](const File &left, const File &right) { return inOrder(left.name, right.name); });
    if (m_state != State::Loading)
        setState(State::Loading, tr("Loading..."));
    emit changed();
    if (m_work != Work::None)
        startWork();
}

// ---- What to do with it

void Sample::play(const int file, const double at)
{
    stopProcess();
    m_work = Work::Clip;
    m_wantedFile = file;
    m_wantedAt = at;
    m_ready = 0;
    m_planned = 0;
    m_folder.reset();
    if (m_state == State::Failed)
        setState(State::Loading, tr("Loading..."));
    if (!m_files.isEmpty())
        startWork();
}

void Sample::makeStills(const int count, const Path &folder, const QString &prefix)
{
    stopProcess();
    m_work = Work::Stills;
    m_wantedFile = -1;
    m_stillCount = count;
    m_stillNext = 0;
    m_stillsMade = 0;
    m_stillFolder = folder;
    m_stillPrefix = prefix;
    if (!m_files.isEmpty())
        startWork();
}

void Sample::startWork()
{
    int file = m_wantedFile;
    if (std::ranges::none_of(asConst(m_files), [file](const File &f) { return f.index == file; }))
    {
        // the main one: the biggest video that isn't an extra. In an album or a season, the first
        file = -1;
        const bool anyVideo = std::ranges::any_of(asConst(m_files), &File::isVideo);
        if (m_work == Work::Stills && !anyVideo)
            return fail(tr("There's no video in it"));
        qint64 biggest = 0;
        for (const File &f : asConst(m_files))
        {
            if (f.isVideo == anyVideo)
                biggest = std::max(biggest, f.size);
        }
        for (const bool alsoExtras : {false, true})
        {
            for (const File &f : asConst(m_files))
            {
                if ((file < 0) && (f.isVideo == anyVideo) && (alsoExtras || !isExtra(f.name)) && (f.size >= (biggest * (anyVideo ? 0.6 : 0))))
                    file = f.index;
            }
        }
    }

    if (file != m_file)
        m_stream = {};
    m_file = file;
    m_quiet.start();
    setState(State::Loading, tr("Loading..."));
    if (m_stream.known)
        (m_work == Work::Clip) ? startClip() : startStills();
    else
        probe();
}

QString Sample::input() const
{
    if (m_complete.value(m_file) && m_paths.value(m_file).exists())
        return m_paths.value(m_file).data();
    return SampleServer::instance()->partsAddress(this, m_file);
}

void Sample::probe()
{
    m_process = new QProcess(this);
    m_processOutput.clear();
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] { m_processOutput += m_process->readAllStandardOutput(); });
    connect(m_process, &QProcess::finished, this, [this]
    {
        m_processOutput += m_process->readAllStandardOutput();
        m_process->deleteLater();
        m_process = nullptr;
        readProbe();
    });
    m_process->start(program(u"ffprobe"_s), {u"-v"_s, u"error"_s, u"-probesize"_s, u"5000000"_s, u"-analyzeduration"_s, u"3000000"_s
        , u"-show_format"_s, u"-show_streams"_s, u"-of"_s, u"json"_s, input()}, QIODevice::ReadOnly);
}

void Sample::readProbe()
{
    const QJsonObject all = QJsonDocument::fromJson(m_processOutput).object();
    Stream stream;
    stream.length = number(all[u"format"].toObject()[u"duration"]);
    int bestAudio = -1;
    for (const QJsonValue &value : all[u"streams"].toArray())
    {
        const QJsonObject s = value.toObject();
        const QJsonObject disposition = s[u"disposition"].toObject();
        const int index = s[u"index"].toInt();
        const QString kind = s[u"codec_type"].toString();
        if ((kind == u"video") && (stream.video < 0) && !disposition[u"attached_pic"].toInt() && !disposition[u"still_image"].toInt())
        {
            if (s[u"width"].toInt() <= 0)
                continue;
            stream.video = index;
            stream.size = {s[u"width"].toInt(), s[u"height"].toInt()};
            stream.sar = ratio(s[u"sample_aspect_ratio"].toString());
            const QString transfer = s[u"color_transfer"].toString();
            stream.hdr = (transfer == u"smpte2084") || (transfer == u"arib-std-b67");
            const QString order = s[u"field_order"].toString();
            stream.interlaced = !order.isEmpty() && (order != u"progressive") && (order != u"unknown");
            for (const QJsonValue &side : s[u"side_data_list"].toArray())
            {
                if (side[u"dv_profile"].toInt() == 5)
                    stream.dolbyVisionOnly = true;
            }
            if (stream.length <= 0)
                stream.length = number(s[u"duration"]);
        }
        else if (kind == u"audio")
        {
            const QString language = s[u"tags"].toObject()[u"language"].toString().toLower();
            const QString title = s[u"tags"].toObject()[u"title"].toString();
            const int score = ((language == u"eng") ? 4 : 0) + (disposition[u"default"].toInt() ? 2 : 0) + (title.contains(u"commentary", Qt::CaseInsensitive) ? -8 : 1);
            if (score > bestAudio || (stream.audio < 0))
            {
                bestAudio = score;
                stream.audio = index;
            }
        }
    }

    if ((stream.video < 0) && (stream.audio < 0))
    {
        if (m_torrent && !m_complete.value(m_file) && m_torrent->isPaused())
            return fail(tr("Too little of it is here yet. Resume it first"));
        return fail(tr("This file can't be played"));
    }
    stream.known = true;
    m_stream = stream;
    m_quiet.start();
    emit changed();
    (m_work == Work::Clip) ? startClip() : startStills();
}

void Sample::stopProcess()
{
    QList<QProcess *> processes = m_stillProcesses;
    if (m_process)
        processes.append(m_process);
    m_process = nullptr;
    m_stillProcesses.clear();
    for (QProcess *process : asConst(processes))
    {
        process->disconnect(this);
        process->kill();
        process->deleteLater();
    }
}

// ---- A clip

void Sample::startClip()
{
    // past the logos and the opening, unless a spot was asked for. Music starts where it starts
    const double length = m_stream.length;
    double at = m_wantedAt;
    if (at < 0)
        at = !hasVideo() ? 0 : (length > 600) ? (length * 0.15) : (length > (LONGEST * 1.5)) ? (length * 0.1) : 0;
    if (length > 0)
        at = std::clamp(at, 0.0, std::max(0.0, (length - 6)));
    m_at = std::floor(at);
    startClipProcess(m_stream.dolbyVisionOnly);
}

void Sample::startClipProcess(const bool asItIs)
{
    m_folder = std::make_unique<QTemporaryDir>(QDir::tempPath() + u"/sharewright-clip-XXXXXX"_s);
    if (!m_folder->isValid())
        return fail(tr("There's no room for it on this computer"));

    m_asItIs = asItIs;
    m_ready = 0;
    m_planned = std::max(1, static_cast<int>(std::ceil((clipLength() - 0.05) / PART)));

#ifdef Q_OS_MACOS
    const bool isMac = true;
#else
    const bool isMac = false;
#endif
    QStringList args {u"-hide_banner"_s, u"-loglevel"_s, u"error"_s, u"-nostdin"_s, u"-y"_s};
    if (isMac && hasVideo() && !asItIs)
        args << u"-hwaccel"_s << u"videotoolbox"_s;
    args << u"-ss"_s << QString::number(m_at, 'f', 3) << u"-probesize"_s << u"5000000"_s << u"-analyzeduration"_s << u"3000000"_s
        << u"-i"_s << input() << u"-t"_s << QString::number(clipLength(), 'f', 3) << u"-sn"_s << u"-dn"_s << u"-map_metadata"_s << u"-1"_s << u"-map_chapters"_s << u"-1"_s;
    if (hasVideo())
    {
        args << u"-map"_s << u"0:%1"_s.arg(m_stream.video);
        if (asItIs)
        {
            args << u"-c:v"_s << u"copy"_s << u"-tag:v"_s << u"dvh1"_s << u"-strict"_s << u"unofficial"_s;
        }
        else
        {
            const QSize most = m_forPhone ? QSize(1920, 1080) : QSize(3840, 2160);
            const bool isBig = !m_forPhone && (m_stream.size.width() > 2000);
            QString filter = m_stream.interlaced ? u"bwdif=deint=interlaced,"_s : QString();
            if (std::abs(m_stream.sar - 1) > 0.01)
                filter += u"scale=iw*sar:ih,setsar=1,"_s;
            filter += u"scale=w='min(%1,iw)':h='min(%2,ih)':force_original_aspect_ratio=decrease:force_divisible_by=2,format=%3"_s
                .arg(QString::number(most.width()), QString::number(most.height()), ((m_stream.hdr && isMac) ? u"p010le"_s : u"yuv420p"_s));
            args << u"-vf"_s << filter;
            if (!isMac)
                args << u"-c:v"_s << u"libx264"_s << u"-preset"_s << u"veryfast"_s << u"-crf"_s << u"21"_s;
            else if (m_stream.hdr)
                args << u"-c:v"_s << u"hevc_videotoolbox"_s << u"-profile:v"_s << u"main10"_s << u"-tag:v"_s << u"hvc1"_s << u"-b:v"_s << (m_forPhone ? u"6M"_s : isBig ? u"45M"_s : u"20M"_s)
                    << u"-allow_sw"_s << u"1"_s;
            else
                args << u"-c:v"_s << u"h264_videotoolbox"_s << u"-profile:v"_s << u"high"_s << u"-b:v"_s << (m_forPhone ? u"5M"_s : isBig ? u"50M"_s : u"20M"_s) << u"-allow_sw"_s << u"1"_s;
            args << u"-force_key_frames"_s << u"expr:gte(t,n_forced*%1)"_s.arg(PART) << u"-g"_s << u"600"_s;
        }
    }
    if (m_stream.audio >= 0)
        args << u"-map"_s << u"0:%1"_s.arg(m_stream.audio) << u"-c:a"_s << u"aac"_s << u"-b:a"_s << (hasVideo() ? u"192k"_s : u"256k"_s) << u"-ac"_s << u"2"_s;
    args << u"-f"_s << u"hls"_s << u"-hls_time"_s << QString::number(PART) << u"-hls_playlist_type"_s << u"event"_s << u"-hls_segment_type"_s << u"fmp4"_s
        << u"-hls_fmp4_init_filename"_s << u"init.mp4"_s << u"-hls_flags"_s << u"independent_segments+temp_file"_s
        << u"-hls_segment_filename"_s << (m_folder->path() + u"/%d.m4s"_s) << (m_folder->path() + u"/index.m3u8"_s);

    m_quiet.start();
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_processOutput.clear();
    connect(m_process, &QProcess::readyRead, this, [this] { m_processOutput = QByteArray(m_processOutput + m_process->readAll()).right(4000); });
    connect(m_process, &QProcess::finished, this, [this, asItIs](const int code)
    {
        m_processOutput += m_process->readAll();
        m_process->deleteLater();
        m_process = nullptr;
        tick();
        if ((m_ready == 0) && (m_state != State::Failed))
        {
            LogMsg(tr("A sample couldn't be made. Torrent: \"%1\". Reason: \"%2\"").arg(m_name, QString::fromUtf8(m_processOutput).trimmed().left(300)), Log::WARNING);
            if (asItIs)
                return startClipProcess(false);
            if (m_torrent && !m_complete.value(m_file) && m_torrent->isPaused())
                return fail(tr("That spot isn't here yet. Resume it, or pick another spot"));
            return fail((code == 0) ? tr("There's nothing at that spot") : tr("This file can't be played"));
        }
        answerWaiting();
        emit changed();
    });
    m_process->start(program(u"ffmpeg"_s), args, QIODevice::ReadOnly);
}

QByteArray Sample::playlist() const
{
    // the whole clip is announced from the start, so a player can move around in it; parts that aren't there yet are waited for
    QByteArray list = "#EXTM3U\n#EXT-X-VERSION:7\n#EXT-X-TARGETDURATION:" + QByteArray::number(static_cast<int>(std::ceil(PART)))
        + "\n#EXT-X-MEDIA-SEQUENCE:0\n#EXT-X-PLAYLIST-TYPE:VOD\n#EXT-X-INDEPENDENT-SEGMENTS\n#EXT-X-MAP:URI=\"init.mp4\"\n";
    double left = clipLength();
    for (int i = 0; i < m_planned; ++i)
    {
        list += "#EXTINF:" + QByteArray::number(std::clamp(left, 0.1, PART), 'f', 3) + ",\n" + QByteArray::number(i) + ".m4s\n";
        left -= PART;
    }
    return list + "#EXT-X-ENDLIST\n";
}

bool Sample::readClipFile(const QString &name, QByteArray &data, QString &type) const
{
    static const QRegularExpression pattern {u"^(index\\.m3u8|init\\.mp4|\\d+\\.m4s)$"_s};
    if (!m_folder || !pattern.match(name).hasMatch())
        return false;

    const bool isList = name.endsWith(u".m3u8");
    if (isList && (m_state != State::Ready))
        return false;
    if (isList && !m_asItIs)
    {
        data = playlist();
    }
    else
    {
        QFile file {m_folder->path() + u'/' + name};
        // the first part is only written once ffmpeg has seen what's in it
        if (!file.open(QIODevice::ReadOnly) || (file.size() == 0))
            return false;
        data = file.readAll();
    }
    type = isList ? u"application/vnd.apple.mpegurl"_s : u"video/mp4"_s;
    return true;
}

void Sample::clipFile(const QString &name, QObject *context, const Answer &answer)
{
    QByteArray data;
    QString type;
    if (readClipFile(name, data, type))
        return answer(data, type);
    if ((m_state == State::Failed) || (m_work != Work::Clip) || (!m_process && (m_state == State::Ready)))
        return answer({}, {});
    Waiting waiting {.name = name, .context = context, .answer = answer, .since = {}};
    waiting.since.start();
    m_waiting.append(waiting);
}

void Sample::answerWaiting()
{
    for (const Waiting &waiting : QList<Waiting>(m_waiting))
    {
        QByteArray data;
        QString type;
        const bool isThere = readClipFile(waiting.name, data, type);
        const bool isOver = (m_state == State::Failed) || (!m_process && (m_ready > 0)) || waiting.since.hasExpired(LONGEST_WAIT) || !waiting.context;
        if (!isThere && !isOver)
            continue;
        m_waiting.removeIf([&waiting](const Waiting &w) { return (w.name == waiting.name) && (w.context == waiting.context); });
        if (waiting.context)
            waiting.answer(data, type);
    }
}

// ---- Stills

void Sample::startStills()
{
    // a few at a time: each has its own spot in the file, so they don't wait for each other
    while ((m_stream.video >= 0) && (m_stillNext < m_stillCount) && (m_stillProcesses.size() < MOST_STILLS))
        takeStill({.index = m_stillNext++, .isLater = false, .isPlain = m_stillPlain});
    if (!m_stillProcesses.isEmpty())
        return;

    m_work = Work::None;
    updateWants();
    setState(State::Ready, {});
    emit stillsDone(m_stillsMade);
}

void Sample::takeStill(const Still &still)
{
    // spread out, and not in the opening or the credits
    const double length = (m_stream.length > 0) ? m_stream.length : 60;
    const double at = std::clamp((length * (0.08 + ((0.8 * still.index) / std::max(1, (m_stillCount - 1))))) + (still.isLater ? std::min(25.0, (length * 0.03)) : 0), 0.0, std::max(0.0, (length - 1)));
    const Path file = m_stillFolder / Path(u"%1-%2.jpg"_s.arg(m_stillPrefix, QString::number(still.index)));

    QStringList args {u"-hide_banner"_s, u"-loglevel"_s, u"error"_s, u"-nostdin"_s, u"-y"_s};
    QString filter = m_stream.interlaced ? u"bwdif=deint=interlaced,"_s : QString();
    const QString size = u"scale=w='min(1280,iw*sar)':h=-2,setsar=1"_s;
#ifdef Q_OS_MACOS
    if (m_stream.hdr && !still.isPlain)
    {
        // the graphics chip turns it into ordinary colors
        args << u"-hwaccel"_s << u"videotoolbox"_s << u"-hwaccel_output_format"_s << u"videotoolbox_vld"_s;
        filter = u"scale_vt=color_matrix=bt709:color_primaries=bt709:color_transfer=bt709,hwdownload,format=p010le|nv12,"_s;
    }
#endif
    args << u"-ss"_s << QString::number(at, 'f', 2) << u"-probesize"_s << u"5000000"_s << u"-analyzeduration"_s << u"3000000"_s << u"-i"_s << input()
        << u"-map"_s << u"0:%1"_s.arg(m_stream.video) << u"-frames:v"_s << u"1"_s << u"-vf"_s << (filter + size + u",format=yuvj420p"_s) << u"-update"_s << u"1"_s << u"-q:v"_s << u"3"_s << file.data();

    m_quiet.start();
    auto *process = new QProcess(this);
    m_stillProcesses.append(process);
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::finished, this, [this, process, still, file, at]
    {
        const QString output = QString::fromUtf8(process->readAll()).trimmed().left(300);
        m_stillProcesses.removeOne(process);
        process->deleteLater();
        const bool isThere = file.exists();
        if (!isThere && m_stream.hdr && !still.isPlain)
        {
            // the chip can't read this one: paler colors are better than none
            m_stillPlain = true;
            return takeStill({.index = still.index, .isLater = still.isLater, .isPlain = true});
        }
        // a fade or a night: a little later it's usually lighter
        if (isThere && !still.isLater && isDark(file))
            return takeStill({.index = still.index, .isLater = true, .isPlain = still.isPlain});
        if (isThere)
        {
            ++m_stillsMade;
            emit stillReady(file, at);
        }
        else if (still.index == 0)
        {
            LogMsg(tr("No still could be taken. Torrent: \"%1\". Reason: \"%2\"").arg(m_name, output), Log::WARNING);
        }
        startStills();
    });
    process->start(program(u"ffmpeg"_s), args, QIODevice::ReadOnly);
}

// ---- Keeping an eye on it

void Sample::updateWants()
{
    if (!m_torrent)
        return;
    QList<int> wants;
    // what is needed first by each of them, then what comes next
    qsizetype most = 0;
    QList<QList<int>> lists;
    for (const PartsReader *reader : asConst(m_readers))
    {
        lists.append(reader->needs());
        most = std::max(most, lists.last().size());
    }
    for (qsizetype i = 0; i < most; ++i)
    {
        for (const QList<int> &list : asConst(lists))
        {
            if ((i < list.size()) && !wants.contains(list[i]))
                wants.append(list[i]);
        }
    }
    m_torrent->want(wants);
}

void Sample::tick()
{
    if ((m_state == State::Failed) || (m_work == Work::None))
        return;

    if (m_work == Work::Clip && m_folder && m_stream.known)
    {
        const int before = m_ready;
        while ((m_ready < m_planned) && QFile::exists(m_folder->path() + u"/%1.m4s"_s.arg(m_ready)))
            ++m_ready;
        const bool isWhole = !m_process && (m_ready > 0);
        const bool isEnough = m_asItIs ? isWhole : (isWhole || (m_ready >= std::min(2, m_planned)));
        if (m_ready != before)
            m_quiet.start();
        if (isEnough && (m_state != State::Ready))
            setState(State::Ready, {});
        if (!m_waiting.isEmpty())
            answerWaiting();
        if (isWhole)
            return;
    }

    // once a second is enough for the rest
    if (((++m_turn % 3) != 0) || m_complete.value(m_file))
        return;
    if (!m_torrent)
    {
        if (m_quiet.hasExpired(PATIENCE) && (m_state != State::Ready))
            fail(tr("It's being downloaded now, but nothing has arrived yet"));
        return;
    }

    const BitTorrent::SampleTorrent::Traffic traffic = m_torrent->traffic();
    if (traffic.received != m_received)
    {
        m_received = traffic.received;
        m_quiet.start();
    }
    if (m_quiet.hasExpired(PATIENCE))
    {
        if (m_state == State::Ready)
            return;     // what's there can still be watched
        return fail((traffic.peers == 0) ? tr("Nobody is sharing it right now, so there's nothing to play")
            : tr("The ones who share it aren't sending anything right now. Try again later"));
    }
    const QString sources = (traffic.peers == 1) ? tr("1 source") : tr("%1 sources").arg(traffic.peers);
    if (m_state == State::Info)
    {
        setState(State::Info, (traffic.peers > 0) ? tr("Asking %1 what's inside...").arg(sources) : tr("Looking for someone who shares it..."));
    }
    else if (m_state == State::Loading)
    {
        setState(State::Loading, (traffic.speed > 1000) ? tr("Loading, %1 from %2").arg(Utils::Misc::friendlyUnit(traffic.speed, true), sources)
            : (traffic.peers > 0) ? tr("Waiting for %1...").arg(sources) : tr("Looking for someone who shares it..."));
    }
}
