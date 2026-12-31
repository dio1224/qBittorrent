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

#include "lookfor.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>

#include "base/global.h"
#include "releaseinfo.h"
#include "searchsortmodel.h"

namespace
{
    QString tr(const char *text)
    {
        return QCoreApplication::translate("LookFor", text);
    }
}

QStringList LookFor::filterRows() const
{
    using Rule = SearchSortModel::FilterRule;
    QStringList rows;
    for (const QString &word : quality)
    {
        // "DV" isn't a part of "DVD"
        const auto op = (word.size() <= 3) ? Rule::Op::ContainsWord : Rule::Op::Contains;
        rows.append(QStringList {QString::number(static_cast<int>(Rule::Field::Name)), QString::number(static_cast<int>(op)), u"1"_s, word}.join(u'|'));
    }
    return rows;
}

QString LookFor::tip() const
{
    const QString what = isPerson ? tr("Find everything with %1").arg(name) : tr("Find %1").arg(name);
    return quality.isEmpty() ? what : tr("%1 in %2").arg(what, quality.join(u' '));
}

QStringList LookFor::qualityOf(const ReleaseInfo &release, const QString &name)
{
    using Kind = ReleaseInfo::Kind;
    static const auto first = [](const QString &text, const QString &pattern)
    {
        return QRegularExpression(pattern, QRegularExpression::CaseInsensitiveOption).match(text).captured(1).toUpper();
    };
    const Kind kind = release.names.kind;
    QStringList words;
    if ((kind == Kind::Music) || (kind == Kind::Audiobook))
        words.append(first(name, u"\\b(flac|alac|dsd|mp3|aac|m4b)\\b"_s));
    else if (kind == Kind::Book)
        words.append(first(name, u"\\b(epub|mobi|azw3|pdf|cbr|cbz)\\b"_s));
    else if (kind != Kind::Game)
    {
        if (release.resolution > 0)
            words.append(resolutionText(release.resolution));
        if (release.hdrText.startsWith(u"DV"))
            words.append(u"DV"_s);
        else if (release.hdrText.startsWith(u"HDR"))
            words.append(u"HDR"_s);
        // a copy of the disc, one made from it, or one from the web
        if (release.sourceText == u"REMUX")
            words.append(u"REMUX"_s);
        else if (release.sourceText == u"Blu-ray")
            words.append(u"BluRay"_s);
        else if (release.sourceText.startsWith(u"WEB"))
            words.append(u"WEB"_s);
    }
    words.removeAll(QString());
    return words;
}

QString LookFor::plain(const QString &title)
{
    static const QRegularExpression silent {u"['\u2019\u2018`\u00B4]"_s};
    static const QRegularExpression other {u"[^\\p{L}\\p{N}]+"_s};
    QString text = title.normalized(QString::NormalizationForm_D);
    text.removeIf([](const QChar c) { return c.category() == QChar::Mark_NonSpacing; });
    return text.remove(silent).replace(other, u" "_s).simplified();
}

LookFor LookFor::movie(const QString &title, const int year, const QStringList &quality)
{
    const QString words = plain(title);
    return {.pattern = (words.isEmpty() || (year <= 0)) ? words : (words + u' ' + QString::number(year)), .name = title, .quality = quality};
}

LookFor LookFor::show(const QString &title, const int season, const int episode, const QString &name, const QStringList &quality)
{
    const auto two = [](const int number) { return QString::number(number).rightJustified(2, u'0'); };
    LookFor look {.pattern = plain(title), .name = title, .quality = quality};
    if (look.pattern.isEmpty() || (season < 0))
        return look;
    look.pattern += u" S" + two(season);
    look.name = tr("%1, Season %2").arg(title, QString::number(season));
    if (episode >= 0)
    {
        look.pattern += u'E' + two(episode);
        look.name = name.isEmpty() ? tr("%1, Episode %2").arg(look.name, QString::number(episode)) : tr("\u201C%1\u201D").arg(name);
    }
    return look;
}

LookFor LookFor::person(const QString &name, const QStringList &quality)
{
    return {.pattern = plain(name), .name = name, .isPerson = true, .quality = quality};
}

QJsonObject LookFor::toJson() const
{
    return {{u"pattern"_s, pattern}, {u"name"_s, name}, {u"person"_s, isPerson}, {u"quality"_s, QJsonArray::fromStringList(quality)}};
}

LookFor LookFor::fromJson(const QJsonObject &json)
{
    QStringList quality;
    for (const QJsonValue &word : json[u"quality"_s].toArray())
        quality.append(word.toString());
    if (json.contains(u"pattern"))
        return {.pattern = json[u"pattern"_s].toString().simplified(), .name = json[u"name"_s].toString(), .isPerson = json[u"person"_s].toBool(), .quality = quality};

    const QString kind = json[u"kind"_s].toString();
    const QString title = json[u"title"_s].toString();
    if (kind == u"person")
        return person(title, quality);
    if (kind == u"show")
        return show(title, json[u"season"_s].toInt(-1), json[u"episode"_s].toInt(-1), json[u"name"_s].toString(), quality);
    return movie(title, json[u"year"_s].toInt(), quality);
}
