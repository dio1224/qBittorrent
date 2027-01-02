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

#include "aboutfacts.h"

#include <algorithm>

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QUrl>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "base/settingvalue.h"
#include "base/types.h"
#include "base/unicodestrings.h"
#include "base/utils/compare.h"
#include "base/utils/misc.h"
#include "base/utils/string.h"
#include "gui/pictures/pictures.h"
#include "gui/search/plexlibrary.h"
#include "gui/search/releaseinfo.h"
#include "gui/tomediawright.h"

using namespace AboutFacts;
using Media = ReleaseInfo::Kind;

namespace
{
    const QString DOT = u" \u00B7 "_s;

    QString tr(const char *text)
    {
        return QCoreApplication::translate("AboutFacts", text);
    }

    // What somebody changed: key -> shown
    SettingValue<QString> &choice()
    {
        static SettingValue<QString> value {u"Dio/PanelFacts"_s};
        return value;
    }

    QHash<QString, bool> &changes()
    {
        static QHash<QString, bool> hash = []
        {
            QHash<QString, bool> known;
            const QJsonObject json = QJsonDocument::fromJson(choice().get().toUtf8()).object();
            for (auto iter = json.constBegin(); iter != json.constEnd(); ++iter)
                known.insert(iter.key(), iter.value().toBool());
            return known;
        }();
        return hash;
    }

    void keepChanges()
    {
        QJsonObject json;
        for (auto iter = changes().cbegin(); iter != changes().cend(); ++iter)
            json[iter.key()] = iter.value();
        choice() = QString::fromUtf8(QJsonDocument(json).toJson(QJsonDocument::Compact));
    }

    QString joined(const QJsonValue &value, const int most, const QString &between = u", "_s)
    {
        if (value.isString())
            return value.toString();
        QStringList list;
        for (const QJsonValue &one : value.toArray())
        {
            if (list.size() < most)
                list.append(one.toString());
        }
        return list.join(between);
    }

    // Names next to each other, and each of them leads to more of theirs
    struct Names
    {
        QString text;
        QList<Spot> spots;
    };

    template <typename Look>
    Names namesOf(const QJsonValue &value, const int most, const Look &look)
    {
        QStringList list;
        if (value.isString())
            list.append(value.toString());
        const QJsonArray all = value.toArray();
        for (const QJsonValue &one : all)
        {
            if (list.size() < most)
                list.append(one.toString());
        }
        list.removeAll(QString());
        Names names;
        for (const QString &name : asConst(list))
        {
            if (!names.text.isEmpty())
                names.text += u", "_s;
            names.spots.append({.from = static_cast<int>(names.text.size()), .length = static_cast<int>(name.size()), .look = look(name)});
            names.text += name;
        }
        return names;
    }

    // "2 hr 49 min", "58 min"
    QString longTime(const qint64 seconds)
    {
        const qint64 minutes = (seconds + 30) / 60;
        if (minutes <= 0)
            return {};
        if (minutes < 60)
            return tr("%1 min").arg(minutes);
        return ((minutes % 60) == 0) ? tr("%1 hr").arg(minutes / 60) : tr("%1 hr %2 min").arg(QString::number(minutes / 60), QString::number(minutes % 60));
    }

    // "3:57", "1:02:10"
    QString clock(const qint64 seconds)
    {
        if (seconds <= 0)
            return {};
        const QString rest = u"%1:%2"_s.arg((seconds / 60) % 60, ((seconds >= 3600) ? 2 : 1), 10, u'0').arg(seconds % 60, 2, 10, u'0');
        return (seconds >= 3600) ? (QString::number(seconds / 3600) + u':' + rest) : rest;
    }

    // When the name says nothing, the biggest file does
    QString symbolOfFile(const QString &largest)
    {
        static const QHash<QString, QString> symbols {{u"zip"_s, u"doc.zipper"_s}, {u"rar"_s, u"doc.zipper"_s}, {u"7z"_s, u"doc.zipper"_s}, {u"gz"_s, u"doc.zipper"_s}
            , {u"iso"_s, u"opticaldisc"_s}, {u"img"_s, u"opticaldisc"_s}, {u"dmg"_s, u"externaldrive"_s}, {u"pkg"_s, u"shippingbox"_s}, {u"exe"_s, u"shippingbox"_s}
            , {u"jpg"_s, u"photo"_s}, {u"jpeg"_s, u"photo"_s}, {u"png"_s, u"photo"_s}, {u"epub"_s, u"book.closed"_s}, {u"pdf"_s, u"doc.richtext"_s}};
        if (Pictures::isVideoFile(largest))
            return u"film"_s;
        if (Pictures::isSoundFile(largest))
            return u"music.note"_s;
        return symbols.value(largest.section(u'.', -1).toLower(), u"doc"_s);
    }

    QString dayText(const QDate &date)
    {
        return date.isValid() ? QLocale().toString(date, u"MMM d, yyyy"_s) : QString();
    }

    QString dayText(const QString &iso)
    {
        return dayText(QDate::fromString(iso, Qt::ISODate));
    }

    // When these episodes were first shown: "2025", or "2012–2013" for a season that ran over New Year
    QString yearsOf(const QJsonArray &episodes)
    {
        int first = 9999;
        int last = 0;
        for (const QJsonValue &value : episodes)
        {
            const int year = QStringView(value[u"aired"].toString()).left(4).toInt();
            if (year > 0)
            {
                first = std::min(first, year);
                last = std::max(last, year);
            }
        }
        return (last <= 0) ? QString() : (first == last) ? QString::number(last) : u"%1\u2013%2"_s.arg(first).arg(last);
    }

    QString momentText(const QDateTime &moment)
    {
        if (!moment.isValid())
            return {};
        return tr("%1 at %2").arg(dayText(moment.date()), QLocale().toString(moment.time(), QLocale::ShortFormat));
    }

    // "~/Downloads"
    QString folderText(const Path &path)
    {
        const QString text = path.toString();
        const QString home = QDir::homePath();
        return text.startsWith(home + u'/') ? (u"~"_s + text.sliced(home.size())) : text;
    }

    QString stateText(const BitTorrent::Torrent *torrent)
    {
        using BitTorrent::TorrentState;
        switch (torrent->state())
        {
        case TorrentState::Downloading:
        case TorrentState::ForcedDownloading:
            return tr("Downloading");
        case TorrentState::StalledDownloading:
            return tr("Waiting for Sources");
        case TorrentState::DownloadingMetadata:
        case TorrentState::ForcedDownloadingMetadata:
            return tr("Asking What's Inside");
        case TorrentState::QueuedDownloading:
        case TorrentState::QueuedUploading:
            return tr("Queued");
        case TorrentState::Uploading:
        case TorrentState::ForcedUploading:
        case TorrentState::StalledUploading:
            return tr("Seeding");
        case TorrentState::StoppedDownloading:
            return tr("Stopped");
        case TorrentState::StoppedUploading:
            return tr("Completed");
        case TorrentState::CheckingDownloading:
        case TorrentState::CheckingUploading:
        case TorrentState::CheckingResumeData:
            return tr("Checking");
        case TorrentState::Moving:
            return tr("Moving");
        case TorrentState::MissingFiles:
            return (ToMediawright::stateOf(torrent) == TorrentState::Moving) ? tr("Going to the NAS") : tr("Files Missing");
        case TorrentState::Error:
            return tr("Error");
        default:
            return {};
        }
    }

    bool hasEnding(const QString &name, const QString &endings)
    {
        static QHash<QString, QRegularExpression> known;
        auto iter = known.find(endings);
        if (iter == known.end())
            iter = known.insert(endings, QRegularExpression(u"\\.(?:%1)$"_s.arg(endings), QRegularExpression::CaseInsensitiveOption));
        return iter->match(name).hasMatch();
    }

    // What the files say when nobody else does
    void partsOfFiles(const QStringList &files, const bool isSound, Head &head)
    {
        const QString endings = isSound ? u"mp3|flac|m4a|m4b|ogg|opus|aac|wav|wma|ape|alac|aiff?|dsf|wv"_s : u"mkv|mp4|avi|m4v|ts|m2ts|mov|wmv|webm|mpe?g"_s;
        QStringList names;
        for (const QString &file : files)
        {
            static const QRegularExpression sample {u"(?:^|[ ._/-])sample(?:[ ._-]|$)"_s, QRegularExpression::CaseInsensitiveOption};
            if (hasEnding(file, endings) && (isSound || !sample.match(file.section(u'/', -1)).hasMatch()))
                names.append(file);
        }
        if ((names.size() < 2) || (names.size() > 400))
            return;
        std::ranges::sort(names, Utils::Compare::NaturalLessThan<Qt::CaseInsensitive>());
        static const QRegularExpression number {u"^\\s*(?:\\d{1,2}-)?(\\d{1,3})(?:\\s*[-._)]+\\s*|\\s+)(?=\\S)"_s};
        static const QRegularExpression ending {u"\\.\\w{2,4}$"_s};
        int count = 0;
        for (const QString &name : asConst(names))
        {
            QString text = name.section(u'/', -1).remove(ending);
            Part part;
            ++count;
            if (isSound)
            {
                const QRegularExpressionMatch match = number.match(text);
                part.number = match.hasMatch() ? QString::number(match.captured(1).toInt()) : QString::number(count);
                text.remove(number);
                text.replace(u'_', u' ');
            }
            else
            {
                const ReleaseInfo::Names episode = parseRelease(text).names;
                part.number = (episode.episode >= 0) ? episode.episodeText() : QString::number(count);
                if ((episode.episode >= 0) && !episode.title.isEmpty())
                    text = tr("Episode %1").arg(episode.episodeText());
            }
            part.name = text.simplified();
            head.parts.append(part);
        }
        head.partsTitle = isSound ? tr("%1 Tracks").arg(head.parts.size()) : tr("%1 Episodes").arg(head.parts.size());
    }

    QStringList badgesOf(const ReleaseInfo &release, const QString &name)
    {
        QStringList badges;
        const Media kind = release.names.kind;
        if ((kind == Media::Music) || (kind == Media::Audiobook))
        {
            static const QRegularExpression lossless {u"\\b(flac|alac|ape|wavpack|dsd|lossless)\\b"_s, QRegularExpression::CaseInsensitiveOption};
            static const QRegularExpression fine {u"\\b24[ -]?bits?\\b|\\b24[-/. ](?:44|48|88|96|176|192)|\\bhi-?res\\b|\\bdsd\\b"_s, QRegularExpression::CaseInsensitiveOption};
            static const QRegularExpression lossy {u"\\b(mp3|aac|m4b|m4a|ogg|opus)\\b"_s, QRegularExpression::CaseInsensitiveOption};
            static const QRegularExpression rate {u"\\b(\\d{2,3}) ?kbps\\b|\\b(320|256|192|128)\\b(?! ?(?:tracks|songs))"_s, QRegularExpression::CaseInsensitiveOption};
            if (lossless.match(name).hasMatch())
            {
                badges.append(fine.match(name).hasMatch() ? tr("Hi-Res Lossless") : tr("Lossless"));
            }
            else if (const QRegularExpressionMatch match = lossy.match(name); match.hasMatch())
            {
                badges.append(match.captured(1).toUpper());
                if (const QRegularExpressionMatch speed = rate.match(name); speed.hasMatch())
                    badges.append(tr("%1 kbps").arg(speed.captured(1).isEmpty() ? speed.captured(2) : speed.captured(1)));
            }
            return badges;
        }
        if ((kind == Media::Book) || (kind == Media::Game))
            return badges;

        if (release.resolution >= 4320)
            badges.append(u"8K"_s);
        else if (release.resolution >= 2160)
            badges.append(u"4K"_s);
        else if (release.resolution > 0)
            badges.append(QString::number(release.resolution) + u'p');
        static const QHash<QString, QString> spelled {{u"DV"_s, u"Dolby Vision"_s}, {u"Atmos"_s, u"Dolby Atmos"_s}};
        if (!release.hdrText.isEmpty() && (release.hdrText != u"SDR"))
            badges.append(spelled.value(release.hdrText, release.hdrText));
        static const QRegularExpression channels {u"^\\d\\.\\d$"_s};
        if (release.audioText == u"2.0")
            badges.append(tr("Stereo"));            // a bare number says nothing next to the others
        else if (channels.match(release.audioText).hasMatch())
            badges.append(tr("%1 Sound").arg(release.audioText));
        else if (!release.audioText.isEmpty())
            badges.append(spelled.value(release.audioText, release.audioText));
        if (!release.sourceText.isEmpty())
            badges.append(release.sourceText);
        return badges;
    }

    // The stars of a film or a show are IMDb's, unless it says whose else they are (Dio, Jan 1)
    QList<AboutFacts::Score> scoresOf(const QJsonObject &about)
    {
        QList<AboutFacts::Score> scores;
        const QString kind = about[u"kind"].toString();
        const bool isWatched = (kind == u"movie") || (kind == u"show");
        if (const QString rating = about[u"rating"].toString(); !rating.isEmpty())
        {
            const QString by = about[u"rated"].toString();
            const QString imdb = about[u"imdb"].toString();
            const bool isImdb = isWatched && by.isEmpty();
            scores.append({.by = (isImdb ? u"IMDb"_s : by), .value = rating
                , .link = ((isImdb && !imdb.isEmpty()) ? u"https://www.imdb.com/title/%1/"_s.arg(imdb) : QString())});
        }
        const QJsonObject told = about[u"scores"].toObject();
        const QString page = told[u"page"].toString();
        if (const QJsonValue critics = told[u"critics"]; critics.isDouble())
            scores.append({.by = u"Rotten Tomatoes"_s, .value = (QString::number(critics.toInt()) + u'%'), .link = page});
        if (const QJsonValue audience = told[u"audience"]; audience.isDouble())
            scores.append({.by = (told[u"critics"].isDouble() ? tr("Audience") : tr("Rotten Tomatoes Audience")), .value = (QString::number(audience.toInt()) + u'%'), .link = page});
        return scores;
    }
}

QString AboutFacts::Score::text() const
{
    return by.isEmpty() ? (u"\u2605 "_s + value) : QString(by + QChar::Nbsp + value);
}

const QList<Kind> &AboutFacts::kinds()
{
    static const QList<Kind> list
    {
        // about it
        {u"poster"_s, tr("Poster or Cover"), Group::About, true},
        {u"backdrop"_s, tr("Background Picture"), Group::About, true},
        {u"logo"_s, tr("Title's Own Lettering"), Group::About, true},
        {u"season"_s, tr("Season and Episode"), Group::About, true},
        {u"episode"_s, tr("Episode Name"), Group::About, true},
        {u"year"_s, tr("Year"), Group::About, true},
        {u"runtime"_s, tr("Length"), Group::About, true},
        {u"genre"_s, tr("Genre"), Group::About, true},
        {u"rating"_s, tr("IMDb, Rotten Tomatoes and Other Ratings"), Group::About, true},
        {u"story"_s, tr("Description"), Group::About, true},
        {u"cast"_s, tr("Actors"), Group::About, true},
        {u"director"_s, tr("Director"), Group::About, true},
        {u"creator"_s, tr("Creator"), Group::About, true},
        {u"artist"_s, tr("Artist"), Group::About, true},
        {u"album"_s, tr("Album"), Group::About, true},
        {u"author"_s, tr("Author"), Group::About, true},
        {u"narrator"_s, tr("Narrator"), Group::About, true},
        {u"series"_s, tr("Series and Part"), Group::About, true},
        {u"developer"_s, tr("Developer"), Group::About, true},
        {u"publisher"_s, tr("Publisher"), Group::About, true},
        {u"label"_s, tr("Record Label"), Group::About, true},
        {u"pages"_s, tr("Pages"), Group::About, true},
        {u"parts"_s, tr("Episodes and Tracks"), Group::About, true},
        {u"released"_s, tr("Release Date"), Group::About, false},
        {u"writer"_s, tr("Writer"), Group::About, false},
        {u"studio"_s, tr("Studio or Network"), Group::About, false},
        {u"status"_s, tr("Still Running or Ended"), Group::About, false},
        {u"country"_s, tr("Country"), Group::About, false},
        {u"language"_s, tr("Language"), Group::About, false},
        {u"awards"_s, tr("Awards"), Group::About, false},
        {u"original"_s, tr("Original Title"), Group::About, false},
        {u"platforms"_s, tr("Platforms"), Group::About, false},
        {u"score"_s, tr("Metacritic Score"), Group::About, false},
        {u"imdb"_s, tr("IMDb Page"), Group::About, false},
        // this version of it
        {u"quality"_s, tr("Quality"), Group::Release, true},
        {u"user"_s, tr("Group or Uploader"), Group::Release, true},
        {u"codec"_s, tr("Codec"), Group::Release, false},
        {u"name"_s, tr("Torrent Name"), Group::Release, false},
        {u"page"_s, tr("Web Page"), Group::Release, false},
        {u"owned"_s, tr("In Your Library"), Group::Release, false},
        // the download
        {u"buttons"_s, tr("Buttons"), Group::Download, true},
        {u"progress"_s, tr("Progress"), Group::Download, true},
        {u"speed"_s, tr("Download Speed"), Group::Download, true},
        {u"eta"_s, tr("Time Left"), Group::Download, true},
        {u"size"_s, tr("Size"), Group::Download, true},
        {u"seeds"_s, tr("Seeds"), Group::Download, true},
        {u"folder"_s, tr("Folder"), Group::Download, true},
        {u"state"_s, tr("Status"), Group::Download, false},
        {u"files"_s, tr("Number of Files"), Group::Download, false},
        {u"downloaded"_s, tr("Downloaded"), Group::Download, false},
        {u"added"_s, tr("Added On"), Group::Download, false},
        {u"completed"_s, tr("Completed On"), Group::Download, false},
        {u"active"_s, tr("Time Active"), Group::Download, false},
        {u"downlimit"_s, tr("Download Limit"), Group::Download, false},
        {u"category"_s, tr("Category"), Group::Download, false},
        {u"tags"_s, tr("Tags"), Group::Download, false},
        // giving it to others
        {u"peers"_s, tr("Peers"), Group::Sharing, false},
        {u"connections"_s, tr("Connections"), Group::Sharing, false},
        {u"uploaded"_s, tr("Uploaded"), Group::Sharing, false},
        {u"upspeed"_s, tr("Upload Speed"), Group::Sharing, false},
        {u"uplimit"_s, tr("Upload Limit"), Group::Sharing, false},
        {u"ratio"_s, tr("Share Ratio"), Group::Sharing, false},
        {u"popularity"_s, tr("Popularity"), Group::Sharing, false},
        {u"lastseen"_s, tr("Last Seen Complete"), Group::Sharing, false},
        {u"reannounce"_s, tr("Reannounce In"), Group::Sharing, false},
        {u"tracker"_s, tr("Tracker"), Group::Sharing, false},
        // for the curious
        {u"availability"_s, tr("Availability"), Group::Technical, false},
        {u"pieces"_s, tr("Pieces"), Group::Technical, false},
        {u"wasted"_s, tr("Wasted"), Group::Technical, false},
        {u"createdby"_s, tr("Created By"), Group::Technical, false},
        {u"createdon"_s, tr("Created On"), Group::Technical, false},
        {u"private"_s, tr("Private"), Group::Technical, false},
        {u"comment"_s, tr("Comment"), Group::Technical, false},
        {u"hash1"_s, tr("Info Hash v1"), Group::Technical, false},
        {u"hash2"_s, tr("Info Hash v2"), Group::Technical, false}
    };
    return list;
}

QString AboutFacts::groupTitle(const Group group)
{
    switch (group)
    {
    case Group::About:
        return tr("About It");
    case Group::Release:
        return tr("This Version");
    case Group::Download:
        return tr("Download");
    case Group::Sharing:
        return tr("Sharing");
    default:
        return tr("Technical");
    }
}

bool AboutFacts::isShown(const QString &key)
{
    if (const auto iter = changes().constFind(key); iter != changes().cend())
        return *iter;
    static const QSet<QString> usual = []
    {
        QSet<QString> set;
        for (const Kind &kind : kinds())
        {
            if (kind.isUsual)
                set.insert(kind.key);
        }
        return set;
    }();
    return usual.contains(key);
}

void AboutFacts::setShown(const QString &key, const bool isShown)
{
    changes().remove(key);
    if (AboutFacts::isShown(key) != isShown)
        changes().insert(key, isShown);
    keepChanges();
}

bool AboutFacts::isUsual()
{
    return changes().isEmpty();
}

void AboutFacts::showUsual()
{
    changes().clear();
    keepChanges();
}

Head AboutFacts::headOf(const BitTorrent::Torrent *torrent, const QJsonObject &about, const ReleaseInfo &release)
{
    const auto files = [torrent]
    {
        QStringList names;
        if (torrent->hasMetadata())
        {
            for (const Path &path : asConst(torrent->filePaths()))
                names.append(path.toString());
        }
        return names;
    };
    const auto largest = [torrent]
    {
        QString name = torrent->name();
        qlonglong most = -1;
        for (int i = 0; i < torrent->filesCount(); ++i)
        {
            if (torrent->fileSize(i) > most)
            {
                most = torrent->fileSize(i);
                name = torrent->filePath(i).filename();
            }
        }
        return name;
    };
    return headOf({.name = torrent->name(), .files = files, .largest = largest}, about, release);
}

Head AboutFacts::headOf(const Thing &thing, const QJsonObject &about, const ReleaseInfo &release)
{
    const ReleaseInfo::Names &names = release.names;
    const QString kind = about[u"kind"].toString();
    const auto text = [&about](const QString &key) { return about[key].toString(); };
    const auto number = [&about](const QString &key) { return about[key].toInt(); };

    Head head;
    head.title = text(u"title"_s);
    if (head.title.isEmpty())
        head.title = names.title.isEmpty() ? thing.name : names.title;
    if (isShown(u"quality"_s))
        head.badges = badgesOf(release, thing.name);

    const bool isShow = (kind == u"show") || (kind.isEmpty() && (names.season >= 0));
    const bool isAlbum = (kind == u"album") || (kind == u"song") || (kind == u"artist") || (kind.isEmpty() && (names.kind == Media::Music));
    const bool isAudiobook = (kind == u"audiobook") || (kind.isEmpty() && (names.kind == Media::Audiobook));
    const bool isBook = (kind == u"book") || (kind.isEmpty() && (names.kind == Media::Book));
    const bool isGame = (kind == u"game") || (kind.isEmpty() && (names.kind == Media::Game));
    head.isSquare = isAlbum || isAudiobook;
    head.symbol = isShow ? u"tv"_s : isAlbum ? u"music.note"_s : isAudiobook ? u"headphones"_s : isBook ? u"book.closed"_s : isGame ? u"gamecontroller"_s
        : ((names.kind == Media::Video) || (kind == u"movie")) ? u"film"_s : symbolOfFile(thing.largest());

    const QJsonObject episode = about[u"episode"].toObject();
    const QString by = isAlbum ? u"artist"_s : (isAudiobook || isBook) ? u"author"_s : isGame ? u"developer"_s : QString();

    // ---- where a click on a name leads
    const QStringList quality = LookFor::qualityOf(release, thing.name);
    const QString maker = joined(about[by], 1).isEmpty() ? names.artist : joined(about[by], 1);
    const auto ofMaker = [&](const QString &name) { return LookFor {.pattern = LookFor::plain(maker + u' ' + name), .name = name, .quality = quality}; };
    if (!text(u"title"_s).isEmpty() || !names.title.isEmpty())
    {
        if (isShow)
            head.titleLook = LookFor::show(head.title, -1, -1, {}, quality);
        else if (kind == u"artist")
            head.titleLook = {.pattern = LookFor::plain(head.title), .name = head.title, .quality = quality};
        else if (!by.isEmpty() && !isGame)
            head.titleLook = ofMaker(head.title);
        else if (isGame)
            head.titleLook = {.pattern = LookFor::plain(head.title), .name = head.title, .quality = {}};
        else if (kind == u"movie" || (names.kind == Media::Video))
            head.titleLook = LookFor::movie(head.title, ((number(u"year"_s) > 0) ? number(u"year"_s) : names.year), quality);
    }

    // ---- the second line
    if (isShow)
    {
        const int season = about.contains(u"season") ? number(u"season"_s) : names.season;
        QString place;
        if (isShown(u"season"_s))
        {
            if (names.episode >= 0)
                place = (season > 0) ? tr("S%1, E%2").arg(QString::number(season), names.episodeText()) : tr("Episode %1").arg(names.episodeText());
            else if (names.lastSeason > names.season)
                place = tr("Seasons %1").arg(names.seasonText().replace(u'-', u'\u2013'));
            else if (season == 0)
                place = tr("Specials");
            else if (names.season > 0)
                place = tr("Season %1").arg(season);
        }
        head.second = place;
        if (!place.isEmpty() && (season > 0) && (names.lastSeason <= names.season))
            head.secondSpots.append({.from = 0, .length = static_cast<int>(place.size()), .look = LookFor::show(head.title, season, -1, {}, quality)});
        if (const QString name = isShown(u"episode"_s) ? episode[u"name"].toString() : QString(); !name.isEmpty())
        {
            if (!head.second.isEmpty())
                head.second += DOT;
            if ((season > 0) && (names.episode >= 0))
                head.secondSpots.append({.from = static_cast<int>(head.second.size()), .length = static_cast<int>(name.size())
                    , .look = LookFor::show(head.title, season, names.episode, name, quality)});
            head.second += name;
        }
    }
    else if (!by.isEmpty() && isShown(by))
    {
        if (kind == u"artist")
        {
            head.second = tr("Discography");
        }
        else
        {
            const QJsonValue whom = (joined(about[by], 1).isEmpty() && !isGame) ? QJsonValue(names.artist) : about[by];
            Names makers = namesOf(whom, 3, [&quality, isGame](const QString &name)
            {
                return LookFor {.pattern = LookFor::plain(name), .name = name, .quality = (isGame ? QStringList() : quality)};
            });
            head.second = makers.text;
            head.secondSpots = makers.spots;
            head.isByName = !makers.text.isEmpty();
        }
    }

    // ---- the line of facts
    if ((kind == u"song") && isShown(u"album"_s))
        head.facts.append(text(u"album"_s));
    if (isShown(u"genre"_s))
        head.facts.append(joined(about[u"genres"], 2));
    if (isShown(u"year"_s))
    {
        const int year = (number(u"year"_s) > 0) ? number(u"year"_s) : names.year;
        const QDate aired = QDate::fromString(episode[u"aired"].toString(), Qt::ISODate);
        const QString seasons = (isShow && (names.episode < 0) && (names.season >= 0)) ? yearsOf(about[u"episodes"].toArray()) : QString();
        if (aired.isValid())
            head.facts.append(dayText(aired));
        else if (!seasons.isEmpty())
            head.facts.append(seasons);
        else if (isShow && (names.episode < 0) && !text(u"years"_s).isEmpty())
            head.facts.append(text(u"years"_s));
        else if (year > 0)
            head.facts.append(QString::number(year));
    }
    if (isShown(u"runtime"_s))
    {
        if (kind == u"song")
            head.facts.append(clock(number(u"length"_s)));
        else if (isAudiobook || isAlbum)
            head.facts.append(longTime(number(u"length"_s)));
        else
            head.facts.append(longTime(60 * ((episode[u"runtime"].toInt() > 0) ? episode[u"runtime"].toInt() : number(u"runtime"_s))));
    }
    if (isBook && isShown(u"pages"_s) && (number(u"pages"_s) > 0))
        head.facts.append(tr("%1 pages").arg(number(u"pages"_s)));
    head.facts.removeAll(QString());
    if (isShown(u"rating"_s))
        head.scores = scoresOf(about);
    if (isShown(u"story"_s))
        head.story = episode[u"plot"].toString().isEmpty() ? text(u"plot"_s) : episode[u"plot"].toString();

    // ---- what it's made of
    if (!isShown(u"parts"_s))
        return head;
    if (const QJsonArray tracks = about[u"tracks"].toArray(); !tracks.isEmpty())
    {
        int disc = 0;
        qint64 length = 0;
        for (const QJsonValue &track : tracks)
        {
            if (track[u"disc"].toInt() != disc)
            {
                disc = track[u"disc"].toInt();
                head.parts.append({.number = {}, .name = tr("Disc %1").arg(disc), .detail = {}, .isHeading = true});
            }
            head.parts.append({.number = QString::number(track[u"number"].toInt()), .name = track[u"name"].toString(), .detail = clock(track[u"length"].toInt())
                , .more = track[u"artist"].toString(), .look = ofMaker(track[u"name"].toString())});
            length += track[u"length"].toInt();
        }
        head.partsTitle = (tracks.size() == 1) ? tr("1 Song") : tr("%1 Songs").arg(tracks.size());
        if (length > 0)
            head.partsTitle += DOT + longTime(length);
    }
    else if (const QJsonArray episodes = about[u"episodes"].toArray(); !episodes.isEmpty())
    {
        const int first = episodes.first()[u"season"].toInt();
        const bool areSeveral = episodes.last()[u"season"].toInt() != first;
        int season = areSeveral ? -1 : first;
        int seasons = areSeveral ? 0 : 1;
        for (const QJsonValue &one : episodes)
        {
            if (one[u"season"].toInt() != season)
            {
                season = one[u"season"].toInt();
                ++seasons;
                head.parts.append({.number = {}, .name = tr("Season %1").arg(season), .detail = {}, .isHeading = true
                    , .look = LookFor::show(head.title, season, -1, {}, quality)});
            }
            const int n = one[u"number"].toInt();
            const int minutes = one[u"runtime"].toInt();
            head.parts.append({.number = QString::number(n), .name = one[u"name"].toString(), .detail = (minutes > 0) ? longTime(60 * minutes) : dayText(one[u"aired"].toString())
                , .isMain = ((names.episode >= 0) && (n >= names.episode) && (n <= std::max(names.episode, names.lastEpisode)))
                , .look = LookFor::show(head.title, season, n, one[u"name"].toString(), quality)});
        }
        head.partsTitle = (areSeveral ? tr("%1 Seasons").arg(seasons) : (first > 0) ? tr("Season %1").arg(first) : tr("Specials"))
            + DOT + ((episodes.size() == 1) ? tr("1 Episode") : tr("%1 Episodes").arg(episodes.size()));
        head.partsLook = areSeveral ? head.titleLook : LookFor::show(head.title, first, -1, {}, quality);
    }
    else if (isAlbum || isAudiobook)
    {
        partsOfFiles(thing.files(), true, head);
    }
    else if (isShow && (names.episode < 0))
    {
        partsOfFiles(thing.files(), false, head);
    }
    return head;
}

QList<Fact> AboutFacts::factsOf(const QString &torrentName, const QJsonObject &about, const ReleaseInfo &release)
{
    const QString kind = about[u"kind"].toString();
    const auto text = [&about](const QString &key) { return about[key].toString(); };

    QList<Fact> facts;
    const auto add = [&facts](const QString &key, const QString &label, const QString &value, const QString &link = {}, const int lines = 2)
    {
        if (!value.trimmed().isEmpty() && isShown(key))
            facts.append({.key = key, .label = label, .text = value.trimmed(), .link = link, .lines = lines});
    };

    const QStringList quality = LookFor::qualityOf(release, torrentName);
    const auto addNames = [&](const QString &key, const QString &label, const QJsonValue &value, const int most, const bool isPerson, const int lines = 2)
    {
        const Names names = namesOf(value, most, [&quality, isPerson](const QString &name)
        {
            return isPerson ? LookFor::person(name, quality) : LookFor {.pattern = LookFor::plain(name), .name = name, .quality = quality};
        });
        const qsizetype before = facts.size();
        add(key, label, names.text, {}, lines);
        if (facts.size() > before)
            facts.last().spots = names.spots;
    };

    // ---- about it. What's in the lines at the top isn't said twice
    addNames(u"director"_s, tr("Director"), about[u"director"], 3, true);
    addNames(u"creator"_s, tr("Created By"), about[u"creator"], 3, true);
    const qsizetype beforeCast = facts.size();
    addNames(u"cast"_s, tr("Starring"), about[u"cast"], 5, true, 4);
    if (const QJsonObject faces = about[u"faces"].toObject(); !faces.isEmpty() && (facts.size() > beforeCast))
    {
        for (const Spot &spot : asConst(facts.last().spots))
            facts.last().faces.append(faces[facts.last().text.mid(spot.from, spot.length)].toString());
    }
    addNames(u"narrator"_s, tr("Narrated By"), about[u"narrator"], 3, false);
    if (const QString series = text(u"series"_s); !series.isEmpty())
    {
        const qsizetype before = facts.size();
        add(u"series"_s, tr("Series"), (text(u"part"_s).isEmpty() ? series : tr("%1, Book %2").arg(series, text(u"part"_s))));
        if (facts.size() > before)
            facts.last().spots.append({.from = 0, .length = static_cast<int>(series.size()), .look = {.pattern = LookFor::plain(series), .name = series, .quality = quality}});
    }
    if (const int track = about[u"track"].toInt(); (kind == u"song") && (track > 0))
        add(u"parts"_s, tr("Track"), ((about[u"count"].toInt() > 0) ? tr("%1 of %2").arg(QString::number(track), QString::number(about[u"count"].toInt())) : QString::number(track)));
    addNames(u"label"_s, tr("Label"), about[u"label"], 1, false);
    addNames(u"publisher"_s, tr("Publisher"), about[u"publisher"], 1, false);
    addNames(u"writer"_s, tr("Writer"), about[u"writer"], 3, true);
    const QString released = text(u"out"_s).isEmpty() ? dayText(text(u"released"_s)) : text(u"out"_s);
    // for a game the day says more than the year
    if (kind != u"game")
        add(u"released"_s, tr("Released"), released);
    else if (isShown(u"released"_s) || isShown(u"year"_s))
        facts.append({.key = u"released"_s, .label = tr("Released"), .text = released, .link = {}});
    addNames(u"studio"_s, ((kind == u"show") ? tr("Network") : tr("Studio")), about[(text(u"network"_s).isEmpty() ? u"studio"_s : u"network"_s)], 2, true);
    add(u"status"_s, tr("Status of the Show"), text(u"status"_s));
    add(u"country"_s, tr("Country"), joined(about[u"country"], 3));
    add(u"language"_s, tr("Language"), joined(about[u"language"], 3));
    add(u"awards"_s, tr("Awards"), text(u"awards"_s), {}, 3);
    add(u"original"_s, tr("Original Title"), text(u"original"_s));
    add(u"platforms"_s, tr("Platforms"), joined(about[u"platforms"], 4));
    if (const int score = about[u"score"].toInt(); score > 0)
        add(u"score"_s, tr("Metacritic"), QString::number(score));
    if (const QString imdb = text(u"imdb"_s); !imdb.isEmpty())
        add(u"imdb"_s, tr("IMDb"), imdb, (u"https://www.imdb.com/title/%1/"_s.arg(imdb)));
    return facts;
}

QList<Fact> AboutFacts::factsOf(const BitTorrent::Torrent *torrent, const QJsonObject &about, const ReleaseInfo &release)
{
    using Utils::Misc::friendlyUnit;
    const bool isRunning = !torrent->isFinished();
    const bool isKnown = torrent->hasMetadata();

    QList<Fact> facts = factsOf(torrent->name(), about, release);
    const auto add = [&facts](const QString &key, const QString &label, const QString &value, const QString &link = {}, const int lines = 2)
    {
        if (!value.trimmed().isEmpty() && isShown(key))
            facts.append({.key = key, .label = label, .text = value.trimmed(), .link = link, .lines = lines});
    };

    // ---- this version of it
    const auto *pictures = Pictures::instance();
    QStringList users;
    if (!release.names.group.isEmpty())
        users.append(release.names.group);
    for (const MoreFrom::Uploader &uploader : asConst(pictures->uploadersOf(torrent->id())))
    {
        if (!users.contains(uploader.name, Qt::CaseInsensitive))
            users.append(uploader.name);
    }
    add(u"user"_s, tr("From"), users.join(DOT), u"user:"_s);
    add(u"codec"_s, tr("Codec"), release.codec);
    add(u"name"_s, tr("Torrent Name"), torrent->name(), {}, 4);
    if (const QString page = pictures->pageOf(torrent->id()); !page.isEmpty())
        add(u"page"_s, tr("Web Page"), QUrl(page).host(), page);
    if (isShown(u"owned"_s))
    {
        const PlexLibrary::Match match = PlexLibrary::instance()->lookup(torrent->name(), release);
        using State = PlexLibrary::Match::State;
        const bool isWorse = (match.state == State::Worse) || (match.state == State::DownloadingWorse);
        add(u"owned"_s, tr("In Your Library"), ((match.state == State::Yes) ? tr("Yes") : isWorse ? match.text : (match.state == State::Unknown) ? QString() : tr("No")));
    }

    // ---- the download
    if (isRunning)
    {
        if (isKnown)
            add(u"progress"_s, tr("Progress"), Utils::String::fromDouble((torrent->progress() * 100), 1) + u'%');
        if (torrent->downloadPayloadRate() > 0)
            add(u"speed"_s, tr("Speed"), friendlyUnit(torrent->downloadPayloadRate(), true));
        if (const qlonglong eta = torrent->eta(); (eta > 0) && (eta < MAX_ETA))
            add(u"eta"_s, tr("Time Left"), Utils::Misc::durationInWords(eta, MAX_ETA));
    }
    if (isKnown)
        add(u"size"_s, tr("Size"), friendlyUnit(torrent->totalSize()));
    const auto outOf = [](const int here, const int all) { return (all > here) ? tr("%1 of %2").arg(QString::number(here), QString::number(all)) : QString::number(here); };
    add(u"seeds"_s, tr("Seeds"), outOf(torrent->seedsCount(), torrent->totalSeedsCount()));
    add(u"folder"_s, tr("Folder"), folderText(torrent->savePath()), u"folder:"_s);
    add(u"state"_s, tr("Status"), stateText(torrent));
    if (isKnown)
        add(u"files"_s, tr("Files"), QString::number(torrent->filesCount()));
    add(u"downloaded"_s, tr("Downloaded"), tr("%1 (%2 this session)").arg(friendlyUnit(torrent->totalDownload()), friendlyUnit(torrent->totalPayloadDownload())));
    add(u"added"_s, tr("Added"), momentText(torrent->addedTime()));
    add(u"completed"_s, tr("Completed"), momentText(torrent->completedTime()));
    add(u"active"_s, tr("Time Active"), (torrent->isFinished() ? tr("%1 (seeded for %2)").arg(Utils::Misc::durationInWords(torrent->activeTime()), Utils::Misc::durationInWords(torrent->finishedTime()))
        : Utils::Misc::durationInWords(torrent->activeTime())));
    add(u"downlimit"_s, tr("Download Limit"), ((torrent->downloadLimit() <= 0) ? tr("None") : friendlyUnit(torrent->downloadLimit(), true)));
    add(u"category"_s, tr("Category"), torrent->category());
    if (isShown(u"tags"_s))
    {
        QStringList tags;
        for (const Tag &tag : asConst(torrent->tags()))
            tags.append(tag.toString());
        add(u"tags"_s, tr("Tags"), tags.join(u", "_s));
    }

    // ---- giving it to others
    const auto ratioText = [](const qreal ratio) { return (ratio >= BitTorrent::Torrent::MAX_RATIO) ? C_INFINITY : Utils::String::fromDouble(ratio, 2); };
    add(u"peers"_s, tr("Peers"), outOf(torrent->leechsCount(), torrent->totalLeechersCount()));
    add(u"connections"_s, tr("Connections"), ((torrent->connectionsLimit() < 0) ? QString::number(torrent->connectionsCount())
        : tr("%1 (%2 max)").arg(QString::number(torrent->connectionsCount()), QString::number(torrent->connectionsLimit()))));
    add(u"uploaded"_s, tr("Uploaded"), tr("%1 (%2 this session)").arg(friendlyUnit(torrent->totalUpload()), friendlyUnit(torrent->totalPayloadUpload())));
    add(u"upspeed"_s, tr("Upload Speed"), friendlyUnit(torrent->uploadPayloadRate(), true));
    add(u"uplimit"_s, tr("Upload Limit"), ((torrent->uploadLimit() <= 0) ? tr("None") : friendlyUnit(torrent->uploadLimit(), true)));
    add(u"ratio"_s, tr("Share Ratio"), ratioText(torrent->realRatio()));
    add(u"popularity"_s, tr("Popularity"), ratioText(torrent->popularity()));
    add(u"lastseen"_s, tr("Last Seen Complete"), (torrent->lastSeenComplete().isValid() ? momentText(torrent->lastSeenComplete()) : tr("Never")));
    add(u"reannounce"_s, tr("Reannounce In"), Utils::Misc::durationInWords(torrent->nextAnnounce()));
    add(u"tracker"_s, tr("Tracker"), QUrl(torrent->currentTracker()).host());

    // ---- for the curious
    if (isRunning && isKnown)
        add(u"availability"_s, tr("Availability"), Utils::String::fromDouble(torrent->distributedCopies(), 3));
    if (isKnown)
    {
        add(u"pieces"_s, tr("Pieces"), tr("%1 \u00D7 %2 (have %3)").arg(QString::number(torrent->piecesCount()), Utils::Misc::friendlyPieceSize(torrent->pieceLength()), QString::number(torrent->piecesHave())));
        add(u"wasted"_s, tr("Wasted"), friendlyUnit(torrent->wastedSize()));
        add(u"createdby"_s, tr("Created By"), torrent->creator());
        add(u"createdon"_s, tr("Created"), momentText(torrent->creationDate()));
        add(u"private"_s, tr("Private"), (torrent->isPrivate() ? tr("Yes") : tr("No")));
        static const QRegularExpression link {u"https?://[^\\s\"'<>]+"_s, QRegularExpression::CaseInsensitiveOption};
        add(u"comment"_s, tr("Comment"), torrent->comment(), link.match(torrent->comment()).captured(0), 4);
    }
    if (torrent->infoHash().v1().isValid())
        add(u"hash1"_s, tr("Info Hash v1"), torrent->infoHash().v1().toString(), {}, 3);
    if (torrent->infoHash().v2().isValid())
        add(u"hash2"_s, tr("Info Hash v2"), torrent->infoHash().v2().toString(), {}, 4);
    return facts;
}
