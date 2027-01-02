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

#include "phoneabout.h"

#include <algorithm>

#include <QJsonArray>
#include <QJsonObject>

#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "gui/pictures/phonepictures.h"
#include "gui/pictures/pictures.h"
#include "gui/pictures/titles.h"
#include "gui/search/releaseinfo.h"
#include "aboutfacts.h"

namespace
{
    const int MOST_FILES = 400;

    // A text, and what a tap on it looks for
    QJsonArray name(const QString &text, const LookFor &look)
    {
        return {text, (look.isEmpty() ? QJsonValue() : QJsonValue(look.toJson()))};
    }

    // The names in it, and what's between them
    QJsonArray pieces(const QString &text, const QList<AboutFacts::Spot> &spots)
    {
        QJsonArray list;
        int at = 0;
        for (const AboutFacts::Spot &spot : spots)
        {
            if (spot.from > at)
                list.append(name(text.mid(at, (spot.from - at)), {}));
            list.append(name(text.mid(spot.from, spot.length), spot.look));
            at = spot.from + spot.length;
        }
        if (at < text.size())
            list.append(name(text.mid(at), {}));
        return list;
    }

    // Only the names, when there's nothing else in it
    QJsonArray names(const QString &text, const QList<AboutFacts::Spot> &spots)
    {
        QStringList all;
        QJsonArray list;
        for (const AboutFacts::Spot &spot : spots)
        {
            all.append(text.mid(spot.from, spot.length));
            list.append(name(all.last(), spot.look));
        }
        return (all.join(u", "_s) == text) ? list : QJsonArray {name(text, (spots.isEmpty() ? LookFor() : spots.first().look))};
    }

    // Where the page gets its artwork from. Some of it may be on its way
    QJsonObject artOf(const BitTorrent::TorrentID &id, bool &isBusy)
    {
        QJsonObject art;
        const auto *titles = Titles::instance();
        for (const auto &[key, which] : {std::pair(u"wide"_s, Titles::Art::Backdrop), std::pair(u"poster"_s, Titles::Art::Poster), std::pair(u"logo"_s, Titles::Art::Logo)})
        {
            if (!titles->hasArt(id, which))
                continue;
            if (titles->artFile(id, which).exists())
                art[key] = u"/api/art/%1-%2"_s.arg(id.toString(), Titles::nameOf(which));
            else
                isBusy = true;
        }
        return art;
    }

    QJsonObject told(const AboutFacts::Head &head, const QList<AboutFacts::Fact> &facts, const QJsonObject &art, const QJsonArray &files, const bool isBusy)
    {
        QJsonArray rows;
        for (const AboutFacts::Fact &fact : facts)
        {
            QJsonArray who = names(fact.text, fact.spots);
            // and what they look like
            for (qsizetype i = 0; (who.size() == fact.faces.size()) && (i < who.size()); ++i)
            {
                QJsonArray one = who[i].toArray();
                one.append(fact.faces[i].isEmpty() ? QJsonValue() : PhonePictures::instance()->list({Picture {.small = fact.faces[i], .big = {}, .via = {}}}).at(0));
                who[i] = one;
            }
            QJsonObject row {{u"k"_s, fact.label}, {u"v"_s, who}, {u"who"_s, (fact.key == u"cast")}};
            if (fact.link.startsWith(u"http"))
                row[u"link"_s] = fact.link;
            rows.append(row);
        }
        QJsonArray parts;
        for (const AboutFacts::Part &part : head.parts)
            parts.append(QJsonArray {part.number, part.name, part.detail, part.more, part.isMain, part.isHeading, name({}, part.look).at(1)});

        QJsonArray scores;
        for (const AboutFacts::Score &score : head.scores)
            scores.append(QJsonArray {score.by, score.value, score.link});

        return {
            {u"ok"_s, true}, {u"busy"_s, isBusy}, {u"title"_s, name(head.title, head.titleLook)}, {u"second"_s, pieces(head.second, head.secondSpots)}, {u"byName"_s, head.isByName},
            {u"facts"_s, QJsonArray::fromStringList(head.facts)}, {u"scores"_s, scores}, {u"badges"_s, QJsonArray::fromStringList(head.badges)}, {u"story"_s, head.story},
            {u"square"_s, head.isSquare}, {u"art"_s, art}, {u"rows"_s, rows}, {u"partsTitle"_s, name(head.partsTitle, head.partsLook)}, {u"parts"_s, parts}, {u"files"_s, files}
        };
    }
}

QJsonObject PhoneAbout::of(const BitTorrent::Torrent *torrent)
{
    auto *titles = Titles::instance();
    const BitTorrent::TorrentID id = torrent->id();
    QJsonObject about;
    QJsonObject art;
    bool isBusy = false;
    if (titles)
    {
        titles->want(torrent, true);
        about = titles->of(id);
        isBusy = titles->isLooking(id);
        art = artOf(id, isBusy);
    }

    const ReleaseInfo release = parseRelease(torrent->name());
    QJsonArray files;
    if (torrent->hasMetadata())
    {
        const QList<qreal> progress = torrent->filesProgress();
        for (int i = 0; i < std::min(torrent->filesCount(), MOST_FILES); ++i)
            files.append(QJsonArray {torrent->filePath(i).toString(), torrent->fileSize(i), progress.value(i)});
    }
    return told(AboutFacts::headOf(torrent, about, release), AboutFacts::factsOf(torrent, about, release), art, files, isBusy);
}

QJsonObject PhoneAbout::of(const AboutPanel::Result &result)
{
    QJsonObject art;
    bool isBusy = false;
    if (const auto *titles = Titles::instance(); titles && result.title.isValid())
    {
        isBusy = titles->isLooking(result.title);
        art = artOf(result.title, isBusy);
    }
    return told(result.head, result.facts, art, {}, isBusy);
}
