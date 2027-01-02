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
#include "naslibrary.h"

#include <algorithm>

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QThread>

#ifdef Q_OS_MACOS
#include <CoreFoundation/CoreFoundation.h>
#endif

#include "base/global.h"
#include "base/path.h"
#include "base/profile.h"
#include "base/settingsstorage.h"
#include "gui/pictures/sample.h"
#include "releaseinfo.h"

namespace
{
    const QString KEY_FOLDERS = u"Search/Dio/NasFolders"_s;
    const qint64 SMALLEST = 40LL * 1024 * 1024;     // anything below it is a trailer or a menu
    const qint64 STALE = 10 * 60;                   // seconds
    const qint64 AWAY = 20;
    const int AT_ONCE = 25;                         // files, between two times that the results are told

    Path cachePath()
    {
        return specialFolderLocation(SpecialFolder::Data) / Path(u"dio-nas-index.json"_s);
    }

    // What Mediawright has in its settings
    QStringList foldersOfMediawright()
    {
        QStringList folders;
#ifdef Q_OS_MACOS
        const CFStringRef app = CFSTR("app.mediawright.mac");
        CFPreferencesAppSynchronize(app);
        for (const CFStringRef key : {CFSTR("nasFolder"), CFSTR("tvFolder")})
        {
            const CFPropertyListRef value = CFPreferencesCopyAppValue(key, app);
            if (!value)
                continue;
            if (CFGetTypeID(value) == CFStringGetTypeID())
            {
                if (const QString folder = QString::fromCFString(static_cast<CFStringRef>(value)).trimmed(); !folder.isEmpty() && !folders.contains(folder))
                    folders.append(folder);
            }
            CFRelease(value);
        }
#endif
        return folders;
    }

    bool isStopping()
    {
        return QThread::currentThread()->isInterruptionRequested();
    }

    QString episodeTitle(const QString &show, const int season, const int episode)
    {
        return u"%1 S%2E%3"_s.arg(show).arg(season, 2, 10, QChar(u'0')).arg(episode, 2, 10, QChar(u'0'));
    }
}

NasLibrary *NasLibrary::instance()
{
    static NasLibrary *library = new NasLibrary;
    return library;
}

NasLibrary::NasLibrary()
    : QObject(qApp)
{
    load();
    // don't leave it running while the app closes
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]
    {
        if (m_worker && m_worker->isRunning())
        {
            m_worker->requestInterruption();
            m_worker->wait(8000);
        }
    });
}

QStringList NasLibrary::folders() const
{
    // A test copy has no business there. Each new build of it was a stranger to macOS, which asked Dio every time whether it may (Jan 1)
    if (const QString tests = qEnvironmentVariable("SHAREWRIGHT_TEST_DIR"); !tests.isEmpty())
        return QFileInfo::exists(tests + u"/nas"_s) ? QStringList(tests + u"/nas"_s) : QStringList();
    const QStringList own = SettingsStorage::instance()->loadValue<QStringList>(KEY_FOLDERS);
    return own.isEmpty() ? foldersOfMediawright() : own;
}

bool NasLibrary::isOwnChoice() const
{
    return !SettingsStorage::instance()->loadValue<QStringList>(KEY_FOLDERS).isEmpty();
}

void NasLibrary::setFolders(const QStringList &folders)
{
    SettingsStorage::instance()->storeValue(KEY_FOLDERS, folders);
    if (m_worker)
        m_worker->requestInterruption();
    m_updated = {};
    m_worker = nullptr;
    refresh();
}

bool NasLibrary::isReading() const
{
    return m_worker && m_worker->isRunning();
}

QList<PlexLibrary::Item> NasLibrary::items() const
{
    return m_items;
}

QString NasLibrary::statusText() const
{
    const QStringList all = folders();
    if (all.isEmpty())
        return tr("No NAS folder is set in Mediawright or here");

    int movies = 0;
    int episodes = 0;
    for (const PlexLibrary::Item &item : m_items)
        ++(item.episode ? episodes : movies);
    QString text = tr("%1 movies, %2 episodes").arg(QLocale().toString(movies), QLocale().toString(episodes));
    if (isReading())
        text += (m_left > 0) ? tr(", looking at %1 more").arg(m_left) : tr(", looking for new ones");
    else if (!m_away.isEmpty())
        text += tr(". The NAS isn't connected right now");
    return text;
}

void NasLibrary::refreshIfStale()
{
    // while the NAS is away it's asked for again soon
    if (!m_updated.isValid() || (m_updated.secsTo(QDateTime::currentDateTime()) > (m_away.isEmpty() ? STALE : AWAY)))
        refresh();
}

void NasLibrary::refresh()
{
    const QStringList all = folders();
    if (isReading() || (all.isEmpty() && m_files.isEmpty()))
        return;

    QThread *thread = QThread::create([this, all, known = m_files]
    {
        QStringList away;
        QHash<QString, Entry> files = findFiles(all, known, away);
        const auto tell = [this, &files, &away](const bool isFinal)
        {
            QMetaObject::invokeMethod(this, [this, files, away, isFinal, worker = QThread::currentThread()]
            {
                if (worker == m_worker)
                    take(files, away, isFinal);
            }, Qt::QueuedConnection);
        };

        QStringList unread;
        for (auto iter = files.cbegin(); iter != files.cend(); ++iter)
        {
            if (!iter->isRead)
                unread.append(iter.key());
        }
        unread.sort();
        if (!unread.isEmpty())
            tell(false);
        int count = 0;
        for (const QString &path : asConst(unread))
        {
            if (isStopping())
                return;
            readFile(path, files[path]);
            if ((++count % AT_ONCE) == 0)
                tell(false);
        }
        if (!isStopping())
            tell(true);
    });
    connect(thread, &QThread::finished, this, &NasLibrary::changed);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    m_worker = thread;
    thread->start(QThread::LowPriority);
    emit changed();
}

QHash<QString, NasLibrary::Entry> NasLibrary::findFiles(const QStringList &folders, const QHash<QString, Entry> &known, QStringList &away)
{
    static const QStringList kinds {u"*.mkv"_s, u"*.mp4"_s, u"*.m4v"_s, u"*.avi"_s, u"*.mov"_s, u"*.wmv"_s, u"*.ts"_s, u"*.m2ts"_s, u"*.iso"_s, u"*.mpg"_s, u"*.mpeg"_s, u"*.webm"_s};
    static const QRegularExpression other {u"/(extras?|featurettes?|trailers?|behind the scenes|deleted scenes|interviews?|scenes|shorts|samples?|@eadir|#recycle|\\.[^/]*)/|-(trailer|featurette|behindthescenes|deleted|interview|scene|short|sample)\\.[^./]*$"_s
        , QRegularExpression::CaseInsensitiveOption};
    QHash<QString, Entry> files;
    for (const QString &folder : folders)
    {
        if (!QDir(folder).exists())
        {
            // it's still there when the NAS is back
            away.append(folder);
            for (auto iter = known.cbegin(); iter != known.cend(); ++iter)
            {
                if (iter.key().startsWith(folder + u'/'))
                    files.insert(iter.key(), *iter);
            }
            continue;
        }
        QDirIterator iter {folder, kinds, QDir::Files, QDirIterator::Subdirectories};
        while (iter.hasNext() && !isStopping())
        {
            const QFileInfo info = iter.nextFileInfo();
            const QString path = info.filePath();
            if (info.fileName().startsWith(u'.') || other.match(path.mid(folder.size())).hasMatch() || (info.size() < SMALLEST))
                continue;
            Entry entry {.size = info.size(), .time = info.lastModified().toSecsSinceEpoch()};
            if (const auto before = known.constFind(path); (before != known.cend()) && before->isRead && (before->size == entry.size) && (before->time == entry.time))
                entry = *before;
            files.insert(path, entry);
        }
    }
    return files;
}

void NasLibrary::readFile(const QString &path, Entry &entry)
{
    entry.isRead = true;
    const ReleaseInfo name = parseRelease(QFileInfo(path).completeBaseName());
    entry.resolution = name.resolution;
    entry.hdr = name.hdr;
    entry.sourceTier = name.sourceTier();

    const QString program = Sample::ffprobe();
    if (program.isEmpty())
        return;
    QProcess process;
    process.start(program, {u"-v"_s, u"error"_s, u"-probesize"_s, u"1000000"_s, u"-analyzeduration"_s, u"500000"_s, u"-select_streams"_s, u"v:0"_s
        , u"-show_entries"_s, u"stream=width,height,color_transfer:stream_side_data=dv_profile,side_data_type:format=duration"_s, u"-of"_s, u"json"_s, path}, QIODevice::ReadOnly);
    // a NAS that has to wake up first takes its time
    for (int i = 0; (i < 300) && !process.waitForFinished(200); ++i)
    {
        if ((process.state() == QProcess::NotRunning) || isStopping())
            break;
    }
    if (process.state() != QProcess::NotRunning)
    {
        process.kill();
        process.waitForFinished(2000);
        entry.isRead = false;       // the next time, then
        return;
    }

    const QJsonObject all = QJsonDocument::fromJson(process.readAllStandardOutput()).object();
    const QJsonObject stream = all[u"streams"].toArray().at(0).toObject();
    const int width = stream[u"width"].toInt();
    const int height = stream[u"height"].toInt();
    if (width <= 0)
        return;
    // films are cut to different shapes, so one of the two is enough
    entry.resolution = ((width >= 3000) || (height >= 1700)) ? 2160 : ((width >= 1700) || (height >= 900)) ? 1080 : ((width >= 1200) || (height >= 650)) ? 720 : 480;
    const QString transfer = stream[u"color_transfer"].toString();
    int hdr = ((transfer == u"smpte2084") || (transfer == u"arib-std-b67")) ? 1 : 0;
    for (const QJsonValue &side : stream[u"side_data_list"].toArray())
    {
        if (side.toObject().contains(u"dv_profile"))
            hdr = 3;
    }
    entry.hdr = std::max(hdr, ((name.hdr == 2) ? 2 : 0));       // HDR10+ only the name can tell
    if (name.source < 0)
    {
        // nobody says what it was made from. As much as this is only on a disc
        const double seconds = all[u"format"].toObject()[u"duration"].toString().toDouble();
        const double rate = (seconds > 60) ? (static_cast<double>(entry.size) * 8 / seconds / 1000) : 0;
        entry.sourceTier = (((entry.resolution >= 2160) && (rate >= 35000)) || ((entry.resolution == 1080) && (rate >= 18000))) ? 3 : 2;
    }
}

// "Movies/Boyhood (2014)/Boyhood (2014).mkv", "TV Shows/Chernobyl (2019)/Season 01/Chernobyl (2019) - S01E01 - 1 23 45.mkv", or as it was released
bool NasLibrary::makeItem(const QString &path, const QStringList &folders, const Entry &entry, QList<PlexLibrary::Item> &items)
{
    static const QRegularExpression named {u"^(.+?)[ ._]*[(\\[]((?:19|20)\\d\\d)[)\\]]"_s};
    static const QRegularExpression numbered {u"(?<![a-z0-9])s(\\d{1,2})[ ._-]*e(\\d{1,3})(?:[ ._-]*(?:-|e|-e)(\\d{1,3}))?(?![0-9])|(?<![a-z0-9])(\\d{1,2})x(\\d{2,3})(?![0-9])"_s, QRegularExpression::CaseInsensitiveOption};
    const QString base = QFileInfo(path).completeBaseName();
    QString inside = path;
    for (const QString &folder : folders)
    {
        if (path.startsWith(folder + u'/'))
            inside = path.mid(folder.size() + 1);
    }
    const QStringList steps = inside.split(u'/');

    PlexLibrary::Item item;
    item.quality = {.resolution = entry.resolution, .hdr = entry.hdr, .sourceTier = entry.sourceTier};
    item.files = {normalizeTitle(base)};
    const ReleaseInfo release = parseRelease(base);
    if (const QRegularExpressionMatch match = numbered.match(base); match.hasMatch())
    {
        QString show = base.left(match.capturedStart());
        // the folder right below the first one is the show's
        if ((steps.size() > 1) && !steps.first().startsWith(u"season", Qt::CaseInsensitive))
            show = steps.first();
        if (const QRegularExpressionMatch year = named.match(show); year.hasMatch())
        {
            show = year.captured(1);
            item.year = year.captured(2).toInt();
        }
        item.episode = true;
        item.title = normalizeTitle(show);
        item.season = (match.captured(1).isEmpty() ? match.captured(4) : match.captured(1)).toInt();
        const int first = (match.captured(2).isEmpty() ? match.captured(5) : match.captured(2)).toInt();
        const int last = std::clamp(match.captured(3).toInt(), first, (first + 9));
        if (item.title.isEmpty())
            return false;
        for (int number = first; number <= last; ++number)
        {
            item.number = number;
            item.displayTitle = episodeTitle(show.trimmed(), item.season, number);
            items.append(item);
        }
        return true;
    }

    for (const QString &name : {base, ((steps.size() > 1) ? steps[steps.size() - 2] : QString())})
    {
        if (const QRegularExpressionMatch match = named.match(name); match.hasMatch())
        {
            item.title = normalizeTitle(match.captured(1));
            item.year = match.captured(2).toInt();
            item.displayTitle = u"%1 (%2)"_s.arg(match.captured(1).trimmed(), match.captured(2));
            items.append(item);
            return true;
        }
    }
    item.title = release.title;
    item.year = release.year;
    item.displayTitle = base;
    items.append(item);
    return true;
}

void NasLibrary::take(const QHash<QString, Entry> &files, const QStringList &away, const bool isFinal)
{
    const QStringList all = folders();
    m_files = files;
    m_away = away;
    m_left = 0;
    m_items.clear();
    for (auto iter = m_files.cbegin(); iter != m_files.cend(); ++iter)
    {
        if (iter->isRead)
            makeItem(iter.key(), all, *iter, m_items);
        else
            ++m_left;
    }
    if (isFinal)
        m_updated = QDateTime::currentDateTime();
    save();
    emit changed();
}

void NasLibrary::load()
{
    QFile file {cachePath().data()};
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject all = QJsonDocument::fromJson(file.readAll()).object();
    QHash<QString, Entry> files;
    for (auto iter = all.constBegin(); iter != all.constEnd(); ++iter)
    {
        const QJsonArray e = iter.value().toArray();
        files.insert(iter.key(), {.size = e.at(0).toInteger(), .time = e.at(1).toInteger(), .isRead = true, .resolution = e.at(2).toInt(), .hdr = e.at(3).toInt(), .sourceTier = e.at(4).toInt()});
    }
    const QStringList folderList = folders();
    m_files = files;
    for (auto iter = m_files.cbegin(); iter != m_files.cend(); ++iter)
        makeItem(iter.key(), folderList, *iter, m_items);
}

void NasLibrary::save() const
{
    QJsonObject all;
    for (auto iter = m_files.cbegin(); iter != m_files.cend(); ++iter)
    {
        if (iter->isRead)
            all[iter.key()] = QJsonArray {iter->size, iter->time, iter->resolution, iter->hdr, iter->sourceTier};
    }
    QSaveFile file {cachePath().data()};
    if (file.open(QIODevice::WriteOnly) && (file.write(QJsonDocument(all).toJson(QJsonDocument::Compact)) >= 0))
        file.commit();
}
