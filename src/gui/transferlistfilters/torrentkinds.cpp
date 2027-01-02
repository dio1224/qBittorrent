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

#include "torrentkinds.h"

#include <algorithm>
#include <array>

#include <QCoreApplication>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>
#include <QVariantHash>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "base/path.h"
#include "gui/pictures/pictures.h"
#include "gui/pictures/picturerow.h"
#include "gui/pictures/titles.h"
#include "gui/search/releaseinfo.h"

using namespace BitTorrent;

namespace
{
    enum Inside
    {
        Video,
        Audio,
        Spoken,
        Text,
        Play,
        Program,

        INSIDES
    };

    // what a file is by its ending. -1: it goes with something else
    int insideOf(const QString &ending)
    {
        static const QHash<QString, int> all = []
        {
            QHash<QString, int> hash;
            const auto add = [&hash](const Inside inside, const QStringList &endings)
            {
                for (const QString &one : endings)
                    hash.insert((u'.' + one), inside);
            };
            add(Video, {u"mkv"_s, u"mp4"_s, u"m4v"_s, u"avi"_s, u"mov"_s, u"wmv"_s, u"webm"_s, u"ts"_s, u"m2ts"_s, u"mts"_s, u"mpg"_s, u"mpeg"_s, u"vob"_s, u"flv"_s, u"ogv"_s, u"divx"_s});
            add(Audio, {u"flac"_s, u"mp3"_s, u"m4a"_s, u"aac"_s, u"alac"_s, u"ape"_s, u"wav"_s, u"ogg"_s, u"opus"_s, u"wv"_s, u"dsf"_s, u"dff"_s, u"aiff"_s});
            add(Spoken, {u"m4b"_s, u"aax"_s, u"aaxc"_s});
            add(Text, {u"epub"_s, u"mobi"_s, u"azw3"_s, u"azw"_s, u"pdf"_s, u"cbr"_s, u"cbz"_s, u"djvu"_s, u"fb2"_s});
            add(Play, {u"nsp"_s, u"nsz"_s, u"xci"_s, u"xcz"_s, u"3ds"_s, u"cia"_s, u"nds"_s, u"gba"_s, u"gbc"_s, u"n64"_s, u"z64"_s, u"sfc"_s, u"wbfs"_s, u"rvz"_s, u"wua"_s, u"chd"_s, u"cso"_s, u"vpk"_s});
            add(Program, {u"dmg"_s, u"pkg"_s, u"exe"_s, u"msi"_s, u"iso"_s, u"img"_s, u"deb"_s, u"apk"_s, u"ipa"_s, u"appimage"_s, u"bin"_s});
            return hash;
        }();
        return all.value(ending.toLower(), -1);
    }

    bool isEpisode(const QString &name)
    {
        static const QRegularExpression words {u"\\bs\\d{1,2}[ ._-]?e\\d{1,3}|\\b\\d{1,2}x\\d{2,3}\\b|\\bseasons?\\b[ ._-]?\\d|\\bs\\d{2}\\b|\\b(?:episode|ep)[ ._-]?\\d{1,4}\\b"_s, QRegularExpression::CaseInsensitiveOption};
        return words.match(name).hasMatch();
    }

    // The same as in dio_artwork.py
    bool isPrivate(const QString &name)
    {
        static const QRegularExpression words {u"\\bxxx\\b|\\b(onlyfans|manyvids|brazzers|jav)\\b"_s, QRegularExpression::CaseInsensitiveOption};
        static const QRegularExpression scene {u"^\\[?[\\w' ]{3,40}\\]?[ -]+\\(?\\d\\d[ .-]\\d\\d[ .-]\\d\\d\\b"_s, QRegularExpression::UseUnicodePropertiesOption};
        static const QRegularExpression dots {u"(?<!\\d)\\.|\\.(?!\\d)|_"_s};
        const QString plain = QString(name).replace(dots, u" "_s).simplified();
        return words.match(plain).hasMatch() || scene.match(plain).hasMatch();
    }

    bool isPrivateSite(const QString &page)
    {
        static const QRegularExpression names {u"xxx|porn|adult|hentai|sukebei"_s, QRegularExpression::CaseInsensitiveOption};
        return names.match(QUrl(page).host()).hasMatch();
    }
}

TorrentKinds *TorrentKinds::instance()
{
    static TorrentKinds *kinds = new TorrentKinds;
    return kinds;
}

TorrentKinds::TorrentKinds()
    : QObject(qApp)
    , m_setting {u"TransferList/Kinds"_s}
{
    const QVariantHash chosen = m_setting.get();
    for (auto iter = chosen.cbegin(); iter != chosen.cend(); ++iter)
    {
        if (const int kind = iter->toInt(); (kind >= 0) && (kind < COUNT))
            m_chosen.insert(TorrentID::fromString(iter.key()), static_cast<Kind>(kind));
    }
    connect(Session::instance(), &Session::torrentAboutToBeRemoved, this, [this](const Torrent *torrent)
    {
        m_known.remove(torrent->id());
        if (m_chosen.contains(torrent->id()))
            choose({torrent->id()}, Automatic);
    });
    // it may look like something else now
    connect(Session::instance(), &Session::torrentMetadataReceived, this, &TorrentKinds::changed);
    if (const auto *titles = Titles::instance())
    {
        connect(titles, &Titles::changed, this, [this](const TorrentID &id)
        {
            if (m_known.remove(id))
                emit changed();
        });
    }
}

TorrentKinds::Kind TorrentKinds::chosen(const TorrentID &id) const
{
    return m_chosen.value(id, Automatic);
}

void TorrentKinds::choose(const QList<TorrentID> &ids, const Kind kind)
{
    for (const TorrentID &id : ids)
    {
        if (kind == Automatic)
            m_chosen.remove(id);
        else
            m_chosen.insert(id, kind);
    }
    QVariantHash all;
    for (auto iter = m_chosen.cbegin(); iter != m_chosen.cend(); ++iter)
        all.insert(iter.key().toString(), static_cast<int>(iter.value()));
    m_setting = all;
    emit changed();
}

TorrentKinds::Kind TorrentKinds::of(const Torrent *torrent)
{
    if (const auto iter = m_chosen.constFind(torrent->id()); iter != m_chosen.cend())
        return *iter;

    const QString name = torrent->name();
    const bool knowsFiles = torrent->hasMetadata();
    const auto *titles = Titles::instance();
    const bool knowsTitle = titles && titles->isKnown(torrent->id());
    Known &known = m_known[torrent->id()];
    if ((known.name != name) || (known.knewFiles != knowsFiles) || (known.knewTitle != knowsTitle))
        known = {.kind = guess(torrent), .name = name, .knewFiles = knowsFiles, .knewTitle = knowsTitle};
    return known.kind;
}

TorrentKinds::Kind TorrentKinds::guess(const Torrent *torrent)
{
    const QString name = torrent->name();
    const QString page = Pictures::instance() ? Pictures::instance()->pageOf(torrent->id()) : QString();
    if (isPrivate(name) || isPrivateSite(page))
        return Adult;

    const ReleaseInfo::Names names = parseRelease(name).names;
    const QString found = Titles::instance() ? Titles::instance()->of(torrent->id()).value(u"kind"_s).toString() : QString();
    bool isShow = (names.season >= 0) || (names.episode >= 0) || (found == u"show") || isEpisode(name);

    // what takes the most room
    int inside = -1;
    if (torrent->hasMetadata())
    {
        std::array<qint64, INSIDES> sizes {};
        for (int i = 0; i < torrent->filesCount(); ++i)
        {
            const Path path = torrent->filePath(i);
            const int one = insideOf(path.extension());
            if (one < 0)
                continue;
            sizes[one] += torrent->fileSize(i);
            if ((one == Video) && isEpisode(path.filename()))
                isShow = true;
        }
        if (const auto most = std::ranges::max_element(sizes); *most > 0)
            inside = static_cast<int>(std::distance(sizes.begin(), most));
    }

    switch (inside)
    {
    case Video:
        return isShow ? Shows : Movies;
    case Audio:
        return (names.kind == ReleaseInfo::Kind::Audiobook) ? Audiobooks : Music;
    case Spoken:
        return Audiobooks;
    case Text:
        return Books;
    case Play:
        return Games;
    case Program:
        return ((names.kind == ReleaseInfo::Kind::Game) || (PictureRow::kindOf(name) == PictureRow::Kind::Game) || (found == u"game")) ? Games : Apps;
    default:
        break;
    }

    switch (names.kind)
    {
    case ReleaseInfo::Kind::Video:
        return isShow ? Shows : Movies;
    case ReleaseInfo::Kind::Music:
        return Music;
    case ReleaseInfo::Kind::Audiobook:
        return Audiobooks;
    case ReleaseInfo::Kind::Book:
        return Books;
    case ReleaseInfo::Kind::Game:
        return Games;
    case ReleaseInfo::Kind::Other:
        break;
    }
    switch (PictureRow::kindOf(name))
    {
    case PictureRow::Kind::Video:
        return isShow ? Shows : Movies;
    case PictureRow::Kind::Music:
        return Music;
    case PictureRow::Kind::Book:
        return Books;
    case PictureRow::Kind::Game:
        return Games;
    case PictureRow::Kind::Other:
        break;
    }
    return (found == u"movie") ? Movies : (found == u"show") ? Shows : (found == u"album") ? Music : (found == u"book") ? Books : (found == u"game") ? Games : Other;
}

QString TorrentKinds::nameOf(const Kind kind)
{
    switch (kind)
    {
    case Movies:
        return tr("Movies");
    case Shows:
        return tr("TV Shows");
    case Music:
        return tr("Music");
    case Audiobooks:
        return tr("Audiobooks");
    case Books:
        return tr("Books");
    case Games:
        return tr("Games");
    case Apps:
        return tr("Apps");
    case Adult:
        return tr("Adult Videos");
    default:
        return tr("Other");
    }
}

QString TorrentKinds::symbolOf(const Kind kind)
{
    switch (kind)
    {
    case Movies:
        return u"film"_s;
    case Shows:
        return u"tv"_s;
    case Music:
        return u"music.note"_s;
    case Audiobooks:
        return u"headphones"_s;
    case Books:
        return u"book"_s;
    case Games:
        return u"gamecontroller"_s;
    case Apps:
        return u"app.dashed"_s;
    case Adult:
        return u"lock"_s;
    default:
        return u"doc"_s;
    }
}
