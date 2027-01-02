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
#include "pictures.h"

#ifdef Q_OS_MACOS
#include <sys/sysctl.h>
#endif

#include <algorithm>
#include <memory>
#include <utility>

#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include "base/addtorrentmanager.h"
#include "base/bittorrent/downloadpriority.h"
#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/bittorrent/torrentdescriptor.h"
#include "base/global.h"
#include "base/logger.h"
#include "base/net/downloadmanager.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/search/searchpluginmanager.h"
#include "base/utils/compare.h"
#include "base/utils/foreignapps.h"
#include "base/utils/fs.h"
#include "chromereader.h"
#include "pagefinder.h"
#include "picturerow.h"
#include "sample.h"

using namespace std::chrono_literals;
using BitTorrent::TorrentID;

namespace
{
    const int MOST_PAGES = 8;               // read at the same time
    const int MOST_PER_SITE = 2;
    const int MOST_FETCHED = 6;
    const qint64 LARGEST_PICTURE = 15 * 1024 * 1024;
    const int SMALL_SIDE = 480;
    const int STILLS = 6;
    const int MOST_STILL_MAKERS = 3;        // by themselves. The ones that somebody asked for don't wait
    const auto LONGEST_ASKED = 120s;
    const int MOST_LOOKED_AT = 4;           // pages of the same download
    const auto LONGEST_READ = 40s;          // each

    // Nobody outside gets to make this computer ask something of the router
    bool isOutside(const QUrl &url)
    {
        if ((url.scheme() != u"https") && (url.scheme() != u"http"))
            return false;
        static const QStringList testSites = qEnvironmentVariable("SHAREWRIGHT_TEST_SITE").split(u',', Qt::SkipEmptyParts);
        if (testSites.contains(url.authority()))
            return true;
        const QString host = url.host().toLower();
        if (host.isEmpty() || !host.contains(u'.') || host.endsWith(u".local") || host.endsWith(u".lan") || host.endsWith(u".home") || host.endsWith(u".internal"))
            return QHostAddress(host).isGlobal();
        const QHostAddress address {host};
        return address.isNull() || address.isGlobal();
    }

    QList<Picture> fromJson(const QJsonArray &array)
    {
        QList<Picture> pictures;
        for (const QJsonValue &value : array)
        {
            const QJsonArray p = value.toArray();
            if (const QString small = p.at(0).toString(); isOutside(QUrl(small)) || small.startsWith(u"file:"))
                pictures.append({.small = small, .big = p.at(1).toString(), .via = p.at(2).toString()});
        }
        return pictures;
    }

    QJsonArray toJson(const QList<Picture> &pictures)
    {
        QJsonArray array;
        for (const Picture &p : pictures)
            array.append(QJsonArray {p.small, p.big, p.via});
        return array;
    }

    QStringList strings(const QJsonValue &value)
    {
        QStringList list;
        for (const QJsonValue &v : value.toArray())
            list.append(v.toString());
        return list;
    }

    bool isSound(const QString &name)
    {
        static const QRegularExpression pattern {u"\\.(mp3|flac|m4a|aac|ogg|oga|opus|wav|wma|ape|alac|aiff?|wv|dsf|dff|m4b)$"_s, QRegularExpression::CaseInsensitiveOption};
        return pattern.match(name).hasMatch();
    }

    bool isVideo(const QString &name)
    {
        static const QRegularExpression pattern {u"\\.(mkv|mp4|avi|m4v|mov|wmv|ts|m2ts|mts|m2t|webm|flv|f4v|mpe?g|vob|evo|tp|ogv|divx|rm|rmvb|asf|3gp|mk3d)$"_s, QRegularExpression::CaseInsensitiveOption};
        return pattern.match(name).hasMatch();
    }

    bool isArchive(const QString &name)
    {
        static const QRegularExpression pattern {u"\\.(zip|rar|[r-s]\\d\\d|zip\\.\\d{3})$"_s, QRegularExpression::CaseInsensitiveOption};
        return pattern.match(name).hasMatch();
    }

    // The torrent's own picture files: covers first, then screenshots, then the rest; -1 for the uploader's own advertising
    int pictureRank(const QString &path, const bool isMusic)
    {
        static const QRegularExpression picture {u"\\.(jpe?g|png|webp)$"_s, QRegularExpression::CaseInsensitiveOption};
        static const QRegularExpression advertising {u"(www[ ._]|rarbg|\\byts\\b|yify|torrent|download|visit|join us|telegram|logo|banner|\\bread ?me\\b|\\bqr\\b)"_s
            , QRegularExpression::CaseInsensitiveOption};
        static const QRegularExpression cover {u"(^|[ ._\\-(])(cover|folder|front|poster|albumart(small|_large)?)([ ._\\-)]|$)"_s, QRegularExpression::CaseInsensitiveOption};
        static const QRegularExpression shot {u"(screens?|screenshots?|snapshots?|shots?|scr)([ ._\\-/\\\\0-9]|$)"_s, QRegularExpression::CaseInsensitiveOption};
        static const QRegularExpression back {u"(back|inlay|booklet|scan|disc|\\bcd ?\\d|matrix|tray|spine|obi)"_s, QRegularExpression::CaseInsensitiveOption};
        if (!picture.match(path).hasMatch())
            return -1;
        const QString name = path.section(u'/', -1);
        if (advertising.match(name).hasMatch())
            return -1;
        if (cover.match(name.section(u'.', 0, -2)).hasMatch())
            return 0;
        if (shot.match(path).hasMatch())
            return 1;
        return (isMusic && back.match(name).hasMatch()) ? 3 : 2;
    }

    bool looksLikeAPicture(const QSize &size)
    {
        if ((size.width() < 100) || (size.height() < 60) || ((static_cast<qint64>(size.width()) * size.height()) > 150'000'000))
            return false;
        const double shape = static_cast<double>(size.width()) / size.height();
        return (shape < 5) && (shape > 0.2);
    }

    // One plain color all over, like the black first and last seconds of a film
    bool isEmpty(const QImage &image)
    {
        const QImage tiny = image.scaled(24, 24, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);
        int least = 255;
        int most = 0;
        for (int y = 0; y < tiny.height(); ++y)
        {
            for (int x = 0; x < tiny.width(); ++x)
            {
                const int gray = qGray(tiny.pixel(x, y));
                least = std::min(least, gray);
                most = std::max(most, gray);
            }
        }
        return (most - least) < 10;
    }

    // The black bars of a wide film in an ordinary frame are cut off its stills. A dark scene has more black than its bars, but not as
    // much above as below
    QRect withoutBars(const QImage &image)
    {
        const QImage gray = image.convertToFormat(QImage::Format_Grayscale8);
        const int width = gray.width();
        const int height = gray.height();
        const auto isRowBlack = [&gray, width](const int y)
        {
            const uchar *line = gray.constScanLine(y);
            for (int x = 0; x < width; x += 3)
            {
                if (line[x] > 25)
                    return false;
            }
            return true;
        };
        const auto isColumnBlack = [&gray, height](const int x)
        {
            for (int y = 0; y < height; y += 3)
            {
                if (gray.constScanLine(y)[x] > 25)
                    return false;
            }
            return true;
        };
        // how wide they are on both sides, when there are some
        const auto bars = [](const int length, const int most, const auto &isBlack)
        {
            int first = 0;
            while ((first < most) && isBlack(first))
                ++first;
            int last = 0;
            while ((last < most) && isBlack(length - 1 - last))
                ++last;
            const int both = std::min(first, last);
            return ((first < most) && (last < most) && (std::abs(first - last) <= (length / 60)) && (both > (length / 80))) ? (both + 1 + (length / 320)) : 0;
        };
        const int y = bars(height, (height / 3), isRowBlack);
        const int x = bars(width, (width / 4), isColumnBlack);
        return image.rect().adjusted(x, y, -x, -y);
    }

    bool isStill(const QString &name)
    {
        return name.startsWith(u"auto-") || name.contains(u"-still");
    }

    void deleteAllBut(const Path &folder, const QSet<QString> &needed)
    {
        for (const QString &name : asConst(QDir(folder.data()).entryList(QDir::Files)))
        {
            if (!needed.contains(name))
                QFile::remove((folder / Path(name)).data());
        }
    }

    // Checks what came, keeps the original (unless it already is where it belongs) and makes the small one
    bool prepare(const QByteArray &data, const Path &original, const Path &small)
    {
        QByteArray bytes = data;
        if (bytes.isEmpty())
        {
            QFile file {original.data()};
            if (!file.open(QIODevice::ReadOnly) || (file.size() > (4 * LARGEST_PICTURE)))
                return false;
            bytes = file.readAll();
            file.close();
            if (isStill(original.filename()))
            {
                const QImage still = QImage::fromData(bytes);
                if (const QRect part = withoutBars(still); part != still.rect())
                {
                    QSaveFile cut {original.data()};
                    if (cut.open(QIODevice::WriteOnly) && still.copy(part).save(&cut, "JPG", 90) && cut.commit() && file.open(QIODevice::ReadOnly))
                        bytes = file.readAll();
                }
            }
        }

        QBuffer buffer {&bytes};
        buffer.open(QIODevice::ReadOnly);
        QImageReader reader {&buffer};
        reader.setDecideFormatFromContent(true);
        reader.setAutoTransform(true);
        const QSize size = reader.size();
        if (size.isValid() && !looksLikeAPicture(size))
            return false;
        if (size.isValid() && ((size.width() > SMALL_SIDE) || (size.height() > SMALL_SIDE)))
            reader.setScaledSize(size.scaled(SMALL_SIDE, SMALL_SIDE, Qt::KeepAspectRatio));
        QImage image = reader.read();
        if (image.isNull() || (!size.isValid() && !looksLikeAPicture(image.size())))
            return false;
        if ((image.width() > SMALL_SIDE) || (image.height() > SMALL_SIDE))
            image = image.scaled(SMALL_SIDE, SMALL_SIDE, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (image.hasAlphaChannel())
        {
            QImage solid {image.size(), QImage::Format_RGB32};
            solid.fill(Qt::white);
            QPainter(&solid).drawImage(0, 0, image);
            image = solid;
        }
        if (isEmpty(image))
            return false;

        if (!data.isEmpty())
        {
            QSaveFile file {original.data()};
            if (!file.open(QIODevice::WriteOnly) || (file.write(data) != data.size()) || !file.commit())
                return false;
        }
        QSaveFile file {small.data()};
        return file.open(QIODevice::WriteOnly) && image.save(&file, "JPG", 82) && file.commit();
    }
}

Pictures *Pictures::m_instance = nullptr;

void Pictures::initInstance(AddTorrentManager *addTorrentManager)
{
    if (!m_instance)
        m_instance = new Pictures(addTorrentManager);
}

void Pictures::freeInstance()
{
    delete m_instance;
    m_instance = nullptr;
}

Pictures *Pictures::instance()
{
    return m_instance;
}

Pictures::Pictures(AddTorrentManager *addTorrentManager, QObject *parent)
    : QObject(parent)
    , m_addTorrentManager {addTorrentManager}
    , m_storeEnabled {u"Dio/Pictures"_s}
    , m_storeArtwork {u"Dio/MatchArtwork"_s}
    , m_storeSearchStills {u"Dio/SearchStills"_s}
    , m_folder {specialFolderLocation(SpecialFolder::Cache) / Path(u"pictures"_s)}
    , m_restTimer {new QTimer(this)}
    , m_pixmaps {roomForPixmaps()}
    , m_lookTimer {new QTimer(this)}
    , m_saveTimer {new QTimer(this)}
{
    m_pool.setMaxThreadCount(3);
    Utils::Fs::mkpath(m_folder);
    load();
    QTimer::singleShot(4s, this, [this]
    {
        const QList<TorrentPictures> entries = m_torrents.values();
        for (const TorrentPictures &entry : entries)
            checkStandIns(entry.fromPage);
    });
    QSet<QString> needed = neededFiles();
    if (SettingValue<bool> isCut {u"Dio/StillsWithoutBars"_s}; !isCut.get(false))
    {
        // the ones from before are looked at once more, when they're needed
        for (const auto &entry : asConst(m_torrents))
        {
            for (const QString &still : entry.stills)
                needed.remove(fileName(QUrl::fromLocalFile((m_folder / Path(still)).data()).toString()) + u".s.jpg");
        }
        isCut = true;
    }
    // what a search left behind, should it not have ended the usual way
    deleteAllBut(m_folder, needed);

    m_restTimer->setSingleShot(true);
    connect(m_restTimer, &QTimer::timeout, this, &Pictures::readNext);

    auto *chrome = ChromeReader::instance();
    connect(chrome, &ChromeReader::pageRead, this, &Pictures::readGiven);
    connect(chrome, &ChromeReader::pageFailed, this, [this](const QString &page)
    {
        m_pages[page].state = Page::Failed;
        emit pageChanged(page);
    });
    connect(chrome, &ChromeReader::siteAsks, this, [this](const QString &site)
    {
        QStringList changed;
        for (auto iter = m_pages.begin(); iter != m_pages.end(); ++iter)
        {
            if (((iter->state == Page::Unknown) || (iter->state == Page::Waiting)) && (QUrl(iter.key()).host() == site))
            {
                iter->state = Page::Asks;
                changed.append(iter.key());
            }
        }
        for (const QString &page : asConst(changed))
            emit pageChanged(page);
    });
    connect(this, &Pictures::pageChanged, this, &Pictures::pageArrived, Qt::QueuedConnection);
    m_saveTimer->setSingleShot(true);
    connect(m_saveTimer, &QTimer::timeout, this, &Pictures::save);
    connect(m_lookTimer, &QTimer::timeout, this, &Pictures::lookAgain);
    m_lookTimer->start(5s);

    auto *session = BitTorrent::Session::instance();
    connect(session, &BitTorrent::Session::torrentMetadataReceived, this, &Pictures::consider);
    connect(session, &BitTorrent::Session::torrentFinished, this, &Pictures::consider);
    connect(session, &BitTorrent::Session::torrentStarted, this, &Pictures::consider);
    connect(session, &BitTorrent::Session::torrentAboutToBeRemoved, this, [this](const BitTorrent::Torrent *torrent) { forget(torrent->id()); });
    connect(session, &BitTorrent::Session::torrentsLoaded, this, [this](const QList<BitTorrent::Torrent *> &torrents)
    {
        for (BitTorrent::Torrent *torrent : torrents)
            consider(torrent);
    });
    connect(addTorrentManager, &AddTorrentManager::torrentAdded, this, [this](const QString &source, BitTorrent::Torrent *torrent)
    {
        Origin origin = m_sources.take(source);
        if (origin.page.isEmpty() && origin.with.isEmpty())
            origin = m_sources.take(torrent->id().toString());
        if (!origin.with.isEmpty())
            m_torrents[torrent->id()].with = origin.with;
        setPageOf(torrent, origin.page);
    });
    for (BitTorrent::Torrent *torrent : asConst(session->torrents()))
        consider(torrent);
}

Pictures::~Pictures()
{
    if (m_saveTimer->isActive())
        save();
    qDeleteAll(std::exchange(m_stillMakers, {}));
    for (const LookUp &lookUp : asConst(m_lookUps))
        delete lookUp.finder;
    if (m_reader)
    {
        m_reader->disconnect(this);
        m_reader->closeWriteChannel();
        m_reader->kill();
        m_reader->waitForFinished(1000);
    }
    m_pool.clear();
    m_pool.waitForDone();
    // pictures of search results only last as long as their search
    deleteAllBut(m_folder, neededFiles());
}

bool Pictures::isEnabled() const
{
    return m_storeEnabled.get(true);
}

void Pictures::setEnabled(const bool enabled)
{
    if (enabled == isEnabled())
        return;
    m_storeEnabled = enabled;
    if (enabled)
    {
        for (BitTorrent::Torrent *torrent : asConst(BitTorrent::Session::instance()->torrents()))
            consider(torrent);
        readNext();
    }
    else
    {
        m_toFetch.clear();
        m_queued.clear();
        m_stillQueue.clear();
        qDeleteAll(std::exchange(m_stillMakers, {}));
        m_stillsAsked.clear();
    }
    emit switched();
}

bool Pictures::isArtworkEnabled() const
{
    return m_storeArtwork.get(true);
}

void Pictures::setArtworkEnabled(const bool enabled)
{
    if (enabled == isArtworkEnabled())
        return;
    m_storeArtwork = enabled;
    for (BitTorrent::Torrent *torrent : asConst(BitTorrent::Session::instance()->torrents()))
        consider(torrent);
    emit switched();
}

bool Pictures::areSearchStillsEnabled() const
{
    return m_storeSearchStills.get(true);
}

void Pictures::setSearchStillsEnabled(const bool enabled)
{
    if (enabled == areSearchStillsEnabled())
        return;
    m_storeSearchStills = enabled;
    emit switched();
}

// ---- The script

void Pictures::ask(const QJsonObject &question)
{
    if (!m_reader)
    {
        if ((m_readerCrashes >= 3) || !Utils::ForeignApps::pythonInfo().isValid())
            return;
        auto *plugins = SearchPluginManager::instance();        // puts the script in place, too
        m_reader = new QProcess(this);
        m_reader->setProcessEnvironment(plugins->proxyEnvironment());
#ifdef Q_OS_UNIX
        m_reader->setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
#endif
        connect(m_reader, &QProcess::readyReadStandardOutput, this, &Pictures::readAnswers);
        connect(m_reader, &QProcess::finished, this, [this]
        {
            const QString why = QString::fromUtf8(m_reader->readAllStandardError()).trimmed().right(300);
            LogMsg(tr("The part that reads pages for pictures stopped. Reason: \"%1\"").arg(why), Log::WARNING);
            m_reader->deleteLater();
            m_reader = nullptr;
            m_answers.clear();
            ++m_readerCrashes;
            const QSet<QString> lost = m_reading;
            m_reading.clear();
            for (const QString &page : lost)
                m_pages[page].state = Page::Unknown;
            for (const QString &key : std::exchange(m_abouts, {}))
                emit aboutKnown(key, {}, false);
            m_restTimer->start(2s);
        });
        const Path script = SearchPluginManager::engineLocation() / Path(u"dio_details.py"_s);
        m_reader->start(Utils::ForeignApps::pythonInfo().executablePath.data(), {Utils::ForeignApps::PYTHON_ISOLATE_MODE_FLAG
            , Utils::ForeignApps::PYTHON_UTF8_MODE_FLAG, script.data(), u"--serve"_s});
    }
    m_reader->write(QJsonDocument(question).toJson(QJsonDocument::Compact) + '\n');
}

void Pictures::askAbout(const QString &key, const QString &name, const QString &kind, const QStringList &files)
{
    m_abouts.insert(key);
    ask({{u"do"_s, u"about"_s}, {u"key"_s, key}, {u"name"_s, name}, {u"kind"_s, kind}, {u"files"_s, QJsonArray::fromStringList(files)}});
    if (!m_reader)
    {
        m_abouts.remove(key);
        QTimer::singleShot(0, this, [this, key] { emit aboutKnown(key, {}, false); });
    }
}

void Pictures::askWorks(const QString &person)
{
    ask({{u"do"_s, u"works"_s}, {u"key"_s, person}});
}

void Pictures::readAnswers()
{
    m_answers += m_reader->readAllStandardOutput();
    for (qsizetype end = m_answers.indexOf('\n'); end >= 0; end = m_answers.indexOf('\n'))
    {
        const QByteArray line = m_answers.left(end);
        m_answers.remove(0, (end + 1));
        if (const QJsonObject answer = QJsonDocument::fromJson(line).object(); !answer.isEmpty())
            handleAnswer(answer);
    }
}

void Pictures::handleAnswer(const QJsonObject &answer)
{
    const QString what = answer[u"do"].toString();
    const bool isGood = answer[u"ok"].toBool();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();

    if (what == u"page")
    {
        const QString page = answer[u"url"].toString();
        m_reading.remove(page);
        PageInfo &info = m_pages[page];
        if (isGood)
        {
            info.state = Page::Read;
            // stills that were taken in the meantime stay
            QList<Picture> pictures = fromJson(answer[u"pictures"].toArray());
            for (const Picture &p : asConst(info.pictures))
            {
                if (p.small.startsWith(u"file:"))
                    pictures.append(p);
            }
            info.pictures = pictures;
            info.details = answer;
            info.details.remove(u"pictures"_s);
            emit pageRead(page, answer);
        }
        else if (answer[u"check"].toBool())
        {
            // your own browser may be let in
            const QString site = QUrl(page).host();
            m_asking.insert(site);
            info.state = ChromeReader::instance()->canRead(site) ? Page::Unknown : Page::Asks;
        }
        else if (answer.contains(u"later"))
        {
            info.state = (++info.rests < 5) ? Page::Unknown : Page::Failed;
            m_resting[QUrl(page).host()] = now + (answer[u"later"].toInt(60) * 1000);
        }
        else
        {
            info.state = Page::Failed;
        }
        emit pageChanged(page);
        const QList<Picture> pictures = m_pages.value(page).pictures;
        QTimer::singleShot(0, this, [this, pictures] { checkStandIns(pictures); });
        const QJsonObject uploader = MoreFrom::Uploader {.name = answer[u"uploader"].toString(), .page = answer[u"uploaderUrl"].toString(), .site = MoreFrom::Uploader::siteOf(page)}.toJson();
        for (auto iter = m_torrents.begin(); iter != m_torrents.end(); ++iter)
        {
            if ((iter->page == page) && isGood)
            {
                iter->fromPage = pictures;
                addUploader(*iter, uploader);
                changed(iter.key());
            }
        }
        // the ones that waited for it
        for (BitTorrent::Torrent *torrent : asConst(BitTorrent::Session::instance()->torrents()))
        {
            if (m_torrents.value(torrent->id()).page == page)
                consider(torrent);
        }
        readNext();
    }
    else if (what == u"full")
    {
        const QString small = answer[u"small"].toString();
        if (isGood && isOutside(QUrl(answer[u"big"].toString())))
            m_bigTries[small].prepend(answer[u"big"].toString());
        tryBig(small);
    }
    else if (what == u"about")
    {
        const QString key = answer[u"key"].toString();
        m_abouts.remove(key);
        // it's an error when the services couldn't be asked, not when they don't know it
        emit aboutKnown(key, answer[u"about"].toObject(), (isGood || !answer.contains(u"error")));
    }
    else if (what == u"works")
    {
        emit worksKnown(answer[u"key"].toString(), answer[u"works"].toArray());
    }
    else if (what == u"art")
    {
        const TorrentID id = TorrentID::fromString(answer[u"key"].toString());
        if (const auto iter = m_torrents.find(id); iter != m_torrents.end())
        {
            iter->artwork = isGood ? answer[u"picture"].toString() : QString();
            changed(id);
        }
    }
}

void Pictures::readPages(const QObject *who, const QStringList &pages, const bool isInFront)
{
    if (!m_wanted.contains(who) && (who != this))
        connect(who, &QObject::destroyed, this, [this, who] { m_wanted.remove(who); });
    m_wanted[who] = {.pages = pages, .isInFront = isInFront};
    readNext();
}

void Pictures::readNext()
{
    if (!isEnabled())
        return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QHash<QString, int> perSite;
    for (const QString &page : asConst(m_reading))
        ++perSite[QUrl(page).host()];

    QStringList inOrder;
    for (const bool isInFront : {true, false})
    {
        for (const Wanted &wanted : asConst(m_wanted))
        {
            if (wanted.isInFront == isInFront)
                inOrder += wanted.pages;
        }
    }

    qint64 soonest = 0;
    auto *chrome = ChromeReader::instance();
    QHash<QString, bool> chromeReads;
    QStringList forChrome;
    for (const QString &page : asConst(inOrder))
    {
        PageInfo &info = m_pages[page];
        if (const Page state = pageState(page); ((state != Page::Unknown) && (state != Page::Waiting)) || m_reading.contains(page))
            continue;
        const QUrl url {page};
        if (!isOutside(url))
        {
            info.state = Page::Failed;
            continue;
        }
        const QString site = url.host();
        if (m_asking.contains(site))
        {
            if (!chromeReads.contains(site))
                chromeReads[site] = chrome->canRead(site);
            if (chromeReads.value(site))
            {
                forChrome.append(page);
                continue;
            }
            info.state = Page::Asks;
            emit pageChanged(page);
            continue;
        }
        if (const qint64 until = m_resting.value(site); until > now)
        {
            soonest = (soonest == 0) ? until : std::min(soonest, until);
            continue;
        }
        if ((m_reading.size() >= MOST_PAGES) || (perSite[site] >= MOST_PER_SITE))
            continue;
        ++perSite[site];
        info.state = Page::Waiting;
        m_reading.insert(page);
        ask({{u"do"_s, u"page"_s}, {u"url"_s, page}});
        if (!m_reader)
        {
            // no Python, so nothing to read with
            m_reading.remove(page);
            info.state = Page::Failed;
        }
    }
    chrome->setWanted(forChrome);
    if (soonest > 0)
        m_restTimer->start(static_cast<int>(soonest - now) + 200);
}

Pictures::Page Pictures::pageState(const QString &page) const
{
    const auto iter = m_pages.constFind(page);
    if (iter == m_pages.cend())
        return Page::Unknown;
    // there may be a way now that wasn't there the last time
    if ((iter->state == Page::Asks) && ChromeReader::instance()->canRead(QUrl(page).host()))
        return Page::Unknown;
    return iter->state;
}

void Pictures::startAfresh()
{
    ChromeReader::instance()->startAfresh();
}

bool Pictures::isAsking(const QString &page) const
{
    return m_asking.contains(QUrl(page).host());
}

QJsonObject Pictures::pageDetails(const QString &page) const
{
    return m_pages.value(page).details;
}

// Stills say more than what somebody chose for the page, so they come first
QList<Picture> Pictures::ofPage(const QString &page) const
{
    QList<Picture> pictures = m_pages.value(page).pictures;
    pictures.removeIf([this](const Picture &p) { return m_missing.contains(p.small); });
    std::ranges::stable_partition(pictures, [](const Picture &p) { return p.small.startsWith(u"file:"); });
    return pictures;
}

void Pictures::setPage(const QString &page, const QJsonArray &pictures)
{
    PageInfo &info = m_pages[page];
    info.state = Page::Read;
    QList<Picture> all = fromJson(pictures);
    for (const Picture &p : asConst(info.pictures))
    {
        if (p.small.startsWith(u"file:"))
            all.append(p);
    }
    info.pictures = all;
    emit pageChanged(page);
    for (auto iter = m_torrents.begin(); iter != m_torrents.end(); ++iter)
    {
        if (iter->page == page)
        {
            iter->fromPage = all;
            changed(iter.key());
        }
    }
    QTimer::singleShot(0, this, [this, all] { checkStandIns(all); });
}

void Pictures::readGiven(const QString &page, const QString &html)
{
    if (!isEnabled() || html.isEmpty() || m_reading.contains(page) || !ofPage(page).isEmpty())
        return;

    m_reading.insert(page);
    m_pages[page].state = Page::Waiting;
    ask({{u"do"_s, u"page"_s}, {u"url"_s, page}, {u"html"_s, html}});
    if (!m_reader)
    {
        m_reading.remove(page);
        m_pages[page].state = Page::Failed;
    }
}

void Pictures::takeGiven(const QString &address, const QByteArray &data)
{
    if (!isEnabled() || !isOutside(QUrl(address)) || data.isEmpty() || (data.size() > LARGEST_PICTURE) || m_fetching.contains(address) || !smallFile(address).isEmpty())
        return;
    if (m_queued.remove(address))
        m_toFetch.removeOne(address);
    m_missing.remove(address);
    m_fetching.insert(address);
    store(address, data, (m_folder / Path(fileName(address) + u".img"_s)));
}

void Pictures::setStills(const QString &page, const QList<Path> &files)
{
    PageInfo &info = m_pages[page];
    QStringList had;
    info.pictures.removeIf([&had](const Picture &p)
    {
        const bool isStill = p.small.startsWith(u"file:");
        if (isStill)
            had.append(p.small);
        return isStill;
    });
    for (const Path &file : files)
    {
        const QString address = QUrl::fromLocalFile(file.data()).toString();
        info.pictures.append({.small = address, .big = {}, .via = {}});
        if (!had.contains(address))
            fetch(address);
    }
    emit pageChanged(page);
}

Path Pictures::stillFolder() const
{
    return m_folder;
}

void Pictures::forgetPages(const QStringList &pages)
{
    QSet<QString> addresses;
    for (const QString &page : pages)
    {
        const PageInfo info = m_pages.take(page);
        for (const Picture &p : info.pictures)
        {
            addresses.insert(p.small);
            if (const QString big = m_bigFound.value(p.small); !big.isEmpty())
                addresses.insert(big);
        }
    }
    deleteUnused(addresses);
}

void Pictures::forgetSearches()
{
    m_pages.clear();
    m_sources.clear();
    m_toFetch.clear();
    m_queued.clear();
    m_missing.clear();
    m_contents.clear();
    m_bigFound.clear();
    m_pixmaps.clear();
    // after what is being written right now
    m_pool.start([folder = m_folder, needed = neededFiles()] { deleteAllBut(folder, needed); });
}

void Pictures::deleteUnused(const QSet<QString> &addresses)
{
    if (addresses.isEmpty())
        return;
    const QSet<QString> needed = neededFiles();
    QSet<QString> shown;
    for (const PageInfo &info : asConst(m_pages))
    {
        for (const Picture &p : info.pictures)
            shown.insert(p.small);
    }
    QStringList files;
    for (const QString &address : addresses)
    {
        const QString name = fileName(address);
        if (shown.contains(address) || needed.contains(name + u".s.jpg"_s))
            continue;
        files << (name + u".s.jpg"_s) << (name + u".img"_s) << (name.left(16) + u".p.jpg"_s);
        if (const QUrl url {address}; url.isLocalFile() && !needed.contains(url.fileName()))
            files << url.fileName();
        m_missing.remove(address);
        m_bigFound.remove(address);
        if (m_queued.remove(address))
            m_toFetch.removeOne(address);
    }
    m_pool.start([folder = m_folder, files]
    {
        for (const QString &file : files)
            QFile::remove((folder / Path(file)).data());
    });
}

// ---- The pictures themselves

QString Pictures::fileName(const QString &address) const
{
    return QString::fromLatin1(QCryptographicHash::hash(address.toUtf8(), QCryptographicHash::Sha1).toHex());
}

Path Pictures::smallFile(const QString &address) const
{
    const Path file = m_folder / Path(fileName(address) + u".s.jpg"_s);
    return file.exists() ? file : Path();
}

Path Pictures::bigFile(const Picture &picture) const
{
    if (picture.small.startsWith(u"file:"))
        return Path(QUrl(picture.small).toLocalFile());
    const auto found = m_bigFound.constFind(picture.small);
    if (found == m_bigFound.cend())
        return {};
    const Path file = m_folder / Path(fileName(*found) + u".img"_s);
    return file.exists() ? file : Path();
}

int Pictures::roomForPixmaps()
{
    static const int room = []
    {
        uint64_t memory = 0;
        size_t size = sizeof(memory);
#ifdef Q_OS_MACOS
        ::sysctlbyname("hw.memsize", &memory, &size, nullptr, 0);
#endif
        return static_cast<int>(std::clamp<uint64_t>((memory / 1024 / 64), (128 * 1024), (1024 * 1024)));
    }();
    return room;
}

bool Pictures::isSettled(const QSize &box)
{
    const int width = box.width();
    if (m_settledWidths.contains(width))
        return true;
    if (!m_settle)
    {
        m_settle = new QTimer(this);
        m_settle->setSingleShot(true);
        m_settle->setInterval(450);
        connect(m_settle, &QTimer::timeout, this, [this]
        {
            // nobody has asked for another size since: what was painted last stays
            const qint64 last = *std::ranges::max_element(asConst(m_askedWidths));
            for (auto iter = m_askedWidths.cbegin(); iter != m_askedWidths.cend(); ++iter)
            {
                if ((last - iter.value()) < 60)
                    m_settledWidths.insert(iter.key());
            }
            m_askedWidths.clear();
            emit pictureReady({});
        });
    }
    m_askedWidths[width] = QDateTime::currentMSecsSinceEpoch();
    m_settle->start();
    return false;
}

QPixmap Pictures::pixmap(const QString &address, const QSize &box, const qreal ratio, const bool fill)
{
    if (address.isEmpty() || m_missing.contains(address))
        return {};
    const QString key = u"%1 %2 %3 %4 %5"_s.arg(QString::number(box.width()), QString::number(box.height()), QString::number(ratio), QString::number(fill), address);
    if (const QPixmap *pixmap = m_pixmaps.object(key))
        return *pixmap;

    const Path file = smallFile(address);
    QImage image;
    if (file.isEmpty() || !image.load(file.data()))
    {
        fetch(address);
        return {};
    }

    const QSize pixels {qRound(box.width() * ratio), qRound(box.height() * ratio)};
    image = image.scaled(pixels, (fill ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio), Qt::SmoothTransformation);
    if (fill && (image.size() != pixels))
        image = image.copy(((image.width() - pixels.width()) / 2), ((image.height() - pixels.height()) / 2), pixels.width(), pixels.height());
    auto *pixmap = new QPixmap(QPixmap::fromImage(image));
    pixmap->setDevicePixelRatio(ratio);
    const QPixmap result = *pixmap;
    m_pixmaps.insert(key, pixmap, std::max<qsizetype>(1, (static_cast<qsizetype>(image.width()) * image.height() / 256)));
    return result;
}

void Pictures::fetch(const QString &address)
{
    if (address.isEmpty() || m_missing.contains(address) || m_fetching.contains(address))
        return;
    // the last one asked for is what's on screen now
    if (m_queued.contains(address))
        m_toFetch.removeOne(address);
    m_queued.insert(address);
    m_toFetch.prepend(address);
    while (m_toFetch.size() > 400)
        m_queued.remove(m_toFetch.takeLast());
    fetchSoon();
}

void Pictures::prefetch(const QString &address)
{
    if (address.isEmpty() || !isEnabled() || m_missing.contains(address) || m_fetching.contains(address) || m_queued.contains(address)
        || (m_toFetch.size() >= 400) || !smallFile(address).isEmpty())
    {
        return;
    }
    m_queued.insert(address);
    m_toFetch.append(address);
    fetchSoon();
}

void Pictures::fetchSoon()
{
    // not from in here: a list may be asking while it's being painted
    if (m_isFetchDue)
        return;
    m_isFetchDue = true;
    QMetaObject::invokeMethod(this, [this]
    {
        m_isFetchDue = false;
        fetchNext();
    }, Qt::QueuedConnection);
}

void Pictures::fetchNext()
{
    while (!m_toFetch.isEmpty() && (m_fetching.size() < MOST_FETCHED))
    {
        const QString address = m_toFetch.takeFirst();
        m_queued.remove(address);
        m_fetching.insert(address);
        const QUrl url {address};
        if (url.isLocalFile())
        {
            store(address, {}, Path(url.toLocalFile()));
            continue;
        }
        if (!isOutside(url))
        {
            stored(address, false);
            continue;
        }
        Net::DownloadManager::instance()->download(Net::DownloadRequest(address).limit(LARGEST_PICTURE), Preferences::instance()->useProxyForGeneralPurposes()
            , this, [this, address](const Net::DownloadResult &result)
        {
            if ((result.status == Net::DownloadStatus::Success) && !result.data.isEmpty())
                store(address, result.data, (m_folder / Path(fileName(address) + u".img"_s)));
            else
                stored(address, false);
        });
    }
}

void Pictures::store(const QString &address, const QByteArray &data, const Path &file)
{
    m_pool.start([this, address, data, file, small = (m_folder / Path(fileName(address) + u".s.jpg"_s))]
    {
        const bool isPicture = prepare(data, file, small);
        QMetaObject::invokeMethod(this, [this, address, isPicture, isFromWeb = !data.isEmpty()]
        {
            if (isPicture && isFromWeb)
            {
                m_contents.remove(address);
                if (const QByteArray content = contentOf(address); m_standIns.contains(content) || isStandIn(address, content))
                    return dropStandIns(content);
            }
            stored(address, isPicture);
            if (isPicture && isFromWeb)
                compareMore(address);
        }, Qt::QueuedConnection);
    });
}

// A fingerprint of one from the web. Empty as long as it isn't here
QByteArray Pictures::contentOf(const QString &address)
{
    if (const auto iter = m_contents.constFind(address); iter != m_contents.cend())
        return *iter;
    const Path path = address.startsWith(u"file:") ? Path() : smallFile(address);
    QFile file {path.data()};
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly))
        return {};
    return *m_contents.insert(address, QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha1));
}

// A page with six screenshots, and every one of them is the same picture: the site that kept them has deleted them, and shows its own name instead
bool Pictures::isStandIn(const QString &address, const QByteArray &content)
{
    const auto isIn = [this, &address, &content](const QList<Picture> &pictures)
    {
        if (!std::ranges::any_of(pictures, [&address](const Picture &p) { return p.small == address; }))
            return false;
        QSet<QString> same;
        for (const Picture &p : pictures)
        {
            if (contentOf(p.small) == content)
                same.insert(p.small);
        }
        // two may be a cover that's there twice, unless it's tiny
        return (same.size() >= 3) || ((same.size() == 2) && (QImageReader(smallFile(address).data()).size().width() < 240));
    };
    return !content.isEmpty() && (std::ranges::any_of(m_pages, [&isIn](const PageInfo &info) { return isIn(info.pictures); })
        || std::ranges::any_of(m_torrents, [&isIn](const TorrentPictures &entry) { return isIn(entry.fromPage); }));
}

// Only the first of a page's pictures is loaded, and alone it can't be told from a stand-in. Those are small, so then two more come along
void Pictures::compareMore(const QString &address)
{
    if (QImageReader(smallFile(address).data()).size().width() > 320)
        return;
    const auto compare = [this, &address](const QList<Picture> &pictures)
    {
        if ((pictures.size() < 3) || (pictures.first().small != address))
            return;
        for (const Picture &p : pictures.sliced(1, 2))
            prefetch(p.small);
    };
    for (const PageInfo &info : asConst(m_pages))
        compare(info.pictures);
    for (const TorrentPictures &entry : asConst(m_torrents))
        compare(entry.fromPage);
}

// The same for pictures that were here before
void Pictures::checkStandIns(QList<Picture> pictures)
{
    pictures.removeIf([](const Picture &p) { return p.small.startsWith(u"file:"); });
    if (pictures.size() < 3)
        return;
    const QString first = pictures.first().small;
    if (const QByteArray content = contentOf(first); m_standIns.contains(content) || isStandIn(first, content))
        dropStandIns(content);
    else if (!content.isEmpty())
        compareMore(first);
}

void Pictures::dropStandIns(const QByteArray &content)
{
    m_standIns.insert(content);
    QSet<QString> addresses;
    const auto take = [this, &content, &addresses](const QList<Picture> &pictures)
    {
        for (const Picture &p : pictures)
        {
            if (contentOf(p.small) == content)
                addresses.insert(p.small);
        }
    };
    for (const PageInfo &info : asConst(m_pages))
        take(info.pictures);
    for (const TorrentPictures &entry : asConst(m_torrents))
        take(entry.fromPage);
    m_pixmaps.clear();
    for (const QString &address : asConst(addresses))
    {
        m_contents.remove(address);
        m_bigFound.remove(address);
        for (const QString &ending : {u".s.jpg"_s, u".img"_s})
            QFile::remove((m_folder / Path(fileName(address) + ending)).data());
        stored(address, false);
    }
    // not kept for a download either
    QList<TorrentID> without;
    for (auto iter = m_torrents.begin(); iter != m_torrents.end(); ++iter)
    {
        if (iter->fromPage.removeIf([&addresses](const Picture &p) { return addresses.contains(p.small); }) > 0)
            without.append(iter.key());
    }
    for (const TorrentID &id : asConst(without))
        changed(id);
}

void Pictures::stored(const QString &address, const bool isPicture)
{
    m_fetching.remove(address);
    if (isPicture)
        m_missing.remove(address);
    else
        m_missing.insert(address);

    // it may be the full version of another one
    for (auto iter = m_bigWanted.cbegin(); iter != m_bigWanted.cend(); ++iter)
    {
        const QString small = iter.key();
        if (m_bigTries.value(small).value(0) != address)
            continue;
        m_bigTries[small].removeFirst();
        if (isPicture)
        {
            m_bigFound[small] = address;
            m_bigWanted.erase(iter);
            m_bigTries.remove(small);
            emit bigReady(small);
        }
        else
        {
            tryBig(small);
        }
        break;
    }

    if (isPicture)
    {
        emit pictureReady(address);
    }
    else
    {
        // it's no longer one of its page's or torrent's pictures
        for (auto iter = m_pages.cbegin(); iter != m_pages.cend(); ++iter)
        {
            if (std::ranges::any_of(iter->pictures, [&address](const Picture &p) { return p.small == address; }))
                emit pageChanged(iter.key());
        }
        QList<TorrentID> without;
        QList<TorrentID> shorter;
        const QUrl url {address};
        const QString name = url.isLocalFile() ? url.fileName() : QString();
        for (auto iter = m_torrents.begin(); iter != m_torrents.end(); ++iter)
        {
            // it isn't kept either, or it would be back for a moment each time the app starts
            if (!name.isEmpty() && ((iter->stills.removeAll(name) + iter->own.removeAll(name)) > 0))
                shorter.append(iter.key());
            else if (std::ranges::any_of(iter->fromPage, [&address](const Picture &p) { return p.small == address; }) || (iter->artwork == address))
                without.append(iter.key());
        }
        for (const TorrentID &id : asConst(without))
            emit torrentChanged(id);
        for (const TorrentID &id : asConst(shorter))
            changed(id);
        if (!shorter.isEmpty())
        {
            m_emptyStills.insert(name);
            deleteUnused({address});
        }
    }
    fetchNext();
}

void Pictures::fetchBig(const Picture &picture)
{
    if (!bigFile(picture).isEmpty())
    {
        QMetaObject::invokeMethod(this, [this, small = picture.small] { emit bigReady(small); }, Qt::QueuedConnection);
        return;
    }
    if (m_bigWanted.contains(picture.small))
        return;
    m_bigWanted[picture.small] = picture;
    QStringList tries;
    if (!picture.big.isEmpty())
        tries.append(picture.big);
    if (!picture.via.isEmpty() && (picture.big.isEmpty() || (picture.big != picture.small)))
        tries.append(u"via"_s);
    tries.append(picture.small);
    m_bigTries[picture.small] = tries;
    tryBig(picture.small);
}

void Pictures::tryBig(const QString &small)
{
    if (!m_bigWanted.contains(small))
        return;
    QStringList &tries = m_bigTries[small];
    while (!tries.isEmpty())
    {
        const QString next = tries.first();
        if (next == u"via")
        {
            tries.removeFirst();
            const QString page = m_bigWanted.value(small).via;
            if (!isOutside(QUrl(page)))
                continue;
            ask({{u"do"_s, u"full"_s}, {u"small"_s, small}, {u"via"_s, page}});
            if (m_reader)
                return;
            continue;
        }
        if (!m_missing.contains(next))
        {
            // the original is kept next to the small one, unless it was cleared away
            if ((m_folder / Path(fileName(next) + u".img"_s)).exists())
            {
                m_bigFound[small] = next;
                m_bigWanted.remove(small);
                m_bigTries.remove(small);
                QMetaObject::invokeMethod(this, [this, small] { emit bigReady(small); }, Qt::QueuedConnection);
                return;
            }
            return fetch(next);
        }
        tries.removeFirst();
    }
    m_bigWanted.remove(small);
    m_bigTries.remove(small);
    emit bigReady(small);
}

// What the downloads show
QSet<QString> Pictures::neededFiles() const
{
    QSet<QString> needed;
    for (auto iter = m_torrents.cbegin(); iter != m_torrents.cend(); ++iter)
    {
        for (const QString &name : (iter->own + iter->stills))
        {
            needed.insert(name);
            needed.insert(fileName(QUrl::fromLocalFile((m_folder / Path(name)).data()).toString()) + u".s.jpg"_s);
        }
        for (const Picture &p : iter->fromPage)
            needed.insert(fileName(p.small) + u".s.jpg"_s);
        if (!iter->artwork.isEmpty())
            needed.insert(fileName(iter->artwork) + u".s.jpg"_s);
    }
    return needed;
}

// ---- Downloads

void Pictures::comesFrom(const QString &source, const QString &page, const QJsonObject &with)
{
    if ((page.isEmpty() && with.isEmpty()) || source.isEmpty())
        return;
    if (m_sources.size() > 500)
        m_sources.clear();
    m_sources[source] = {.page = page, .with = with};
    if (source.startsWith(u"magnet:", Qt::CaseInsensitive))
    {
        if (const auto descriptor = BitTorrent::TorrentDescriptor::parse(source))
            m_sources[descriptor.value().infoHash().toTorrentID().toString()] = {.page = page, .with = with};
    }
}

void Pictures::setPageOf(BitTorrent::Torrent *torrent, const QString &page)
{
    if (!page.isEmpty())
    {
        TorrentPictures &entry = m_torrents[torrent->id()];
        entry.page = page;
        entry.fromPage = ofPage(page);
        const QJsonObject details = m_pages.value(page).details;
        addUploader(entry, MoreFrom::Uploader {.name = details[u"uploader"].toString(), .page = details[u"uploaderUrl"].toString(), .site = MoreFrom::Uploader::siteOf(page)}.toJson());
        takeStills(torrent->id(), entry);
        if (pageState(page) == Page::Unknown)
            readPages(this, (m_wanted.value(this).pages << page));
        changed(torrent->id());
    }
    consider(torrent);
}

// The stills that were made for the search result go on with the download, and stay when the search is closed
void Pictures::takeStills(const TorrentID &id, TorrentPictures &entry)
{
    QStringList stills;
    entry.fromPage.removeIf([this, &id, &stills](const Picture &p)
    {
        if (!p.small.startsWith(u"file:"))
            return false;
        const QString name = u"%1-still-%2.jpg"_s.arg(id.toString(), QString::number(stills.size()));
        const Path copy = m_folder / Path(name);
        QFile::remove(copy.data());
        if (QFile::copy(QUrl(p.small).toLocalFile(), copy.data()))
        {
            stills.append(name);
            fetch(QUrl::fromLocalFile(copy.data()).toString());
        }
        return true;
    });
    if (stills.isEmpty())
        return;
    entry.stills = stills;
    entry.stillsDone = true;
}

bool Pictures::hasOwn(const TorrentPictures &entry) const
{
    if (!entry.own.isEmpty() || !entry.stills.isEmpty())
        return true;
    return std::ranges::any_of(entry.fromPage, [this](const Picture &p) { return !m_missing.contains(p.small); });
}

QList<Picture> Pictures::ofTorrent(const TorrentID &id) const
{
    const auto iter = m_torrents.constFind(id);
    if (iter == m_torrents.cend())
        return {};

    QList<Picture> own;
    for (const QString &name : iter->own)
        own.append({.small = QUrl::fromLocalFile((m_folder / Path(name)).data()).toString(), .big = {}, .via = {}});
    // an album is known by its cover, a film by what's in it
    QList<Picture> pictures;
    for (const QString &name : iter->stills)
        pictures.append({.small = QUrl::fromLocalFile((m_folder / Path(name)).data()).toString(), .big = {}, .via = {}});
    pictures += iter->isMusic ? (own + iter->fromPage) : (iter->fromPage + own);
    pictures.removeIf([this](const Picture &p) { return m_missing.contains(p.small); });
    if (pictures.isEmpty() && !iter->artwork.isEmpty() && isArtworkEnabled() && !m_missing.contains(iter->artwork))
        pictures.append({.small = iter->artwork, .big = {}, .via = {}});
    return pictures;
}

bool Pictures::isMusic(const TorrentID &id) const
{
    return m_torrents.value(id).isMusic;
}

void Pictures::changed(const TorrentID &id)
{
    if (!m_saveTimer->isActive())
        m_saveTimer->start(3s);
    emit torrentChanged(id);
}

void Pictures::consider(BitTorrent::Torrent *torrent)
{
    if (!isEnabled())
        return;

    const TorrentID id = torrent->id();
    TorrentPictures &entry = m_torrents[id];
    if (torrent->hasMetadata())
    {
        qint64 sound = 0;
        qint64 video = 0;
        qint64 packed = 0;
        for (int i = 0; i < torrent->filesCount(); ++i)
        {
            const QString name = torrent->filePath(i).toString();
            if (isSound(name))
                sound += torrent->fileSize(i);
            else if (isVideo(name))
                video += torrent->fileSize(i);
            else if (isArchive(name))
                packed += torrent->fileSize(i);
        }
        entry.isMusic = (sound > video);
        if (!entry.ownDone)
            entry.ownDone = takeOwn(torrent, entry);
        if (((video > 0) || (packed > sound)) && !entry.isMusic && !entry.stillsDone && (entry.stillTries < 3) && Sample::isPossible() && !m_stillQueue.contains(id))
        {
            m_stillQueue.append(id);
            makeStills();
        }
    }
    if (!hasOwn(entry))
        askForArtwork(torrent, entry);
}

void Pictures::lookAgain()
{
    if (!isEnabled())
        return;
    for (BitTorrent::Torrent *torrent : asConst(BitTorrent::Session::instance()->torrents()))
    {
        TorrentPictures &entry = m_torrents[torrent->id()];
        if (torrent->hasMetadata() && !entry.ownDone)
            entry.ownDone = takeOwn(torrent, entry);
    }
    makeStills();
}

// Picture files inside the torrent, and covers inside its music. True when there's nothing left to wait for
bool Pictures::takeOwn(BitTorrent::Torrent *torrent, TorrentPictures &entry)
{
    struct Candidate
    {
        int rank = 0;
        int index = 0;
        QString name;
    };
    QList<Candidate> candidates;
    for (int i = 0; i < torrent->filesCount(); ++i)
    {
        const QString name = torrent->filePath(i).toString();
        const qint64 size = torrent->fileSize(i);
        if (const int rank = pictureRank(name, entry.isMusic); (rank >= 0) && (size >= 8 * 1024) && (size <= LARGEST_PICTURE))
            candidates.append({.rank = rank, .index = i, .name = name});
    }
    const Utils::Compare::NaturalLessThan<Qt::CaseInsensitive> inOrder;
    std::ranges::stable_sort(candidates, [&inOrder](const Candidate &left, const Candidate &right)
    {
        return (left.rank != right.rank) ? (left.rank < right.rank) : inOrder(left.name, right.name);
    });
    if (candidates.size() > 12)
        candidates.resize(12);

    const QList<qreal> progress = torrent->filesProgress();
    QList<BitTorrent::DownloadPriority> priorities = torrent->filePriorities();
    bool isWaiting = false;
    bool isRaised = false;
    for (const Candidate &candidate : asConst(candidates))
    {
        if (priorities.value(candidate.index) == BitTorrent::DownloadPriority::Ignored)
            continue;
        const QString name = u"%1-own-%2.img"_s.arg(torrent->id().toString(), QString::number(candidate.index));
        if (entry.own.contains(name) || m_emptyStills.contains(name))
            continue;
        if (progress.value(candidate.index) < 1)
        {
            isWaiting = true;
            // a few hundred kilobytes: having them first costs the rest nothing
            if (!entry.raised && (priorities.value(candidate.index) == BitTorrent::DownloadPriority::Normal))
            {
                priorities[candidate.index] = BitTorrent::DownloadPriority::Maximum;
                isRaised = true;
            }
            continue;
        }
        const Path source = torrent->actualStorageLocation() / torrent->actualFilePath(candidate.index);
        const Path copy = m_folder / Path(name);
        if (copy.exists() || QFile::copy(source.data(), copy.data()))
        {
            entry.own.append(name);
            // the cover stays in front, whichever came first
            std::ranges::stable_sort(entry.own, [&candidates](const QString &left, const QString &right)
            {
                const auto place = [&candidates](const QString &n)
                {
                    const int index = n.section(u'-', -1).section(u'.', 0, 0).toInt();
                    return std::distance(candidates.cbegin(), std::ranges::find(asConst(candidates), index, &Candidate::index));
                };
                return place(left) < place(right);
            });
            changed(torrent->id());
        }
    }
    if (isRaised)
    {
        entry.raised = true;
        torrent->prioritizeFiles(priorities);
    }
    if (isWaiting)
        return false;

    if (entry.isMusic && entry.own.isEmpty())
    {
        // the first track that is complete may carry its cover inside
        for (int i = 0; i < torrent->filesCount(); ++i)
        {
            if (isSound(torrent->filePath(i).toString()) && (progress.value(i) >= 1))
            {
                takeCover(torrent);
                return true;
            }
        }
        return false;
    }
    return true;
}

void Pictures::takeCover(BitTorrent::Torrent *torrent)
{
    const QString ffmpeg = Sample::ffmpeg();
    if (ffmpeg.isEmpty())
        return;
    const QList<qreal> progress = torrent->filesProgress();
    for (int i = 0; i < torrent->filesCount(); ++i)
    {
        if (!isSound(torrent->filePath(i).toString()) || (progress.value(i) < 1))
            continue;
        const QString name = u"%1-own-cover.jpg"_s.arg(torrent->id().toString());
        const Path track = torrent->actualStorageLocation() / torrent->actualFilePath(i);
        auto *process = new QProcess(this);
        process->setUnixProcessParameters(QProcess::UnixProcessFlag::CloseFileDescriptors);
        connect(process, &QProcess::finished, this, [this, process, name, id = torrent->id()]
        {
            process->deleteLater();
            if (const auto iter = m_torrents.find(id); (iter != m_torrents.end()) && (m_folder / Path(name)).exists() && !iter->own.contains(name))
            {
                iter->own.append(name);
                changed(id);
            }
        });
        process->start(ffmpeg, {u"-hide_banner"_s, u"-loglevel"_s, u"error"_s, u"-nostdin"_s, u"-y"_s, u"-i"_s, track.data(), u"-an"_s, u"-frames:v"_s, u"1"_s
            , u"-update"_s, u"1"_s, u"-q:v"_s, u"2"_s, (m_folder / Path(name)).data()}, QIODevice::ReadOnly);
        return;
    }
}

// By themselves: a few at a time, when it's on its way or all there
void Pictures::makeStills()
{
    if (!isEnabled())
        return;

    for (qsizetype i = 0; (i < m_stillQueue.size()) && ((m_stillMakers.size() - m_stillsAsked.size()) < MOST_STILL_MAKERS); ++i)
    {
        const TorrentID id = m_stillQueue[i];
        BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id);
        if (!torrent || !m_torrents.contains(id) || m_stillMakers.contains(id))
        {
            m_stillQueue.removeAt(i--);
            continue;
        }
        const bool isMoving = (torrent->state() == BitTorrent::TorrentState::Downloading) || (torrent->state() == BitTorrent::TorrentState::ForcedDownloading);
        if (!isMoving && !(torrent->isFinished() && (torrent->state() != BitTorrent::TorrentState::MissingFiles)))
            continue;

        m_stillQueue.removeAt(i--);
        ++m_torrents[id].stillTries;
        beginStills(torrent, false);
    }
}

void Pictures::makeStillsOf(BitTorrent::Torrent *torrent)
{
    const TorrentID id = torrent->id();
    if (!Sample::isPossible())
        return setNote(id, tr("Stills need ffmpeg on this Mac"), true);
    if (m_stillMakers.contains(id))
    {
        m_stillsAsked.insert(id);
        return setNote(id, m_stillMakers.value(id)->message());
    }
    m_stillQueue.removeAll(id);
    beginStills(torrent, true);
}

bool Pictures::canMakeStills(const BitTorrent::Torrent *torrent)
{
    if (!Sample::isPossible())
        return false;
    if (torrent->hasMetadata())
        return std::ranges::any_of(asConst(torrent->filePaths()), [](const Path &path) { return isVideo(path.data()) || isArchive(path.data()); });
    const PictureRow::Kind kind = PictureRow::kindOf(torrent->name());
    return (kind == PictureRow::Kind::Video) || (kind == PictureRow::Kind::Other);
}

bool Pictures::isVideoFile(const QString &name)
{
    return isVideo(name);
}

bool Pictures::isSoundFile(const QString &name)
{
    return isSound(name);
}

bool Pictures::hasMedia(const BitTorrent::Torrent *torrent)
{
    return torrent->hasMetadata() && std::ranges::any_of(asConst(torrent->filePaths()), [](const Path &path) { return isVideo(path.data()) || isSound(path.data()); });
}

bool Pictures::isMakingStills(const TorrentID &id) const
{
    return m_stillMakers.contains(id);
}

void Pictures::beginStills(BitTorrent::Torrent *torrent, const bool isAsked)
{
    const TorrentID id = torrent->id();
    auto *maker = new Sample(this);
    m_stillMakers.insert(id, maker);
    if (isAsked)
        m_stillsAsked.insert(id);

    // the new ones come first. The ones that were there make room for them at the end
    const auto made = std::make_shared<QStringList>();
    const QStringList old = m_torrents.value(id).stills;
    connect(maker, &Sample::stillReady, this, [this, id, made, old](const Path &file)
    {
        const auto iter = m_torrents.find(id);
        if (iter == m_torrents.end())
            return;
        const QString name = file.filename();
        m_emptyStills.remove(name);
        if (!made->contains(name))
        {
            made->append(name);
            made->sort();
        }
        iter->stills = *made + old;
        iter->stills.removeDuplicates();
        iter->stills.removeIf([this](const QString &still) { return m_emptyStills.contains(still); });
        fetch(QUrl::fromLocalFile(file.data()).toString());
        changed(id);
    });
    const auto done = [this, id, maker](const int count, const QString &why)
    {
        if (m_stillMakers.value(id) != maker)
            return;
        m_stillMakers.remove(id);
        maker->disconnect(this);
        maker->deleteLater();
        const bool wasAsked = m_stillsAsked.remove(id);
        if (const auto iter = m_torrents.find(id); iter != m_torrents.end())
        {
            while (iter->stills.size() > STILLS)
                deleteUnused({QUrl::fromLocalFile((m_folder / Path(iter->stills.takeLast())).data()).toString()});
            iter->stillsDone = iter->stillsDone || (count > 0);
            if (!iter->stillsDone && (iter->stillTries < 3))
                m_stillQueue.append(id);
            if (wasAsked)
                setNote(id, ((count > 0) ? QString() : why), true);
            changed(id);
        }
        QTimer::singleShot(2s, this, &Pictures::makeStills);
    };
    connect(maker, &Sample::stillsDone, this, [done, maker](const int count)
    {
        if (maker->state() != Sample::State::Failed)
            done(count, tr("No picture could be made from it"));
    });
    connect(maker, &Sample::changed, this, [this, id, maker, done]
    {
        if (maker->state() == Sample::State::Failed)
            done(maker->stillsMade(), maker->message());
        else if (m_stillsAsked.contains(id))
            setNote(id, maker->message());
    });
    if (isAsked)
    {
        setNote(id, tr("Getting stills..."));
        QTimer::singleShot(LONGEST_ASKED, maker, [maker, done] { done(maker->stillsMade(), tr("Nobody who's connected right now has enough of it")); });
    }

    maker->openTorrent(torrent);
    if (m_stillMakers.value(id) != maker)
        return;
    const bool isAgain = !m_torrents[id].stills.isEmpty();
    const QString prefix = isAgain ? u"%1-still%2"_s.arg(id.toString(), QString::number(QDateTime::currentSecsSinceEpoch() % 100'000)) : u"%1-still"_s.arg(id.toString());
    maker->makeStills(STILLS, m_folder, prefix, (isAgain ? QRandomGenerator::global()->bounded(1.0) : 0));
}

// ---- Its page

QString Pictures::pageOf(const TorrentID &id) const
{
    const QString page = m_torrents.value(id).page;
    return page.startsWith(u"http", Qt::CaseInsensitive) ? page : QString();
}

QList<MoreFrom::Uploader> Pictures::uploadersOf(const TorrentID &id) const
{
    QList<MoreFrom::Uploader> uploaders;
    for (const QJsonValue &uploader : asConst(m_torrents.value(id).with[u"uploaders"].toArray()))
        uploaders.append(MoreFrom::Uploader::fromJson(uploader.toObject()));
    return uploaders;
}

bool Pictures::isLookingUp(const TorrentID &id) const
{
    return m_lookUps.contains(id);
}

void Pictures::lookUp(BitTorrent::Torrent *torrent)
{
    const TorrentID id = torrent->id();
    if (m_lookUps.contains(id))
        return;

    LookUp &lookUp = m_lookUps[id];
    if (const QString page = pageOf(id); !page.isEmpty())
        lookUp.pages.append(page);
    // many say in their comment where they're from
    static const QRegularExpression link {u"https?://[^\\s\"'<>]+"_s, QRegularExpression::CaseInsensitiveOption};
    if (const QString page = link.match(torrent->comment()).captured(0); (QUrl(page).path().size() > 1) && !lookUp.pages.contains(page))
        lookUp.pages.append(page);
    lookUp.pages.removeIf([](const QString &page) { return !isOutside(QUrl(page)); });
    readNextPage(id);
}

void Pictures::readNextPage(const TorrentID &id)
{
    const auto iter = m_lookUps.find(id);
    if (iter == m_lookUps.end())
        return;
    BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id);
    if (!torrent)
        return endLookUp(id, {});

    if (!iter->pages.isEmpty())
    {
        const QString page = iter->pages.takeFirst();
        iter->page = page;
        setNote(id, tr("Reading its page on %1...").arg(QUrl(page).host()));
        // whatever it said before
        if (!m_reading.contains(page))
            m_pages[page].state = Page::Unknown;
        QStringList pages;
        for (const LookUp &other : asConst(m_lookUps))
        {
            if (!other.page.isEmpty())
                pages.append(other.page);
        }
        readPages(&m_lookUpAsk, pages, true);
        QTimer::singleShot(LONGEST_READ, this, [this, id, page]
        {
            if (const auto iter = m_lookUps.constFind(id); (iter != m_lookUps.cend()) && (iter->page == page))
                readNextPage(id);
        });
        return;
    }

    iter->page.clear();
    if (iter->isSearched)
    {
        const bool isRead = !iter->best.isEmpty();
        const bool isAsking = !iter->asks.isEmpty();
        // one that's known stays, unless this one is more use
        if (isRead || (isAsking && pageOf(id).isEmpty()))
            setPageOf(torrent, (isRead ? iter->best : iter->asks));
        return endLookUp(id, (isRead ? tr("Its page has no screenshots")
            : (isAsking ? tr("Its page wants to check for a robot first. \"Open Its Page\" shows it in your browser") : tr("None of the search sites lists it"))));
    }

    iter->isSearched = true;
    setNote(id, tr("Looking for its page..."));
    auto *finder = new PageFinder(torrent, this);
    iter->finder = finder;
    connect(finder, &PageFinder::done, this, [this, id, finder](const QList<PageFinder::Found> &found)
    {
        finder->deleteLater();
        const auto iter = m_lookUps.find(id);
        if ((iter == m_lookUps.end()) || (iter->finder != finder))
            return;
        iter->finder = nullptr;
        const QString known = pageOf(id);
        for (const PageFinder::Found &one : found)
        {
            if ((one.page != known) && (iter->pages.size() < MOST_LOOKED_AT))
                iter->pages.append(one.page);
            if (!one.uploader.name.isEmpty())
                iter->uploaders.insert(one.page, one.uploader.toJson());
        }
        // what the lists say is worth something, too, should no page open
        if (const auto entry = m_torrents.find(id); entry != m_torrents.end())
        {
            for (const PageFinder::Found &one : found)
            {
                if (one.isSure && iter->uploaders.contains(one.page))
                    addUploader(*entry, iter->uploaders.value(one.page));
            }
        }
        readNextPage(id);
    });
}

// One of the pages that were looked for
void Pictures::pageArrived(const QString &page)
{
    const Page state = m_pages.value(page).state;
    if ((state == Page::Unknown) || (state == Page::Waiting))
        return;
    QList<TorrentID> ids;
    for (auto iter = m_lookUps.cbegin(); iter != m_lookUps.cend(); ++iter)
    {
        if (iter->page == page)
            ids.append(iter.key());
    }
    for (const TorrentID &id : asConst(ids))
    {
        LookUp &lookUp = m_lookUps[id];
        BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id);
        if (torrent && (state == Page::Read))
        {
            if (const auto entry = m_torrents.find(id); (entry != m_torrents.end()) && lookUp.uploaders.contains(page))
                addUploader(*entry, lookUp.uploaders.value(page));
            if (!ofPage(page).isEmpty())
            {
                lookUp.page.clear();
                setPageOf(torrent, page);
                endLookUp(id, {});
                continue;
            }
            if (lookUp.best.isEmpty())
                lookUp.best = page;
        }
        if ((state == Page::Asks) && lookUp.asks.isEmpty())
            lookUp.asks = page;
        readNextPage(id);
    }
}

void Pictures::endLookUp(const TorrentID &id, const QString &why)
{
    const LookUp lookUp = m_lookUps.take(id);
    delete lookUp.finder;
    QStringList pages;
    for (const LookUp &other : asConst(m_lookUps))
    {
        if (!other.page.isEmpty())
            pages.append(other.page);
    }
    readPages(&m_lookUpAsk, pages, true);
    setNote(id, why, true);
    changed(id);
}

void Pictures::addUploader(TorrentPictures &entry, const QJsonObject &uploader) const
{
    if (uploader[u"name"].toString().isEmpty())
        return;
    QJsonArray uploaders = entry.with[u"uploaders"].toArray();
    for (const QJsonValue &other : asConst(uploaders))
    {
        if ((other[u"name"].toString().compare(uploader[u"name"].toString(), Qt::CaseInsensitive) == 0) && (other[u"site"] == uploader[u"site"]))
            return;
    }
    uploaders.append(uploader);
    entry.with[u"uploaders"_s] = uploaders;
}

QString Pictures::doing(const TorrentID &id) const
{
    return m_notes.value(id).text;
}

void Pictures::setNote(const TorrentID &id, const QString &text, const bool isOver)
{
    if (text.isEmpty())
    {
        if (m_notes.remove(id))
            emit torrentChanged(id);
        return;
    }
    const qint64 until = isOver ? (QDateTime::currentMSecsSinceEpoch() + 30'000) : 0;
    Note &note = m_notes[id];
    if ((note.text == text) && (note.until == until))
        return;
    note = {.text = text, .until = until};
    emit torrentChanged(id);
    if (isOver)
    {
        QTimer::singleShot(30s, this, [this, id, until]
        {
            if (m_notes.value(id).until == until)
                setNote(id, {});
        });
    }
}

void Pictures::askForArtwork(BitTorrent::Torrent *torrent, TorrentPictures &entry)
{
    // once with the name alone, and once more when it's known what's inside
    const qint64 step = torrent->hasMetadata() ? 2 : 1;
    if (!isArtworkEnabled() || !entry.artwork.isEmpty() || (entry.artworkAsked >= step))
        return;
    entry.artworkAsked = step;
    QJsonArray files;
    for (int i = 0; (i < torrent->filesCount()) && (files.size() < 6); ++i)
    {
        if (const QString name = torrent->filePath(i).filename(); isVideo(name) || isSound(name))
            files.append(name);
    }
    ask({{u"do"_s, u"art"_s}, {u"key"_s, torrent->id().toString()}, {u"name"_s, torrent->name()}, {u"audio"_s, entry.isMusic}, {u"files"_s, files}});
}

void Pictures::forget(const TorrentID &id)
{
    const TorrentPictures entry = m_torrents.take(id);
    m_stillQueue.removeAll(id);
    delete m_stillMakers.take(id);
    m_stillsAsked.remove(id);
    delete m_lookUps.take(id).finder;
    m_notes.remove(id);
    QSet<QString> addresses;
    for (const QString &name : (entry.own + entry.stills))
        addresses.insert(QUrl::fromLocalFile((m_folder / Path(name)).data()).toString());
    for (const Picture &p : entry.fromPage)
    {
        addresses.insert(p.small);
        if (const QString big = m_bigFound.value(p.small); !big.isEmpty())
            addresses.insert(big);
    }
    if (!entry.artwork.isEmpty())
        addresses.insert(entry.artwork);
    deleteUnused(addresses);
    if (!m_saveTimer->isActive())
        m_saveTimer->start(3s);
}

void Pictures::load()
{
    QFile file {(specialFolderLocation(SpecialFolder::Data) / Path(u"pictures.json"_s)).data()};
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject all = QJsonDocument::fromJson(file.readAll()).object();
    for (auto iter = all.constBegin(); iter != all.constEnd(); ++iter)
    {
        const TorrentID id = TorrentID::fromString(iter.key());
        if (!id.isValid())
            continue;
        const QJsonObject o = iter.value().toObject();
        TorrentPictures &entry = m_torrents[id];
        entry.page = o[u"page"].toString();
        entry.fromPage = fromJson(o[u"fromPage"].toArray());
        entry.own = strings(o[u"own"]);
        entry.stills = strings(o[u"stills"]);
        const auto isGone = [this](const QString &name) { return !(m_folder / Path(name)).exists(); };
        entry.ownDone = o[u"ownDone"].toBool() && (entry.own.removeIf(isGone) == 0);
        entry.stillsDone = o[u"stillsDone"].toBool() && (entry.stills.removeIf(isGone) == 0);
        entry.artwork = o[u"artwork"].toString();
        if (entry.stills.isEmpty())
            takeStills(id, entry);
        entry.fromPage.removeIf([](const Picture &p) { return p.small.startsWith(u"file:"); });
        entry.artworkAsked = entry.artwork.isEmpty() ? 0 : 2;     // what nobody knew last time may be known by now
        entry.isMusic = o[u"music"].toBool();
        entry.raised = o[u"raised"].toBool();
        entry.with = o[u"with"].toObject();
    }
}

void Pictures::save()
{
    QJsonObject all;
    for (auto iter = m_torrents.cbegin(); iter != m_torrents.cend(); ++iter)
    {
        all[iter.key().toString()] = QJsonObject {
            {u"page"_s, iter->page}, {u"fromPage"_s, toJson(iter->fromPage)}, {u"own"_s, QJsonArray::fromStringList(iter->own)}
            , {u"stills"_s, QJsonArray::fromStringList(iter->stills)}, {u"ownDone"_s, iter->ownDone}, {u"stillsDone"_s, iter->stillsDone}
            , {u"artwork"_s, iter->artwork}, {u"music"_s, iter->isMusic}, {u"raised"_s, iter->raised}, {u"with"_s, iter->with}};
    }
    QSaveFile file {(specialFolderLocation(SpecialFolder::Data) / Path(u"pictures.json"_s)).data()};
    if (file.open(QIODevice::WriteOnly))
    {
        file.write(QJsonDocument(all).toJson(QJsonDocument::Compact));
        file.commit();
    }
}
