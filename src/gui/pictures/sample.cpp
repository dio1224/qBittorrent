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
#include <utility>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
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
#include "contents.h"
#include "sampleserver.h"
#include "videoindex.h"

using namespace std::chrono_literals;

namespace
{
    const double LONGEST = 60;          // seconds of a clip
    const double PART = 2;              // seconds of one part of it
    const qint64 PATIENCE = 75 * 1000;  // without anything arriving
    const qint64 LONGEST_WAIT = 50 * 1000;  // for one part of a clip
    const int MOST_RUNNING = 48;        // ffmpegs for stills, all torrents together. Most of them wait for something
    const int MOST_VIDEOS = 6;          // of one torrent, for stills
    const qint64 WINDOW = 24 * 1024 * 1024;     // of a video that has to be read from some place on
    const qint64 UNPACKED = 48 * 1024 * 1024;   // of a compressed one: what's further in isn't worth it
    const int INSIDE = 1'000'000;       // the numbers of files that are in an archive start here
    const double SPARE = 2;             // seconds: ffmpeg reads a little further than the end of a clip

    // How long a clip from it can be. It begins at a whole second: before the first whole picture there's something missing
    double roomIn(const VideoIndex::Stretch &stretch)
    {
        return stretch.to - SPARE - std::ceil(stretch.from);
    }

    int &running()
    {
        static int count = 0;
        return count;
    }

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

    bool isPlayable(const Path &path)
    {
        static const QStringList playlists {u".m3u"_s, u".m3u8"_s, u".pls"_s, u".cue"_s};
        return Utils::Misc::isPreviewable(path) && !playlists.contains(path.extension().toLower());
    }

    bool isSound(const Path &path)
    {
        static const QStringList sounds {u".mp3"_s, u".flac"_s, u".m4a"_s, u".aac"_s, u".ogg"_s, u".opus"_s, u".wav"_s, u".wma"_s, u".ape"_s, u".alac"_s, u".aiff"_s, u".aif"_s
            , u".ac3"_s, u".dts"_s, u".wv"_s, u".dsf"_s, u".dff"_s, u".m4b"_s, u".mka"_s, u".mp2"_s, u".oga"_s};
        return sounds.contains(path.extension().toLower());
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

QString Sample::ffprobe()
{
    return program(u"ffprobe"_s);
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
    m_looks.clear();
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
double Sample::clipLength() const { return (m_stream.length > 0) ? std::min(m_most, (m_stream.length - m_at)) : m_most; }
int Sample::partsReady() const { return m_ready; }
int Sample::partsPlanned() const { return m_planned; }
QUrl Sample::address() const { return QUrl(SampleServer::instance()->clipAddress(this)); }
int Sample::stillsMade() const { return m_stillsMade; }
int Sample::sources() const { return m_sources; }
bool Sample::isElsewhere() const { return m_isElsewhere; }
QString Sample::account() const
{
    QStringList text {m_torrent ? m_torrent->account() : QString(), u"piece %1K"_s.arg(QString::number(m_info.isValid() ? (m_info.pieceLength() / 1024) : 0))};
    for (const int file : asConst(m_indexing))
    {
        const VideoIndex::Look &look = m_layouts[file];
        qint64 index = 0;
        for (const Part &part : look.index)
            index += part.to - part.from;
        const File *f = fileOf(file);
        text << u"%1 %2MB %3 index %4K head %5K"_s.arg((f ? f->name.right(12) : QString()), QString::number(f ? (f->size / 1048576) : 0)
            , ((look.kind == VideoIndex::Look::Kind::Window) ? look.format : u"jump"_s), QString::number(index / 1024), QString::number(look.head / 1024));
    }
    return text.join(u" | "_s);
}
qint64 Sample::received() const { return m_torrent ? m_torrent->traffic().received : std::max<qint64>(0, m_received); }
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
    {
        m_isElsewhere = true;
        return fail(tr("This torrent is being opened somewhere else right now. Try again in a moment"));
    }
    useTorrent(torrent);
}

void Sample::openTorrent(const BitTorrent::Torrent *torrent)
{
    auto *session = BitTorrent::Session::instance();
    m_infoHash = torrent->infoHash();
    m_name = torrent->name();
    readPaths(torrent);
    if (!torrent->hasMetadata())
    {
        // it starts anew when it's known what's in it
        connect(session, &BitTorrent::Session::torrentMetadataReceived, this, [this, session, torrent](const BitTorrent::Torrent *other)
        {
            if ((other != torrent) || m_isRead)
                return;
            delete m_torrent.data();
            m_infoHash = other->infoHash();
            m_name = other->name();
            readPaths(other);
            useTorrent(session->openSample(other));
        });
    }
    useTorrent(session->openSample(torrent));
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
    connect(torrent, &BitTorrent::SampleTorrent::arrived, this, &Sample::takeArrived);
    m_quiet.start();
    if (torrent->hasMetadata())
        readContent();
    else
        setState(State::Info, tr("Looking for someone who shares it..."));
}

void Sample::readContent()
{
    if (!m_torrent || m_isRead)
        return;

    m_info = m_torrent->info();
    if (!m_info.isValid())
        return;
    m_isRead = true;
    if (m_name.isEmpty())
        m_name = m_info.name();
    Contents::instance()->learn(m_infoHash, m_info);

    // RARs come in parts: name.rar, name.r00, name.r01 or name.part01.rar, name.part02.rar
    static const QRegularExpression rar {u"^(.*?)(?:\\.part(\\d+)\\.rar|\\.rar|\\.([r-z])(\\d\\d))$"_s, QRegularExpression::CaseInsensitiveOption};
    static const QRegularExpression zip {u"^(.*?)\\.zip(?:\\.(\\d{3}))?$"_s, QRegularExpression::CaseInsensitiveOption};
    QMap<QString, QMap<int, int>> volumes;      // name -> which part -> file
    qint64 videos = 0;
    for (int i = 0; i < m_info.filesCount(); ++i)
    {
        const Path path = m_info.filePath(i);
        const qint64 size = m_info.fileSize(i);
        if (!m_paths.isEmpty() && m_paths.value(i).isEmpty())
            continue;       // not wanted there, so it never comes
        const QString name = path.toString();
        if (const QRegularExpressionMatch match = rar.match(name); match.hasMatch())
        {
            const QString letter = match.captured(3).toLower();
            const int part = !match.captured(2).isEmpty() ? match.captured(2).toInt()
                : letter.isEmpty() ? 0 : (1 + ((letter.at(0).unicode() - u'r') * 100) + match.captured(4).toInt());
            volumes[u"rar/"_s + match.captured(1)][part] = i;
            continue;
        }
        if (const QRegularExpressionMatch match = zip.match(name); match.hasMatch())
        {
            volumes[u"zip/"_s + match.captured(1)][match.captured(2).toInt()] = i;
            continue;
        }
        if ((size < 64 * 1024) || !isPlayable(path))
            continue;
        const bool isVideo = !isSound(path);
        m_files.append({.index = i, .name = name, .size = size, .isVideo = isVideo, .parts = {{.from = m_info.fileOffset(i), .to = (m_info.fileOffset(i) + size)}}});
        if (isVideo && !isExtra(name))
            videos += size;
    }

    QList<Archive> archives;
    qint64 packed = 0;
    for (auto iter = volumes.cbegin(); iter != volumes.cend(); ++iter)
    {
        Archive archive {.name = iter.key().mid(4), .isZip = iter.key().startsWith(u"zip/")};
        for (const int file : iter.value())
        {
            archive.parts.append({.from = m_info.fileOffset(file), .to = (m_info.fileOffset(file) + m_info.fileSize(file))});
            archive.size += m_info.fileSize(file);
        }
        packed += archive.size;
        archives.append(archive);
    }
    if (m_state != State::Loading)
        setState(State::Loading, tr("Loading..."));
    // what's in them only matters when it isn't there as it is: a film's sample often lies next to its RARs
    if ((packed > (2 * videos)) && (packed > (4 * 1024 * 1024)))
        return openArchives(archives);
    haveContent();
}

void Sample::openArchives(const QList<Archive> &archives)
{
    // a season may have one for each episode: a few of them, from all over it
    QList<Archive> some = archives;
    std::ranges::stable_sort(some, [](const Archive &left, const Archive &right) { return left.size > right.size; });
    const qint64 biggest = some.first().size;
    some.removeIf([biggest](const Archive &archive) { return archive.size < (biggest / 5); });
    const Utils::Compare::NaturalLessThan<Qt::CaseInsensitive> inOrder;
    std::ranges::stable_sort(some, [&inOrder](const Archive &left, const Archive &right) { return inOrder(left.name, right.name); });
    QList<Archive> chosen;
    const qsizetype most = std::min<qsizetype>(MOST_VIDEOS, some.size());
    for (qsizetype i = 0; i < most; ++i)
        chosen.append(some[(i * some.size()) / most]);
    m_archivesLeft = static_cast<int>(chosen.size());
    for (const Archive &archive : asConst(chosen))
        readArchive(archive);
}

void Sample::readArchive(const Archive &archive)
{
    if (!m_torrent)
        return;
    const auto read = [this, archive](const qint64 from, const qint64 most) { return readParts(archive.parts, from, most); };
    const auto isWanted = [](const QString &name) { return isPlayable(Path(name)); };
    VideoIndex::Contents contents;
    if (archive.isZip)
    {
        contents = VideoIndex::readZip(archive.size, read, isWanted);
    }
    else
    {
        QList<qint64> sizes;
        for (const Part &part : archive.parts)
            sizes.append(part.to - part.from);
        contents = VideoIndex::readRar(sizes, read, isWanted);
    }
    if (!contents.needs.isEmpty())
    {
        QList<Part> needs;
        for (const Part &part : asConst(contents.needs))
            needs += placesOf(archive.parts, part.from, part.to);
        return waitFor(needs, [this, archive] { readArchive(archive); });
    }

    if (contents.isLocked)
        m_archiveTrouble = tr("It's in an archive with a password");
    else if (!contents.isReadable && m_archiveTrouble.isEmpty())
        m_archiveTrouble = tr("It's in an archive that can't be looked into");
    for (const VideoIndex::Inner &inner : asConst(contents.files))
    {
        if (inner.isLocked)
        {
            m_archiveTrouble = tr("It's in an archive with a password");
            continue;
        }
        File file {.index = (INSIDE + static_cast<int>(m_files.size())), .name = (archive.name + u'/' + inner.name), .size = inner.size
            , .isVideo = !isSound(Path(inner.name)), .parts = {}, .isPacked = inner.isPacked};
        for (const Part &part : inner.parts)
            file.parts += placesOf(archive.parts, part.from, part.to);
        if (!file.parts.isEmpty())
            m_files.append(file);
    }
    if (--m_archivesLeft <= 0)
        haveContent();
}

void Sample::haveContent()
{
    if (m_files.isEmpty())
        return fail(!m_archiveTrouble.isEmpty() ? m_archiveTrouble : tr("There's no video or music in it"));

    const Utils::Compare::NaturalLessThan<Qt::CaseInsensitive> inOrder;
    std::ranges::stable_sort(m_files, [&inOrder](const File &left, const File &right) { return inOrder(left.name, right.name); });
    if (m_state != State::Loading)
        setState(State::Loading, tr("Loading..."));
    emit changed();
    if (m_work != Work::None)
        startWork();
}

// ---- The bytes

// Where a stretch of a file is in the torrent
QList<Sample::Part> Sample::placesOf(const QList<Part> &parts, const qint64 from, const qint64 to)
{
    QList<Part> places;
    qint64 start = 0;
    for (const Part &part : parts)
    {
        const qint64 length = part.to - part.from;
        const qint64 first = std::max(from, start);
        const qint64 last = std::min(to, (start + length));
        if (first < last)
            places.append({.from = (part.from + (first - start)), .to = (part.from + (last - start))});
        start += length;
        if (start >= to)
            break;
    }
    return places;
}

QByteArray Sample::readParts(const QList<Part> &parts, const qint64 from, const qint64 most) const
{
    QByteArray data;
    if (!m_torrent)
        return data;
    for (Part place : asConst(placesOf(parts, from, (from + most))))
    {
        while (place.from < place.to)
        {
            const QByteArray more = m_torrent->read(place.from, (place.to - place.from));
            if (more.isEmpty())
                return data;
            data += more;
            place.from += more.size();
        }
    }
    return data;
}

const Sample::File *Sample::fileOf(const int index) const
{
    const auto iter = std::ranges::find(m_files, index, &File::index);
    return (iter == m_files.cend()) ? nullptr : &*iter;
}

QByteArray Sample::shownAt(const int file, const qint64 from, qint64 most) const
{
    const File *f = fileOf(file);
    if (!f)
        return {};
    if (const auto layout = m_layouts.constFind(file); layout != m_layouts.cend())
    {
        for (auto iter = layout->patches.cbegin(); iter != layout->patches.cend(); ++iter)
        {
            if ((from >= iter.key()) && (from < (iter.key() + iter->size())))
                return iter->mid((from - iter.key()), most);
            if (iter.key() > from)
                most = std::min(most, (iter.key() - from));
        }
        for (const Part &blank : layout->blanks)
        {
            if ((from >= blank.from) && (from < blank.to))
                return QByteArray(std::min(most, (blank.to - from)), '\0');
        }
    }
    return readParts(f->parts, from, most);
}

QList<Sample::Part> Sample::neededFor(const int file, qint64 from, const qint64 to) const
{
    const File *f = fileOf(file);
    if (!f)
        return {};
    QList<Part> places;
    if (const auto layout = m_layouts.constFind(file); layout != m_layouts.cend())
    {
        for (const Part &blank : layout->blanks)
        {
            if ((blank.to <= from) || (blank.from >= to))
                continue;
            if (from < blank.from)
                places += placesOf(f->parts, from, blank.from);
            from = blank.to;
        }
    }
    if (from < to)
        places += placesOf(f->parts, from, to);
    return places;
}

bool Sample::isComing(const int file, const qint64 from) const
{
    const File *f = fileOf(file);
    if (!f || !m_torrent)
        return false;
    const QList<Part> places = placesOf(f->parts, from, (from + 1));
    return !places.isEmpty() && m_torrent->isComing(places.first().from);
}

void Sample::waitFor(const QList<Part> &needs, const std::function<void ()> &again)
{
    m_looks.append({.needs = needs, .again = again});
    wantSoon();
}

void Sample::takeArrived()
{
    for (bool isAny = true; isAny;)
    {
        isAny = false;
        for (qsizetype i = 0; i < m_looks.size(); ++i)
        {
            const bool isThere = std::ranges::all_of(asConst(m_looks[i].needs), [this](const Part &part)
            {
                return m_torrent && m_torrent->has({.from = part.from, .to = part.to});
            });
            if (!isThere)
                continue;
            const auto again = m_looks.takeAt(i).again;
            again();
            isAny = true;
            break;
        }
    }
    wantSoon();
}

// What the beginning of a video says about the rest, before a player reads it
void Sample::lookAt(const int file, const std::function<void ()> &then)
{
    const File *f = fileOf(file);
    if (!f || f->isPacked || !m_torrent || m_layouts.contains(file) || (m_complete.value(file) && m_paths.value(file).exists()))
        return then();

    const VideoIndex::Look look = VideoIndex::lookAt(f->size, [this, f](const qint64 from, const qint64 most) { return readParts(f->parts, from, most); });
    if (!look.needs.isEmpty())
    {
        QList<Part> needs;
        for (const Part &part : look.needs)
            needs += placesOf(f->parts, part.from, part.to);
        // it will be read anyway, so it can come along
        for (const Part &part : look.index)
            needs += placesOf(f->parts, part.from, part.to);
        return waitFor(needs, [this, file, then] { lookAt(file, then); });
    }
    m_layouts.insert(file, look);
    m_indexing.insert(file);
    wantSoon();
    then();
}

void Sample::wantSoon()
{
    if (m_isWantDue)
        return;
    m_isWantDue = true;
    QMetaObject::invokeMethod(this, [this]
    {
        m_isWantDue = false;
        updateWants();
    }, Qt::QueuedConnection);
}

void Sample::updateWants()
{
    if (!m_torrent)
        return;
    QList<Part> wants;
    for (const Look &look : asConst(m_looks))
        wants += look.needs;
    for (const PartsReader *reader : asConst(m_readers))
        wants += reader->needs();
    if (m_work != Work::None)
    {
        for (const int file : asConst(m_indexing))
        {
            for (const Part &part : asConst(m_layouts[file].index))
                wants += neededFor(file, part.from, part.to);
        }
    }
    QList<BitTorrent::SampleTorrent::Part> parts;
    parts.reserve(wants.size());
    for (const Part &part : asConst(wants))
        parts.append({.from = part.from, .to = part.to});
    m_torrent->want(parts);
}

// ---- What to do with it

void Sample::play(const int file, const double at)
{
    stopProcess();
    ++m_pick;
    m_candidates.clear();
    m_work = Work::Clip;
    m_wantedFile = file;
    m_wantedAt = at;
    m_ready = 0;
    m_planned = 0;
    m_folder.reset();
    if (m_state == State::Failed)
        setState(State::Loading, tr("Loading..."));
    if (!m_files.isEmpty() && (m_archivesLeft <= 0))
        startWork();
}

void Sample::makeStills(const int count, const Path &folder, const QString &prefix, const double shift)
{
    stopProcess();
    m_work = Work::Stills;
    m_stillCount = count;
    m_stillShift = shift;
    m_stillsMade = 0;
    m_stillFolder = folder;
    m_stillPrefix = prefix;
    if (!m_files.isEmpty() && (m_archivesLeft <= 0))
        startWork();
}

void Sample::startWork()
{
    m_quiet.start();
    if (m_work == Work::Stills)
        return planStills();

    int file = m_wantedFile;
    if (!fileOf(file))
    {
        // the main one: the biggest video that isn't an extra. In an album or a season, the first
        file = -1;
        const bool anyVideo = std::ranges::any_of(asConst(m_files), &File::isVideo);
        qint64 biggest = 0;
        for (const File &f : asConst(m_files))
        {
            if (f.isVideo == anyVideo)
                biggest = std::max(biggest, f.size);
        }
        QList<int> some;
        for (const bool alsoExtras : {false, true})
        {
            for (const File &f : asConst(m_files))
            {
                if ((f.isVideo == anyVideo) && (alsoExtras || !isExtra(f.name)) && (f.size >= (biggest * (anyVideo ? 0.6 : 0))))
                    some.append(f.index);
            }
            if (!some.isEmpty())
                break;
        }
        file = some.value(0, -1);
        // of a season that's partly there, one that can be played from what's there (Dio, Jan 1)
        if (anyVideo && (some.size() > 1) && m_torrent && !m_torrent->isHidden())
        {
            const double ENOUGH = 0.025;        // a minute of three quarters of an hour
            const QList<BitTorrent::SampleTorrent::Part> onDisk = m_torrent->onDisk({.from = 0, .to = m_info.totalSize()});
            m_candidates.clear();
            for (const int index : asConst(some))
            {
                Candidate candidate {.file = index, .share = ((m_complete.value(index) && m_paths.value(index).exists()) ? 1.0 : 0.0), .film = {}};
                for (const Part &part : asConst(partsHere(index, onDisk)))
                    candidate.share = std::max(candidate.share, (static_cast<double>(part.to - part.from) / static_cast<double>(fileOf(index)->size)));
                m_candidates.append(candidate);
            }
            // the first with enough, and after those the ones with the most
            std::ranges::stable_sort(m_candidates, std::greater<double>(), [ENOUGH](const Candidate &candidate) { return std::min(candidate.share, ENOUGH); });
            ++m_pick;
            setState(State::Loading, tr("Loading..."));
            return pickFile();
        }
    }
    openFile(file);
}

// Each of them says where its pictures are, if that's on the disk as well. The first that has a minute of it gets it, or else the one with the most
void Sample::pickFile()
{
    const double LEAST = 8;
    const QList<BitTorrent::SampleTorrent::Part> onDisk = m_torrent ? m_torrent->onDisk({.from = 0, .to = m_info.totalSize()}) : QList<BitTorrent::SampleTorrent::Part>();
    for (Candidate &candidate : m_candidates)
    {
        if (candidate.isDone)
            continue;
        if (!isPartly(candidate.file))
        {
            candidate.most = (candidate.share >= 1) ? LONGEST : 0;
        }
        else if (candidate.share > 0)
        {
            QList<Part> needs;
            const QList<VideoIndex::Stretch> stretches = stretchesOf(candidate.file, candidate.film, onDisk, needs);
            if (!needs.isEmpty())
            {
                const bool isHere = std::ranges::all_of(asConst(needs), [&onDisk](const Part &part)
                {
                    return std::ranges::any_of(onDisk, [&part](const BitTorrent::SampleTorrent::Part &there) { return (part.from >= there.from) && (part.to <= there.to); });
                });
                if (isHere)
                {
                    return waitFor(needs, [this, pick = m_pick]
                    {
                        if ((pick == m_pick) && (m_work == Work::Clip) && !m_process)
                            pickFile();
                    });
                }
            }
            for (const VideoIndex::Stretch &stretch : asConst(stretches))
                candidate.most = std::max(candidate.most, roomIn(stretch));
        }
        candidate.isDone = true;
        if (candidate.most >= LONGEST)
            break;
    }

    const QList<Candidate> candidates = std::exchange(m_candidates, {});
    ++m_pick;
    if (candidates.isEmpty())
        return;
    auto best = std::ranges::max_element(candidates, {}, [](const Candidate &candidate) { return std::min(candidate.most, LONGEST); });
    if (best->most < LEAST)
        best = candidates.cbegin();     // something has to be loaded, then: the least where there's the most of it
    m_film = best->film;
    m_filmOf = best->file;
    openFile(best->file);
}

void Sample::openFile(const int file)
{
    if (file != m_file)
        m_stream = {};
    m_file = file;
    setState(State::Loading, tr("Loading..."));
    if (const File *f = fileOf(m_file); f && f->isPacked)
        return fail(tr("It's compressed in an archive, so it can't be played from there"));
    if (m_stream.known)
        return startClip();
    lookAt(m_file, [this]
    {
        if ((m_work != Work::Clip) || m_process)
            return;
        m_isLight = false;
        if (const auto layout = m_layouts.constFind(m_file); isPartly(m_file) && (layout != m_layouts.cend()) && !layout->index.isEmpty())
        {
            const Part whole = fileOf(m_file)->parts.first();
            const QList<Part> here = partsHere(m_file, m_torrent->onDisk({.from = whole.from, .to = std::min(whole.to, (whole.from + (8 * 1024 * 1024)))}));
            m_isLight = here.isEmpty() || (here.first().from > 0) || (here.first().to < std::min<qint64>((whole.to - whole.from), 5'000'000));
        }
        probe();
    });
}

QString Sample::input(const int file) const
{
    if (m_complete.value(file) && m_paths.value(file).exists())
        return m_paths.value(file).data();
    return SampleServer::instance()->partsAddress(this, file);
}

// How ffmpeg gets to it, up to and with "-i"
QStringList Sample::readOptions(const int file, const Still *still, const bool isProbe) const
{
    const auto layout = m_layouts.constFind(file);
    const bool isWindow = (layout != m_layouts.cend()) && (layout->kind == VideoIndex::Look::Kind::Window);
    // everything about the streams is in a film's header, and what's read beyond it has to be loaded first
    const bool isShort = !isWindow && (layout != m_layouts.cend()) && !layout->index.isEmpty();
    // from the middle of one it may take a few seconds until the next whole picture, and only that one says how large it is
    const bool isLong = isWindow && isProbe;
    QStringList options {u"-probesize"_s, (isShort ? u"300000"_s : isLong ? u"12000000"_s : isWindow ? u"8000000"_s : u"3000000"_s)
        , u"-analyzeduration"_s, (isShort ? u"200000"_s : isLong ? u"6000000"_s : u"2000000"_s)};
    if (isWindow && still)
    {
        const qint64 size = fileOf(file)->size;
        const qint64 step = std::max(1, layout->step);
        qint64 from = layout->start + static_cast<qint64>((size - layout->start) * still->spot);
        from = layout->start + (((from - layout->start) / step) * step);
        return options << u"-f"_s << layout->format << u"-i"_s
            << SampleServer::instance()->windowAddress(this, file, layout->head, {.from = from, .to = std::min(size, (from + WINDOW))});
    }
    return options << u"-i"_s << input(file);
}

void Sample::probe()
{
    m_process = new QProcess(this);
    m_process->setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
    m_processOutput.clear();
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] { m_processOutput += m_process->readAllStandardOutput(); });
    connect(m_process, &QProcess::finished, this, [this]
    {
        m_processOutput += m_process->readAllStandardOutput();
        m_process->deleteLater();
        m_process = nullptr;
        const Stream stream = readProbe(m_processOutput);
        if (!stream.known && m_isLight)
        {
            m_isLight = false;
            return probe();
        }
        if (!stream.known)
        {
            if (m_torrent && !m_complete.value(m_file) && m_torrent->isPaused())
                return fail(tr("Too little of it is here yet. Resume it first"));
            return fail(tr("This file can't be played"));
        }
        m_stream = stream;
        m_quiet.start();
        emit changed();
        startClip();
    });
    m_process->start(program(u"ffprobe"_s), (QStringList {u"-v"_s, u"error"_s} + howMuchToRead()
        + QStringList {u"-show_format"_s, u"-show_streams"_s, u"-of"_s, u"json"_s, input(m_file)}), QIODevice::ReadOnly);
}

Sample::Stream Sample::readProbe(const QByteArray &output) const
{
    const QJsonObject all = QJsonDocument::fromJson(output).object();
    Stream stream;
    stream.length = number(all[u"format"].toObject()[u"duration"]);
    int bestAudio = -1;
    int unknown = -1;       // a video, but nobody knows yet what it looks like
    for (const QJsonValue &value : all[u"streams"].toArray())
    {
        const QJsonObject s = value.toObject();
        const QJsonObject disposition = s[u"disposition"].toObject();
        const int index = s[u"index"].toInt();
        const QString kind = s[u"codec_type"].toString();
        if ((kind == u"video") && (stream.video < 0) && !disposition[u"attached_pic"].toInt() && !disposition[u"still_image"].toInt())
        {
            if (s[u"width"].toInt() <= 0)
            {
                unknown = (unknown < 0) ? index : unknown;
                continue;
            }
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

    if (stream.video < 0)
        stream.video = unknown;
    stream.known = (stream.video >= 0) || (stream.audio >= 0);
    return stream;
}

void Sample::stopProcess()
{
    QList<QProcess *> processes = m_stillProcesses;
    running() -= static_cast<int>(m_stillProcesses.size());
    if (m_process)
        processes.append(m_process);
    m_process = nullptr;
    m_stillProcesses.clear();
    m_waitingStills.clear();
    m_takes.clear();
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
    m_most = LONGEST;
    m_until = -1;
    if (isPartly(m_file) && (length > 0) && !findHere(at, (m_wantedAt >= 0)))
        return;
    startClipProcess(m_stream.dolbyVisionOnly);
}

bool Sample::isPartly(const int file) const
{
    const File *f = fileOf(file);
    return f && f->isVideo && (f->parts.size() == 1) && m_torrent && !m_torrent->isHidden() && !(m_complete.value(file) && m_paths.value(file).exists());
}

// The stretches of a file that are on the disk, in bytes of that file
QList<Sample::Part> Sample::partsHere(const int file, const QList<BitTorrent::SampleTorrent::Part> &onDisk) const
{
    QList<Part> here;
    if (!isPartly(file))
        return here;
    const Part whole = fileOf(file)->parts.first();
    for (const BitTorrent::SampleTorrent::Part &part : onDisk)
    {
        if ((part.to > whole.from) && (part.from < whole.to))
            here.append({.from = (std::max(part.from, whole.from) - whole.from), .to = (std::min(part.to, whole.to) - whole.from)});
    }
    return here;
}

// What can be played of it from what's there. First it has to say where its pictures are: "needs" is what's missing for that, in the torrent
QList<VideoIndex::Stretch> Sample::stretchesOf(const int file, VideoIndex::Film &film, const QList<BitTorrent::SampleTorrent::Part> &onDisk, QList<Part> &needs) const
{
    const File *f = fileOf(file);
    const auto read = [this, f](const qint64 from, const qint64 most) { return readParts(f->parts, from, most); };
    QList<VideoIndex::Stretch> stretches;
    QList<Part> missing;
    if (!film.isOpen())
        film.open(f->size, read);
    if (film.isOpen())
        stretches = film.stretches(partsHere(file, onDisk), read, missing);
    else
        missing = film.needs();
    for (const Part &part : asConst(missing))
        needs += placesOf(f->parts, part.from, part.to);
    return stretches;
}

// Of a video that's being downloaded, a part that's there already: then it begins at once, and nothing is loaded for it (Dio, Jan 1:
// "couldn't it utilize some of what's already downloaded?"). Around the spot that was asked for, or else close to where it would
// begin anyway. When there isn't enough in one piece, what's missing is loaded as before
bool Sample::findHere(const double wish, const bool isAsked)
{
    const double LEAST = 8;         // less isn't worth it
    const Part whole = fileOf(m_file)->parts.first();
    const QList<BitTorrent::SampleTorrent::Part> onDisk = m_torrent->onDisk({.from = whole.from, .to = whole.to});
    if (onDisk.isEmpty())
        return true;
    if (m_filmOf != m_file)
    {
        m_film = {};
        m_filmOf = m_file;
    }
    QList<Part> needs;
    const QList<VideoIndex::Stretch> stretches = stretchesOf(m_file, m_film, onDisk, needs);
    if (!needs.isEmpty())
    {
        waitFor(needs, [this, pick = m_pick]
        {
            if ((pick == m_pick) && (m_work == Work::Clip) && !m_process && m_stream.known)
                startClip();
        });
        return false;
    }

    const double length = m_stream.length;
    const VideoIndex::Stretch *best = nullptr;
    double start = 0;
    for (const double enough : {(isAsked ? 20.0 : LONGEST), LEAST})
    {
        for (const VideoIndex::Stretch &stretch : asConst(stretches))
        {
            if (roomIn(stretch) < enough)
                continue;
            // the whole seconds: before the first whole picture there's something missing
            const double place = std::floor(std::clamp(wish, std::ceil(stretch.from), (stretch.to - SPARE - enough)));
            if (isAsked && (std::abs(place - wish) > std::max(45.0, (length * 0.02))))
                continue;
            if (!isAsked && ((place < (length * 0.02)) || (place > (length * 0.93))))
                continue;
            const bool isBetter = !best || ((!isAsked && (enough < LONGEST)) ? (roomIn(stretch) > roomIn(*best)) : (std::abs(place - wish) < std::abs(start - wish)));
            if (!isBetter)
                continue;
            best = &stretch;
            // of a short one all there is, unless it's the very spot
            const bool isSpot = isAsked && (wish >= stretch.from) && (wish <= (stretch.to - SPARE - LEAST));
            start = ((enough <= LEAST) && !isSpot) ? std::ceil(stretch.from) : std::max(place, std::ceil(stretch.from));
        }
        if (best)
            break;
    }
    if (best)
    {
        m_at = start;
        m_most = std::min(LONGEST, (best->to - SPARE - start));
        m_until = best->end;
    }
    return true;
}

// What ffmpeg looks at before it begins. What's in front of a film says enough, so where that has to be loaded first it's only that
QStringList Sample::howMuchToRead() const
{
    return {u"-probesize"_s, (m_isLight ? u"500000"_s : u"5000000"_s), u"-analyzeduration"_s, (m_isLight ? u"300000"_s : u"3000000"_s)};
}

void Sample::startClipProcess(const bool asItIs)
{
    m_folder = std::make_unique<QTemporaryDir>(Utils::Fs::tempPath().toString() + u"/sharewright-clip-XXXXXX"_s);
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
    args << u"-ss"_s << QString::number(m_at, 'f', 3) << howMuchToRead()
        << u"-i"_s << input(m_file) << u"-t"_s << QString::number(clipLength(), 'f', 3) << u"-sn"_s << u"-dn"_s << u"-map_metadata"_s << u"-1"_s << u"-map_chapters"_s << u"-1"_s;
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
    m_process->setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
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

// Which videos they come from, and from where in them. One film gives them all; of a season or a collection it's a few videos
void Sample::planStills()
{
    QList<File> videos;
    qint64 biggest = 0;
    for (const bool alsoExtras : {false, true})
    {
        for (const File &file : asConst(m_files))
        {
            if (file.isVideo && (alsoExtras || !isExtra(file.name)))
                videos.append(file);
        }
        if (!videos.isEmpty())
            break;
    }
    if (videos.isEmpty())
        return fail(!m_archiveTrouble.isEmpty() ? m_archiveTrouble : tr("There's no video in it"));
    for (const File &file : asConst(videos))
        biggest = std::max(biggest, file.size);
    videos.removeIf([biggest](const File &file) { return file.size < (biggest / 5); });
    // compressed ones only when there's nothing else
    if (std::ranges::any_of(asConst(videos), [](const File &file) { return !file.isPacked; }))
        videos.removeIf([](const File &file) { return file.isPacked; });
    else
        videos.resize(1);

    m_takes.clear();
    m_isLastRound = false;
    const qsizetype most = std::min<qsizetype>({MOST_VIDEOS, m_stillCount, videos.size()});
    int number = 0;
    for (qsizetype i = 0; i < most; ++i)
    {
        Take take;
        take.file = videos[(i * videos.size()) / most].index;
        const int count = static_cast<int>((((i + 1) * m_stillCount) / most) - ((i * m_stillCount) / most));
        for (int j = 0; j < count; ++j)
        {
            // not in the opening or the credits
            double spot = (count == 1) ? 0.45 : (0.08 + ((0.8 * j) / (count - 1)));
            if (m_stillShift > 0)
                spot = 0.06 + ((0.84 * (j + m_stillShift)) / count);
            take.stills.append({.number = number++, .spot = spot});
        }
        // the middle says the most, so it comes first
        std::ranges::stable_sort(take.stills, [](const Still &left, const Still &right) { return std::abs(left.spot - 0.45) < std::abs(right.spot - 0.45); });
        take.plan = take.stills;
        m_takes.append(take);
    }
    setState(State::Loading, tr("Loading..."));
    for (int i = 0; i < static_cast<int>(m_takes.size()); ++i)
        openTake(i);
}

// Most films say where each of their whole pictures is. What says it is short, and then only those pictures have to be loaded.
// The others are read by ffmpeg, which takes more
void Sample::openTake(const int number)
{
    if ((m_work != Work::Stills) || (number >= m_takes.size()))
        return;
    Take &take = m_takes[number];
    const File *f = fileOf(take.file);
    if (!f || !m_torrent)
        return;
    if (f->isPacked)
        return unpackStills(number);
    if (m_complete.value(take.file) && m_paths.value(take.file).exists())
        return probeTake(number);

    if (!take.isOdd)
        take.film.open(f->size, [this, f](const qint64 from, const qint64 most) { return readParts(f->parts, from, most); });
    if (take.film.isOpen())
    {
        // each of them on its own way from here
        const QList<Still> stills = std::exchange(take.stills, {});
        for (const Still &still : stills)
        {
            ++m_takes[number].running;
            loadStill(number, still);
        }
        return;
    }
    if (!take.film.needs().isEmpty())
    {
        QList<Part> needs;
        for (const Part &part : take.film.needs())
            needs += placesOf(f->parts, part.from, part.to);
        return waitFor(needs, [this, number] { openTake(number); });
    }
    lookAt(take.file, [this, number]
    {
        if ((m_work == Work::Stills) && (number < m_takes.size()))
            probeTake(number);
    });
}

void Sample::loadStill(const int number, const Still &still)
{
    if ((m_work != Work::Stills) || (number >= m_takes.size()))
        return;
    Take &take = m_takes[number];
    const File *f = fileOf(take.file);
    if (!f || !m_torrent || !take.film.isOpen())
        return;

    Still next = still;
    if (next.picture < 0)
    {
        next.picture = take.film.near(take.film.length() * next.spot);
        while (take.used.contains(next.picture))
            ++next.picture;
        take.used.insert(next.picture);
    }
    QList<Part> needs;
    const QByteArray data = take.film.cut(next.picture, [this, f](const qint64 from, const qint64 most) { return readParts(f->parts, from, most); }, needs);
    if (!data.isEmpty())
    {
        // the first one says what kind of film it is
        if (!take.stream.known)
        {
            m_waitingStills.append({.take = number, .still = next, .data = data});
            return probeTake(number, data);
        }
        --take.running;
        return takeStill(number, next, data);
    }
    if (needs.isEmpty())
    {
        --take.running;
        if (!take.stream.known && !take.probe && (take.running == 0))
            return openOtherwise(number);
        return startStills();
    }
    QList<Part> places;
    for (const Part &part : asConst(needs))
        places += placesOf(f->parts, part.from, part.to);
    waitFor(places, [this, number, next] { loadStill(number, next); });
}

// ffmpeg may know what to do with it
void Sample::openOtherwise(const int number)
{
    Take &take = m_takes[number];
    take.isOdd = true;
    take.film = {};
    take.stills = take.plan;
    openTake(number);
}

void Sample::probeTake(const int number, const QByteArray &data)
{
    if (m_takes[number].probe || m_takes[number].isOver)
        return;
    const int file = m_takes[number].file;
    const bool isFilm = !data.isEmpty();

    auto *process = new QProcess(this);
    process->setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
    m_takes[number].probe = process;
    m_stillProcesses.append(process);
    ++running();
    connect(process, &QProcess::finished, this, [this, process, number, isFilm]
    {
        const QByteArray output = process->readAllStandardOutput();
        m_stillProcesses.removeOne(process);
        --running();
        process->deleteLater();
        if (number >= m_takes.size())
            return;
        Take &take = m_takes[number];
        take.probe = nullptr;
        take.stream = readProbe(output);
        if ((take.stream.video < 0) && isFilm)
        {
            m_waitingStills.removeIf([number](const WaitingStill &waiting) { return waiting.take == number; });
            take.running = 0;
            take.stream = {};
            return openOtherwise(number);
        }
        if (take.stream.video < 0)
            take.isOver = true;
        else if (isFilm)
            take.stream.length = take.film.length();
        emit changed();
        for (const WaitingStill &waiting : QList<WaitingStill>(m_waitingStills))
        {
            if (waiting.take != number)
                continue;
            --m_takes[number].running;
            if (!m_takes[number].isOver)
                takeStill(number, waiting.still, waiting.data);
        }
        m_waitingStills.removeIf([number](const WaitingStill &waiting) { return waiting.take == number; });
        startStills();
    });
    const QStringList args {u"-v"_s, u"error"_s, u"-show_format"_s, u"-show_streams"_s, u"-of"_s, u"json"_s};
    if (!isFilm)
        return process->start(program(u"ffprobe"_s), (args + readOptions(file, &m_takes[number].stills.first(), true)), QIODevice::ReadOnly);
    process->start(program(u"ffprobe"_s), (args + QStringList {u"-f"_s, m_takes[number].film.format(), u"-i"_s, u"pipe:0"_s}));
    process->write(data);
    process->closeWriteChannel();
}

void Sample::startStills()
{
    if (m_work != Work::Stills)
        return;

    bool isBusy = false;
    for (int i = 0; i < static_cast<int>(m_takes.size()); ++i)
    {
        if (m_takes[i].isOver)
            continue;
        if (!m_takes[i].stream.known)
        {
            isBusy = isBusy || !m_takes[i].film.isOpen() || (m_takes[i].running > 0) || m_takes[i].probe;
            continue;
        }
        while (!m_takes[i].stills.isEmpty() && !m_takes[i].film.isOpen() && (running() < MOST_RUNNING))
            takeStill(i, m_takes[i].stills.takeFirst());
        if (!m_takes[i].stills.isEmpty() || (m_takes[i].running > 0))
            isBusy = true;
    }
    if (isBusy)
        return;

    // where one had nothing to give, another one gives more
    if (!m_isLastRound && (m_stillsMade > 0) && (m_stillsMade < m_stillCount))
    {
        m_isLastRound = true;
        const auto best = std::ranges::max_element(m_takes, {}, [](const Take &take) { return take.made; });
        if (!best->isOver && fileOf(best->file) && !fileOf(best->file)->isPacked)
        {
            QList<Still> more;
            for (int number = 0; number < m_stillCount; ++number)
            {
                if (!(m_stillFolder / Path(u"%1-%2.jpg"_s.arg(m_stillPrefix, QString::number(number)))).exists())
                    more.append({.number = number, .spot = (0.12 + ((0.7 * number) / m_stillCount))});
            }
            if (!best->film.isOpen())
            {
                best->stills = more;
                return startStills();
            }
            best->running += static_cast<int>(more.size());
            const int take = static_cast<int>(best - m_takes.begin());
            for (const Still &still : asConst(more))
                loadStill(take, still);
            return;
        }
    }

    m_work = Work::None;
    updateWants();
    if (m_stillsMade > 0)
        setState(State::Ready, {});
    emit stillsDone(m_stillsMade);
}

// "data" is a small film with just that picture, or nothing: then ffmpeg goes and gets it
void Sample::takeStill(const int number, const Still &still, const QByteArray &data)
{
    Take &take = m_takes[number];
    const Stream &stream = take.stream;
    const auto layout = m_layouts.constFind(take.file);
    const bool isWindow = (layout != m_layouts.cend()) && (layout->kind == VideoIndex::Look::Kind::Window);
    const double length = (stream.length > 0) ? stream.length : 60;
    const double at = std::clamp((length * still.spot), 0.0, std::max(0.0, (length - 1)));
    const Path file = m_stillFolder / Path(u"%1-%2.jpg"_s.arg(m_stillPrefix, QString::number(still.number)));
    const bool isPlain = still.isPlain || take.isPlain;

    // threads that share one frame: the other kind takes in many frames before the first one comes out
    QStringList args {u"-hide_banner"_s, u"-loglevel"_s, u"error"_s, u"-nostdin"_s, u"-y"_s, u"-thread_type"_s, u"slice"_s, u"-threads"_s, u"4"_s};
    QString filter = stream.interlaced ? u"bwdif=deint=interlaced,"_s : QString();
    const QString size = u"scale=w='min(1280,iw*sar)':h=-2,setsar=1"_s;
#ifdef Q_OS_MACOS
    if (stream.hdr && !isPlain)
    {
        // the graphics chip turns it into ordinary colors
        args << u"-hwaccel"_s << u"videotoolbox"_s << u"-hwaccel_output_format"_s << u"videotoolbox_vld"_s;
        filter = u"scale_vt=color_matrix=bt709:color_primaries=bt709:color_transfer=bt709,hwdownload,format=p010le|nv12,"_s;
    }
#endif
    // the nearest whole picture will do: anything else needs all that comes after it. It's from before the spot, and without
    // "passthrough" ffmpeg throws away everything that is
    if (!data.isEmpty())
        args << u"-f"_s << take.film.format() << u"-i"_s << u"pipe:0"_s;
    else if (isWindow)
        filter.prepend(u"select='eq(pict_type,I)',"_s);
    else
        args << u"-ss"_s << QString::number(at, 'f', 2) << u"-noaccurate_seek"_s;
    if (data.isEmpty())
        args << readOptions(take.file, &still);
    args << u"-map"_s << (isWindow ? u"0:v:0"_s : u"0:%1"_s.arg(stream.video)) << u"-frames:v"_s << u"1"_s
        << u"-fps_mode"_s << u"passthrough"_s << u"-vf"_s << (filter + size + u",format=yuvj420p"_s) << u"-update"_s << u"1"_s << u"-q:v"_s << u"3"_s << file.data();

    m_quiet.start();
    auto *process = new QProcess(this);
    process->setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
    m_stillProcesses.append(process);
    ++running();
    ++take.running;
    process->setProcessChannelMode(QProcess::MergedChannels);
    connect(process, &QProcess::finished, this, [this, process, number, still, file, at, isPlain, data]
    {
        const QString output = QString::fromUtf8(process->readAll()).trimmed().left(300);
        m_stillProcesses.removeOne(process);
        --running();
        process->deleteLater();
        if (number >= m_takes.size())
            return;
        Take &take = m_takes[number];
        --take.running;
        const bool isThere = file.exists();
        if (!isThere && take.stream.hdr && !isPlain)
        {
            // the chip can't read this one: paler colors are better than none
            take.isPlain = true;
            return takeStill(number, {.number = still.number, .spot = still.spot, .picture = still.picture, .isLater = still.isLater, .isPlain = true}, data);
        }
        // a fade or a night: a little later it's usually lighter
        if (isThere && !still.isLater && isDark(file))
        {
            const double later = (take.stream.length > 0) ? (std::min(25.0, (take.stream.length * 0.03)) / take.stream.length) : 0.03;
            const Still next {.number = still.number, .spot = (still.spot + later), .isLater = true, .isPlain = still.isPlain};
            if (data.isEmpty())
                return takeStill(number, next);
            ++take.running;
            return loadStill(number, next);
        }
        if (isThere)
        {
            ++take.made;
            ++m_stillsMade;
            emit stillReady(file, at);
        }
        else if (m_stillsMade == 0)
        {
            LogMsg(tr("No still could be taken. Torrent: \"%1\". Reason: \"%2\"").arg(m_name, output), Log::INFO);
        }
        startStills();
    });
    if (data.isEmpty())
        return process->start(program(u"ffmpeg"_s), args, QIODevice::ReadOnly);
    process->start(program(u"ffmpeg"_s), args);
    process->write(data);
    process->closeWriteChannel();
}

// A compressed one can't be read from somewhere in the middle. What its beginning shows is better than nothing
void Sample::unpackStills(const int number)
{
    Take &take = m_takes[number];
    const QString unpacker = program(u"bsdtar"_s);
    const File *f = fileOf(take.file);
    if (unpacker.isEmpty() || !f)
    {
        m_archiveTrouble = tr("It's compressed in an archive, so no stills can be taken from it");
        take.isOver = true;
        return startStills();
    }

    take.isPlain = true;
    take.stream.known = true;       // as far as it matters here
    const int count = static_cast<int>(take.stills.size());
    take.stills.clear();
    ++take.running;
    auto folder = std::make_shared<QTemporaryDir>(Utils::Fs::tempPath().toString() + u"/sharewright-still-XXXXXX"_s);
    // reads it -> unpacks it -> a picture every few seconds, until there are enough
    auto *reader = new QProcess(this);
    reader->setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
    auto *tar = new QProcess(this);
    tar->setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
    auto *process = new QProcess(this);
    process->setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
    reader->setStandardOutputProcess(tar);
    tar->setStandardOutputProcess(process);
    m_stillProcesses << reader << tar << process;
    running() += 3;
    const auto over = [this](QProcess *p)
    {
        if (m_stillProcesses.removeOne(p))
            --running();
        p->deleteLater();
    };
    connect(reader, &QProcess::finished, this, [over, reader] { over(reader); });
    connect(tar, &QProcess::finished, this, [over, tar] { over(tar); });
    connect(process, &QProcess::finished, this, [this, over, process, reader = QPointer<QProcess>(reader), tar = QPointer<QProcess>(tar), number, folder]
    {
        over(process);
        if (tar)
            tar->kill();
        if (reader)
            reader->kill();
        if (number >= m_takes.size())
            return;
        Take &take = m_takes[number];
        --take.running;
        int next = 0;
        for (const QString &name : asConst(QDir(folder->path()).entryList({u"*.jpg"_s}, QDir::Files, QDir::Name)))
        {
            const Path file = m_stillFolder / Path(u"%1-%2.jpg"_s.arg(m_stillPrefix, QString::number(next)));
            QFile::remove(file.data());
            if (!QFile::copy((folder->path() + u'/' + name), file.data()))
                continue;
            ++next;
            ++take.made;
            ++m_stillsMade;
            emit stillReady(file, 0);
        }
        if (next == 0)
            m_archiveTrouble = tr("It's compressed in an archive, and no stills could be taken from it");
        take.isOver = true;
        startStills();
    });
    process->start(program(u"ffmpeg"_s), {u"-hide_banner"_s, u"-loglevel"_s, u"error"_s, u"-nostats"_s, u"-y"_s, u"-probesize"_s, u"3000000"_s, u"-i"_s, u"pipe:0"_s
        , u"-map"_s, u"0:v:0"_s, u"-vf"_s, u"select='eq(pict_type,I)*(gte(t,4))*(isnan(prev_selected_t)+gte(t-prev_selected_t,8))',scale=w='min(1280,iw*sar)':h=-2,setsar=1,format=yuvj420p"_s
        , u"-fps_mode"_s, u"vfr"_s, u"-frames:v"_s, QString::number(count), u"-t"_s, u"120"_s, u"-q:v"_s, u"3"_s, (folder->path() + u"/%02d.jpg"_s)});
    tar->start(unpacker, {u"-xOf"_s, u"-"_s});
    qint64 size = 0;
    for (const Part &part : f->parts)
        size += part.to - part.from;
    reader->start(program(u"curl"_s), {u"-s"_s, u"-N"_s, SampleServer::instance()->windowAddress(this, take.file, 0, {.from = 0, .to = std::min(size, UNPACKED)})}
        , QIODevice::ReadOnly);
}

// ---- Keeping an eye on it

void Sample::tick()
{
    if ((m_state == State::Failed) || (m_work == Work::None))
        return;

    if (m_torrent)
        m_torrent->nudge();
    if ((m_work == Work::Stills) && (running() < MOST_RUNNING) && std::ranges::any_of(asConst(m_takes), [](const Take &take) { return take.stream.known && !take.stills.isEmpty(); }))
        startStills();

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
    if (((++m_turn % 3) != 0) || ((m_work == Work::Clip) && m_complete.value(m_file)))
        return;
    if (!m_torrent)
    {
        if (m_quiet.hasExpired(PATIENCE) && (m_state != State::Ready))
            fail(tr("It's being downloaded now, but nothing has arrived yet"));
        return;
    }

    const BitTorrent::SampleTorrent::Traffic traffic = m_torrent->traffic();
    m_sources = traffic.peers;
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
    const QString waiting = (traffic.peers > 0) ? tr("Waiting for %1...").arg(sources) : tr("Looking for someone who shares it...");
    if (m_state == State::Info)
    {
        setState(State::Info, (traffic.peers > 0) ? tr("Asking %1 what's inside...").arg(sources) : waiting);
    }
    else if (m_state == State::Loading)
    {
        if (m_until >= 0)
            setState(State::Loading, tr("Loading..."));     // from the disk: what the torrent does besides has nothing to do with it
        else if (traffic.speed <= 1000)
            setState(State::Loading, waiting);
        else if ((m_work == Work::Stills) && (m_stillsMade > 0))
            setState(State::Loading, tr("Loading, %1 of %2").arg(QString::number(m_stillsMade), QString::number(m_stillCount)));
        else if (traffic.peers > 0)
            setState(State::Loading, tr("Loading, %1 from %2").arg(Utils::Misc::friendlyUnit(traffic.speed, true), sources));
        else
            setState(State::Loading, tr("Loading, %1").arg(Utils::Misc::friendlyUnit(traffic.speed, true)));
    }
}
