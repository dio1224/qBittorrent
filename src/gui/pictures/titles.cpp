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

#include "titles.h"

#include <algorithm>
#include <chrono>

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImageReader>
#include <QJsonDocument>
#include <QPointer>
#include <QSaveFile>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "base/net/downloadmanager.h"
#include "base/preferences.h"
#include "base/profile.h"
#include "base/utils/fs.h"
#include "gui/search/releaseinfo.h"
#include "pictures.h"

using namespace std::chrono_literals;

namespace
{
    const int MOST_IMAGES = 18;
    const qint64 LARGEST_ART = 12 * 1024 * 1024;
    const int RULES = 4;            // raised when names are understood better, so that what wasn't found is looked for once more
    const qint64 ASK_AGAIN = 5 * 24 * 60 * 60;      // seconds: what nobody knew may be known by then
    const qint64 SCORES_LAST = 14 * 24 * 60 * 60;   // what people think of it changes
    const QList<Titles::Art> ALL_ART {Titles::Art::Poster, Titles::Art::Backdrop, Titles::Art::Logo};

    QString kindOf(const QString &name)
    {
        using Kind = ReleaseInfo::Kind;
        switch (parseRelease(name).names.kind)
        {
        case Kind::Video:
            return u"video"_s;
        case Kind::Music:
            return u"music"_s;
        case Kind::Audiobook:
            return u"audiobook"_s;
        case Kind::Book:
            return u"book"_s;
        case Kind::Game:
            return u"game"_s;
        default:
            return {};
        }
    }
}

Titles *Titles::m_instance = nullptr;

Titles::Titles(QObject *parent)
    : QObject(parent)
    , m_folder {specialFolderLocation(SpecialFolder::Cache) / Path(u"titles"_s)}
    , m_saveTimer {new QTimer(this)}
{
    m_instance = this;
    Utils::Fs::mkpath(m_folder);
    load();
    m_saveTimer->setSingleShot(true);
    connect(m_saveTimer, &QTimer::timeout, this, &Titles::save);

    auto *pictures = Pictures::instance();
    connect(pictures, &Pictures::aboutKnown, this, &Titles::know);
    auto *session = BitTorrent::Session::instance();
    connect(session, &BitTorrent::Session::torrentsLoaded, this, [this](const QList<BitTorrent::Torrent *> &torrents)
    {
        for (const BitTorrent::Torrent *torrent : torrents)
            want(torrent, false);
    });
    connect(session, &BitTorrent::Session::torrentAdded, this, [this](const BitTorrent::Torrent *torrent) { want(torrent, false); });
    connect(session, &BitTorrent::Session::torrentMetadataReceived, this, [this](const BitTorrent::Torrent *torrent) { want(torrent, false); });
    connect(session, &BitTorrent::Session::torrentAboutToBeRemoved, this, [this](const BitTorrent::Torrent *torrent) { forget(torrent->id()); });
}

Titles::~Titles()
{
    for (const BitTorrent::TorrentID &id : asConst(QSet(m_results)))
        forget(id);
    if (m_saveTimer->isActive())
        save();
    m_instance = nullptr;
}

Titles *Titles::instance()
{
    return m_instance;
}

QJsonObject Titles::of(const BitTorrent::TorrentID &id) const
{
    return m_titles.value(id).about;
}

bool Titles::isLooking(const BitTorrent::TorrentID &id) const
{
    return m_asking.contains(id);
}

void Titles::want(const BitTorrent::Torrent *torrent, const bool isShown)
{
    auto *pictures = Pictures::instance();
    if (!pictures->isEnabled() || !pictures->isArtworkEnabled())
        return;

    const BitTorrent::TorrentID id = torrent->id();
    if (isShown)
        fetchArt(id);
    if (m_asking.contains(id))
        return;

    const auto iter = m_titles.constFind(id);
    if (iter != m_titles.cend())
    {
        // anime is known by its English name now, with all its episodes (2), who's in something by their faces (3), and what others thought of it (4)
        const bool isOld = (iter->rules < RULES);
        const QString sort = iter->about[u"kind"].toString();
        const bool areScoresOld = ((sort == u"movie") || (sort == u"show"))
            && ((QDateTime::currentSecsSinceEpoch() - iter->about[u"scores"][u"at"].toInteger()) > SCORES_LAST);
        const bool isBetterNow = ((iter->rules < 2) && torrent->name().startsWith(u'['))
            || (isOld && iter->about.contains(u"cast") && !iter->about.contains(u"faces")) || areScoresOld;
        if (!iter->about.isEmpty() && !isBetterNow)
            return;
        // once with the name alone, once more with what's inside, and again when some time has passed
        const bool isNew = isOld || (torrent->hasMetadata() && !iter->knewFiles);
        if (!isNew && ((QDateTime::currentSecsSinceEpoch() - iter->asked) < ASK_AGAIN))
            return;
    }

    QStringList files;
    if (torrent->hasMetadata())
    {
        const PathList paths = torrent->filePaths();
        for (const Path &path : paths)
        {
            files.append(path.toString());
            if (files.size() >= 60)
                break;
        }
    }
    const QString kind = kindOf(torrent->name());
    Title &title = m_titles[id];
    title.kind = kind;
    title.knewFiles = torrent->hasMetadata();
    title.rules = RULES;
    title.asked = QDateTime::currentSecsSinceEpoch();
    m_asking.insert(id);
    pictures->askAbout(id.toString(), torrent->name(), kind, files);
}

BitTorrent::TorrentID Titles::idOf(const ReleaseInfo &release)
{
    const ReleaseInfo::Names &names = release.names;
    if (names.title.isEmpty() || (names.kind == ReleaseInfo::Kind::Other))
        return {};
    const QString what = QStringList {QString::number(static_cast<int>(names.kind)), names.title.toLower(), names.artist.toLower(), QString::number(names.year)
        , QString::number(names.season), QString::number(names.episode)}.join(u'|');
    return BitTorrent::TorrentID::fromString(QString::fromLatin1(QCryptographicHash::hash(what.toUtf8(), QCryptographicHash::Sha1).toHex()));
}

bool Titles::isKnown(const BitTorrent::TorrentID &id) const
{
    return m_titles.contains(id) && !m_asking.contains(id);
}

void Titles::wantResult(const QString &name, const ReleaseInfo &release)
{
    auto *pictures = Pictures::instance();
    const BitTorrent::TorrentID id = idOf(release);
    if (!id.isValid() || !pictures->isEnabled() || !pictures->isArtworkEnabled() || m_asking.contains(id))
        return;
    if (m_titles.contains(id))
        return fetchArt(id);
    const QString kind = kindOf(name);
    m_results.insert(id);
    m_titles.insert(id, {.about = {}, .kind = kind, .asked = QDateTime::currentSecsSinceEpoch(), .knewFiles = false, .rules = RULES, .name = name});
    m_asking.insert(id);
    pictures->askAbout(id.toString(), name, kind, {});
}

void Titles::know(const QString &key, const QJsonObject &about, const bool isGood)
{
    const auto id = BitTorrent::TorrentID::fromString(key);
    m_asking.remove(id);
    const auto iter = m_titles.find(id);
    if (iter == m_titles.end())
        return;
    if (isGood)
    {
        iter->failures = 0;
    }
    else
    {
        iter->asked = 0;        // it couldn't be asked, which says nothing
        // nobody asks a second time by himself, and without it a film had no artwork until the next start (Jan 1)
        if (iter->about.isEmpty() && (++iter->failures <= 4))
            QTimer::singleShot((15s * iter->failures), this, [this, id] { askAgain(id); });
    }
    if (!about.isEmpty() || iter->about.isEmpty())
    {
        // other artwork takes the place of what's there
        for (const Art art : ALL_ART)
        {
            if (!iter->about.isEmpty() && (iter->about[nameOf(art)] != about[nameOf(art)]))
            {
                const QString file = artFile(id, art).data();
                m_images.remove(file);
                m_imageOrder.removeOne(file);
                m_missing.remove(file);
                QFile::remove(file);
            }
        }
        iter->about = about;
    }
    saveSoon();
    fetchArt(id);
    emit changed(id);
}

void Titles::askAgain(const BitTorrent::TorrentID &id)
{
    const auto iter = m_titles.find(id);
    if ((iter == m_titles.end()) || !iter->about.isEmpty() || (iter->asked > 0) || m_asking.contains(id))
        return;
    if (!m_results.contains(id))
    {
        if (const BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id))
            want(torrent, true);
        return;
    }
    iter->asked = QDateTime::currentSecsSinceEpoch();
    m_asking.insert(id);
    Pictures::instance()->askAbout(id.toString(), iter->name, iter->kind, {});
    emit changed(id);
}

void Titles::fetchArt(const BitTorrent::TorrentID &id)
{
    const auto iter = m_titles.constFind(id);
    if ((iter == m_titles.cend()) || iter->about.isEmpty())
        return;
    for (const Art art : ALL_ART)
    {
        const QString address = iter->about[nameOf(art)].toString();
        const Path file = artFile(id, art);
        if (!address.startsWith(u"http") || m_fetching.contains(file.data()) || m_missing.contains(file.data()) || file.exists())
            continue;
        m_fetching.insert(file.data());
        Net::DownloadManager::instance()->download(Net::DownloadRequest(address).limit(LARGEST_ART), Preferences::instance()->useProxyForGeneralPurposes()
            , this, [this, id, file](const Net::DownloadResult &result)
        {
            m_fetching.remove(file.data());
            if (!m_titles.contains(id))
                return;
            QSaveFile out {file.data()};
            const bool isDone = (result.status == Net::DownloadStatus::Success) && (result.data.size() > 500)
                && out.open(QIODevice::WriteOnly) && (out.write(result.data) == result.data.size()) && out.commit();
            if (!isDone)
                m_missing.insert(file.data());
            emit artReady(id);
        });
    }
}

bool Titles::hasArt(const BitTorrent::TorrentID &id, const Art art) const
{
    const auto iter = m_titles.constFind(id);
    return (iter != m_titles.cend()) && !iter->about[nameOf(art)].toString().isEmpty() && !m_missing.contains(artFile(id, art).data());
}

QImage Titles::art(const BitTorrent::TorrentID &id, const Art art)
{
    if (!hasArt(id, art))
        return {};
    const Path file = artFile(id, art);
    const QString key = file.data();
    if (const auto iter = m_images.constFind(key); iter != m_images.cend())
    {
        m_imageOrder.removeOne(key);
        m_imageOrder.append(key);
        return *iter;
    }
    if (m_reading.contains(key) || !file.exists())
        return {};

    m_reading.insert(key);
    QThreadPool::globalInstance()->start([this, id, file, key, guard = QPointer<Titles>(this)]
    {
        QImageReader reader {file.data()};
        reader.setDecideFormatFromContent(true);
        reader.setAutoTransform(true);
        QImage image = reader.read();
        if (!image.isNull())
            image = image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32_Premultiplied : QImage::Format_RGB32);
        QMetaObject::invokeMethod(qApp, [this, guard, id, key, image]
        {
            if (!guard)
                return;
            m_reading.remove(key);
            if (image.isNull())
            {
                m_missing.insert(key);
                QFile::remove(key);
            }
            else
            {
                m_images.insert(key, image);
                m_imageOrder.append(key);
                while (m_imageOrder.size() > MOST_IMAGES)
                    m_images.remove(m_imageOrder.takeFirst());
            }
            emit artReady(id);
        }, Qt::QueuedConnection);
    });
    return {};
}

QString Titles::nameOf(const Art art)
{
    switch (art)
    {
    case Art::Poster:
        return u"poster"_s;
    case Art::Backdrop:
        return u"backdrop"_s;
    default:
        return u"logo"_s;
    }
}

Path Titles::artFile(const BitTorrent::TorrentID &id, const Art art) const
{
    return m_folder / Path(id.toString() + u'-' + nameOf(art) + u".img"_s);
}

QList<Picture> Titles::asStill(const BitTorrent::TorrentID &id) const
{
    for (const Art art : {Art::Backdrop, Art::Poster})
    {
        if (const Path file = artFile(id, art); hasArt(id, art) && file.exists())
            return {Picture {.small = QUrl::fromLocalFile(file.data()).toString(), .big = {}, .via = {}}};
    }
    return {};
}

QList<Picture> Titles::artOf(const BitTorrent::Torrent *torrent)
{
    const BitTorrent::TorrentID id = torrent->id();
    if (!m_artAsked.contains(id))
    {
        m_artAsked.insert(id);
        // only when its name says what it is: a film with its year, an episode, an album
        const ReleaseInfo release = parseRelease(torrent->name());
        const bool isTold = (release.names.kind == ReleaseInfo::Kind::Video) ? ((release.names.year > 0) || (release.names.season >= 0)) : idOf(release).isValid();
        if (isTold)
        {
            QTimer::singleShot(0, this, [this, id]
            {
                if (const BitTorrent::Torrent *torrent = BitTorrent::Session::instance()->getTorrent(id))
                    want(torrent, true);
            });
        }
    }
    return asStill(id);
}

bool Titles::isArtAsked(const BitTorrent::TorrentID &id) const
{
    return m_artAsked.contains(id);
}

void Titles::forget(const BitTorrent::TorrentID &id)
{
    m_asking.remove(id);
    m_results.remove(id);
    if (!m_titles.remove(id))
        return;
    for (const Art art : ALL_ART)
    {
        const QString file = artFile(id, art).data();
        m_images.remove(file);
        m_imageOrder.removeOne(file);
        m_missing.remove(file);
        QFile::remove(file);
    }
    saveSoon();
}

void Titles::forgetResults()
{
    for (const BitTorrent::TorrentID &id : asConst(QSet(m_results)))
        forget(id);
}

void Titles::load()
{
    QFile file {(specialFolderLocation(SpecialFolder::Data) / Path(u"dio-titles.json"_s)).data()};
    if (file.open(QIODevice::ReadOnly))
    {
        const QJsonObject all = QJsonDocument::fromJson(file.readAll()).object();
        for (auto iter = all.constBegin(); iter != all.constEnd(); ++iter)
        {
            const auto id = BitTorrent::TorrentID::fromString(iter.key());
            const QJsonObject o = iter.value().toObject();
            if (id.isValid())
            {
                m_titles.insert(id, {.about = o[u"about"].toObject(), .kind = o[u"kind"].toString(), .asked = o[u"asked"].toInteger()
                    , .knewFiles = o[u"files"].toBool(), .rules = o[u"rules"].toInt(1)});
            }
        }
    }
    // what belongs to nothing
    const QStringList files = QDir(m_folder.data()).entryList(QDir::Files);
    for (const QString &name : files)
    {
        if (!m_titles.contains(BitTorrent::TorrentID::fromString(name.section(u'-', 0, 0))))
            QFile::remove((m_folder / Path(name)).data());
    }
}

void Titles::saveSoon()
{
    if (!m_saveTimer->isActive())
        m_saveTimer->start(3s);
}

void Titles::save()
{
    QJsonObject all;
    for (auto iter = m_titles.cbegin(); iter != m_titles.cend(); ++iter)
    {
        if (m_results.contains(iter.key()))
            continue;
        all[iter.key().toString()] = QJsonObject {{u"about"_s, iter->about}, {u"kind"_s, iter->kind}, {u"asked"_s, iter->asked}
            , {u"files"_s, iter->knewFiles}, {u"rules"_s, iter->rules}};
    }
    QSaveFile file {(specialFolderLocation(SpecialFolder::Data) / Path(u"dio-titles.json"_s)).data()};
    if (file.open(QIODevice::WriteOnly))
    {
        file.write(QJsonDocument(all).toJson(QJsonDocument::Compact));
        file.commit();
    }
}
