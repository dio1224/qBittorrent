/*
 * Bittorrent Client using Qt and libtorrent.
 * Dio's build: reads quality and identity out of release names
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 */

#include "releaseinfo.h"

#include <algorithm>
#include <utility>

#include <QList>
#include <QRegularExpression>

#include "base/global.h"

namespace
{
    // Patterns run on the lowercase name. "Word" edges are any non-letter/digit,
    // so "DV" matches "...DV.HDR10..." but not "DVD".
    QRegularExpression re(const QString &pattern)
    {
        return QRegularExpression(pattern, QRegularExpression::UseUnicodePropertiesOption);
    }

    bool has(const QString &text, const QRegularExpression &regex)
    {
        return regex.match(text).hasMatch();
    }

    const QRegularExpression &tokenSplitter()
    {
        static const QRegularExpression splitter {u"[^\\p{L}\\p{N}]+"_s};
        return splitter;
    }

    // Tokens that start the technical part of a name ("...2010.2160p.BluRay...")
    bool isQualityToken(const QString &token)
    {
        static const QRegularExpression quality {u"^(2160p|1080p|1080i|720p|576p|480p|4k|uhd|bluray|bdrip|brrip|remux|bdremux|web|webdl|webrip|hdtv|dvdrip|dvd|x264|x265|h264|h265|hevc|avc|hdr|hdr10|dv|dovi|proper|repack|extended|unrated|remastered|imax|internal|limited|complete)$"_s};
        return quality.match(token).hasMatch();
    }

    bool isYear(const QString &token)
    {
        if (token.size() != 4)
            return false;
        bool ok = false;
        const int value = token.toInt(&ok);
        return ok && (value >= 1900) && (value <= 2100);
    }

    QString joinTitle(const QStringList &tokens, const qsizetype count)
    {
        return normalizeTitle(tokens.mid(0, count).join(u' '));
    }
}

namespace
{
    // ---- What a name says to a person

    // Words that only say how it was made, in which language, for whom and so on. Who made it comes after them
    bool isTechnical(const QString &word)
    {
        static const QRegularExpression pattern {u"^(?:"
            u"m?\\d{3,4}[pi]|[48]k|u?hd|fhd|qhd|sd|u?hdr?rip|blu|ray|blu-?ray|bluray|bdrip|brrip|bdremux|bdmv|bd(?:25|50|66|100)?|(?:jp|us|it|fr|de|ger|uk|hk|kr|br|au)bd|remux|web|web-?dl|dl|web-?rip|webhd|webcap|rip|hdtv|pdtv|dsr|dsnp|tvrip|satrip|"
            u"dvd\\d?|dvd-?rip|dvdr|dvdscr|hdcam|cam|camrip|hdts|hdtc|ts|tc|scr|screener|telesync|telecine|"
            u"x ?26[4-6]|h ?26[4-6]|26[4-6]|[xh]|hevc|avc|xvid|divx|av1|vp9|vc-?1|mpeg-?\\d?|(?:8|10|12)-?bits?|bits?|hi10p?|main10|sdr|hdr(?:10)?(?:\\+|plus|p)?|dv|dovi|p[578]|dolby|vision|hlg|hybrid|"
            u"atmos|true-?hd|dts(?:-?(?:hd|x|es|ma|hra))?|hdma|ma|hra|ddp?[ax]?\\+?(?:\\d(?:\\.\\d)?)?|eac3|ac3|aac(?:\\d(?:\\.\\d)?)?|he-?aac|flac(?:\\d(?:\\.\\d)?)?|l?pcm|opus|mp[234]|ogg|\\d{2,4}kbps|\\d+ch|\\d\\.\\d|\\d{1,3}|stereo|mono|audio|kbps|fps|\\d+fps|"
            u"dual|multi\\d*|multi-?(?:subs?|audio|lang)|subs?|subbed|subtitles?|[emh]-?subs?|softsubs?|hardsubs?|hc|dub(?:bed|s)?|"
            u"eng?|english|fre?|french|truefrench|vff|vfq|vf2|vo|vostfr|german|ger|deutsch|deu|spa?|spanish|esp?|castellano|latino|lat|ital?|italian|rus?|russian|ukr?|ukrainian|pol|polish|pl|jpn?|jap|japanese|kor?|korean|chi|chinese|"
            u"mandarin|cantonese|hin(?:di)?|tamil|tam|telugu|tel|malayalam|mal|kannada|bengali|punjabi|urdu|tur(?:kish)?|ara(?:bic)?|heb(?:rew)?|dut(?:ch)?|nld?|flemish|swe(?:dish)?|nor(?:wegian)?|dan(?:ish)?|fin(?:nish)?|nordic|"
            u"cz(?:ech)?|slovak|hun(?:garian)?|rum|romanian|gre(?:ek)?|bul(?:garian)?|serbian|croatian|thai?|vie(?:tnamese)?|ind(?:onesian)?|por(?:tuguese)?|pt|br|brazilian|"
            u"proper|repack\\d*|rerip|extended|unrated|uncut|directors?|cut|remastered|remaster|theatrical|criterion|internal|int|limited|complete|imax|open|matte|edition|anniversary|special|final|ultimate|collectors?|retail|nfo|custom|fixed|v\\d|"
            u"amzn|nf|netflix|hmax|max|hbo|hulu|atvp?|pcok|pmtp|itunes|it|stan|crav|cr|vudu|play|sho|starz|bbc|roku|tubi|peacock|paramount|amazon|disney\\+?|"
            u"season|seasons|series|episodes?|(?:s\\d{1,2})?(?:e\\d{1,4})+|pack|collection|xxx|sample|extras|bonus|commentary|untouched|full|discs?|leak(?:ed)?|pre|hq|cq|weekly|batch|nogrp|nogroup|and|the|with|of|mkv|m2ts|webm|mpg|avi|m4v|mov|wmv|iso|rar|zip|com|org|net|www|[+&]"
            u")$"_s, QRegularExpression::CaseInsensitiveOption};
        return pattern.match(word).hasMatch();
    }

    // The first of the words that say how a video was made
    const QRegularExpression &videoWords()
    {
        static const QRegularExpression pattern {u"\\b(?:2160p|1440p|1080[pi]|720p|576[pi]|480[pi]|4k|uhd|blu-?ray|bdrip|brrip|bdremux|remux|web-?dl|web-?rip|web|hdtv|dvd-?rip|dvd[59]?|hdrip|hdcam|telesync|"
            u"x ?26[45]|h ?26[45]|hevc|avc|xvid|divx|av1|10-?bit|8-?bit|hdr(?:10)?|dv|dovi|imax|open matte|bd25|bd50|bd66|bd100|(?<=\\w )trailers?(?=\\s*$))\\b"_s, QRegularExpression::CaseInsensitiveOption};
        return pattern;
    }

    QString withoutEnding(QString name)
    {
        static const QRegularExpression ending {u"\\.(mkv|mp4|avi|m4v|ts|m2ts|wmv|mov|webm|mpg|mpeg|iso|flac|mp3|zip|rar|torrent)$"_s, QRegularExpression::CaseInsensitiveOption};
        return name.remove(ending).trimmed();
    }

    // Dots and underscores that stand for spaces, but not the ones in "Mr. Smith". A site's advertising in front goes, too
    QString spaced(const QString &name)
    {
        static const QRegularExpression site {u"^\\s*(?:\\[\\s*(?:www\\.)?[\\w-]+\\.\\w{2,4}\\s*\\]|(?:www\\.)?[\\w-]+\\.(?:com|org|net|to|io|cc|me|lol|se|nu|tv|ws|co|xyz|vip|pm|ph|fi))\\s*-?\\s+(?=\\S)"_s, QRegularExpression::CaseInsensitiveOption};
        static const QRegularExpression marks {u"[_.]+"_s};
        QString text = withoutEnding(name);
        text.remove(site);
        const auto dots = std::ranges::count_if(text, [](const QChar c) { return (c == u'.') || (c == u'_'); });
        if (text.count(u' ') <= std::max<qsizetype>(1, (dots / 3)))
            text.replace(marks, u" "_s);
        return text.replace(u'_', u' ').simplified();
    }

    QString trimmed(QString text)
    {
        static const QRegularExpression edges {u"^[\\s\\-.,:;~(\\[{]+|[\\s\\-.,:;~(\\[{]+$"_s};
        return text.remove(edges);
    }

    // "game of thrones" -> "Game of Thrones"
    QString withCapitals(const QString &title)
    {
        if (title != title.toLower())
            return title;
        static const QStringList small {u"a"_s, u"an"_s, u"and"_s, u"as"_s, u"at"_s, u"by"_s, u"for"_s, u"from"_s, u"in"_s, u"of"_s, u"on"_s, u"or"_s, u"the"_s, u"to"_s, u"vs"_s, u"with"_s};
        QStringList words = title.split(u' ');
        for (qsizetype i = 0; i < words.size(); ++i)
        {
            if (!words[i].isEmpty() && ((i == 0) || !small.contains(words[i])))
                words[i][0] = words[i][0].toUpper();
        }
        return words.join(u' ');
    }

    QString withoutYear(const QString &title, const bool isAlwaysOne = false)
    {
        static const QRegularExpression year {u"\\s*[(\\[]?\\b(19[1-9]\\d|20[0-4]\\d)\\b[)\\]]?\\s*$"_s};
        const QRegularExpressionMatch match = year.match(title);
        return (match.hasMatch() && (isAlwaysOne || (match.capturedStart() > 0))) ? title.left(match.capturedStart()) : title;
    }

    void readTitle(const QString &name, ReleaseInfo::Names &names)
    {
        const auto option = QRegularExpression::CaseInsensitiveOption;
        static const QRegularExpression bracket {u"^\\s*[\\[(][^\\])]*[\\])]\\s*-?\\s*"_s};
        static const QRegularExpression episodes {u"\\bs(\\d{1,2})[ .]?e(?:p[ .]?)?(\\d{1,4})(?:[ ]?(?:-|~|e|- ?e|~ ?e)[ ]?(\\d{1,4}))?(?![\\dpi])"_s, option};
        static const QRegularExpression seasons {u"\\bs(\\d{1,2}) ?(?:-|~|to) ?s?(\\d{1,2})\\b"_s, option};
        static const QRegularExpression season {u"\\bs(\\d{1,2})\\b"_s, option};
        static const QRegularExpression crossed {u"(?<![\\d.])(\\d{1,2})x(\\d{2,3})\\b"_s, option};
        static const QRegularExpression inWords {u"\\b(?:seasons?|staffel|saison|temporadas?) ?(\\d{1,2})(?: ?(?:-|~|to|through|&|and|\\+) ?(\\d{1,2}))?\\b"_s, option};
        static const QRegularExpression ordinal {u"\\b(\\d{1,2})(?:st|nd|rd|th) season\\b"_s, option};
        static const QRegularExpression whole {u"\\b(?:the )?(?:complete|entire|full|whole) (?:tv |animated |original )?(?:series|show|collection)\\b|\\b(?:the )?(?:complete|all) (?:\\d+ )?(?:seasons|episodes)\\b"_s, option};
        static const QRegularExpression numberOnly {u"\\b(?:ep(?:isode)?|e)[ .]?(\\d{1,4})\\b"_s, option};
        static const QRegularExpression anime {u"^\\[([^\\]]+)\\]\\s*(.+?)(?:\\s+-\\s+(\\d{1,4})(?: ?(?:-|~) ?(\\d{1,4}))?(?:v\\d)?)?(?=\\s*[\\[(]|\\s*$)"_s};
        static const QRegularExpression scene {u"^\\[?([\\w' ]{3,40}?)\\]?[ -]+\\(?(?:20)?\\d\\d[ .-]\\d\\d[ .-]\\d\\d\\)?[ -]+(.+)$"_s};
        static const QRegularExpression editions {u"\\s*\\b(?:\\d{1,3}(?:st|nd|rd|th) )?(?:proper|repack|extended|unrated|uncut|directors? cut|remastered|theatrical|criterion|internal|limited|complete|multi|dual(?: audio)?|dubbed|subbed|edition|anniversary|mini ?series|the complete series)\\b.*$"_s, option};
        static const QRegularExpression years {u"\\b(19[1-9]\\d|20[0-4]\\d)(?: ?- ?(?:19[1-9]\\d|20[0-4]\\d))?\\b"_s};
        static const QRegularExpression adult {u"\\bxxx\\b"_s, option};

        const QString full = spaced(name);
        QString text = full;
        text.remove(bracket);
        const QRegularExpressionMatch video = videoWords().match(text);
        const qsizetype words = video.hasMatch() ? video.capturedStart() : text.size();

        // the first thing that says which part of a show it is ends the title
        qsizetype end = -1;
        const auto take = [&end](const QRegularExpressionMatch &match)
        {
            if (!match.hasMatch() || (match.capturedStart() == 0) || ((end >= 0) && (match.capturedStart() >= end)))
                return false;
            end = match.capturedStart();
            return true;
        };
        const auto number = [](const QRegularExpressionMatch &match, const int which) { return match.captured(which).isEmpty() ? -1 : match.captured(which).toInt(); };
        if (const auto match = seasons.match(text); take(match) && (number(match, 2) > number(match, 1)))
        {
            names.season = number(match, 1);
            names.lastSeason = number(match, 2);
        }
        if (const auto match = inWords.match(text); take(match))
        {
            names.season = number(match, 1);
            names.lastSeason = number(match, 2);
        }
        if (const auto match = ordinal.match(text); take(match))
        {
            names.season = number(match, 1);
            names.lastSeason = -1;
        }
        if (const auto match = season.match(text); take(match))
        {
            names.season = number(match, 1);
            names.lastSeason = -1;
        }
        if (const auto match = episodes.match(text); match.hasMatch() && (match.capturedStart() > 0) && ((end < 0) || (match.capturedStart() <= end)))
        {
            end = match.capturedStart();
            names.season = number(match, 1);
            names.lastSeason = -1;
            names.episode = number(match, 2);
            const int last = number(match, 3);
            names.lastEpisode = ((last > names.episode) && ((last - names.episode) < 200)) ? last : -1;
        }
        if (const auto match = crossed.match(text); take(match))
        {
            names.season = number(match, 1);
            names.lastSeason = -1;
            names.episode = number(match, 2);
        }
        if (names.lastSeason <= names.season)
            names.lastSeason = -1;

        QString title;
        if (const auto match = scene.match(text); match.hasMatch() && (adult.match(text).hasMatch() || (words < text.size())))
        {
            // "Studio 24 01 31 Somebody Something XXX 1080p"
            title = match.captured(2);
            const auto its = videoWords().match(title);
            if (its.hasMatch())
                title.truncate(its.capturedStart());
            title.remove(QRegularExpression(u"\\s*\\bxxx\\b.*$"_s, option));
            names.season = names.episode = names.lastSeason = names.lastEpisode = -1;
        }
        else if (const auto match = anime.match(full); (end < 0) && match.hasMatch() && !isTechnical(match.captured(1)))
        {
            title = match.captured(2);
            names.episode = number(match, 3);
            names.lastEpisode = number(match, 4);
            const auto its = videoWords().match(title);
            if (its.hasMatch() && (its.capturedStart() > 0))
                title.truncate(its.capturedStart());
            title = withoutYear(title);
            // "Dragon Ball Kai - COMPLETE (01-98)"
            static const QRegularExpression every {u"\\s*(?:-\\s*)?\\b(?:(?:the )?complete|batch)\\b.*$"_s, option};
            static const QRegularExpression range {u"[\\[(]\\s*(\\d{1,4}) ?(?:-|~) ?(\\d{1,4})(?:v\\d)?\\s*[\\])]"_s};
            if (const QString shorter = trimmed(QString(title).remove(every)); !shorter.isEmpty())
                title = shorter;
            if (const auto all = range.match(full); (names.episode < 0) && all.hasMatch() && !isYear(all.captured(1)))
            {
                names.episode = number(all, 1);
                names.lastEpisode = number(all, 2);
            }
        }
        else if (end > 0)
        {
            title = withoutYear(trimmed(text.left(end)));
            title.remove(editions);
            if (names.episode < 0)
            {
                if (const auto match = numberOnly.match(text, end); match.hasMatch() && (match.capturedStart() < (end + 24)))
                    names.episode = number(match, 1);
            }
        }
        else if (const auto match = whole.match(text); match.hasMatch() && (match.capturedStart() > 0))
        {
            title = withoutYear(trimmed(text.left(match.capturedStart())));
        }
        else
        {
            // a film: the last year in front of the words about how it was made ("2001 A Space Odyssey 1968 2160p"), or the one in brackets
            QRegularExpressionMatch year;
            for (auto iter = years.globalMatch(text); iter.hasNext();)
            {
                const QRegularExpressionMatch match = iter.next();
                const bool isBracketed = (match.capturedStart() > 0) && ((text[match.capturedStart() - 1] == u'(') || (text[match.capturedStart() - 1] == u'['));
                if ((match.capturedStart() == 0) || ((match.capturedStart() > words) && !isBracketed))
                    continue;
                year = match;
                if (isBracketed)
                    break;
            }
            // "Title [1080p] [Italy, 1960, drama, BDRip]"
            static const QRegularExpression listed {u"\\[[^\\[\\]]*?(?<=[\\[ ,])(19[1-9]\\d|20[0-4]\\d)(?=\\s*,)[^\\[\\]]*\\]"_s};
            static const QRegularExpression opening {u"[\\[(]"_s};
            if (year.hasMatch())
            {
                // "Title [1080p] [2008, BDRip]", "Title 1080p BluRay (2008)"
                const qsizetype first = text.indexOf(opening);
                title = text.left((year.capturedStart() < words) ? year.capturedStart() : ((first > 0) ? std::min(first, words) : words));
                names.year = year.captured(1).toInt();
            }
            else if (const auto match = listed.match(text); match.hasMatch() && (text.indexOf(opening) > 0))
            {
                title = text.left(text.indexOf(opening));
                names.year = match.captured(1).toInt();
            }
            else if ((words > 0) && (words < text.size()))
                title = text.left(words);
            // but not "A Complete Unknown"
            static const QRegularExpression article {u"^(?:a|an|the)?$"_s, option};
            if (const QString shorter = trimmed(QString(title).remove(editions)); !article.match(shorter).hasMatch())
                title = shorter;
        }
        // "Название / Title"
        if (title.contains(u" / "))
            title = title.section(u" / "_s, -1);
        title = trimmed(title);
        names.title = (title.size() <= 120) ? withCapitals(title) : QString();
        if (names.lastEpisode <= names.episode)
            names.lastEpisode = -1;
    }

    // ---- Everything that isn't a video

    // What the brackets, and the words about how it was made, leave of a name: "Miles Davis - Kind of Blue"
    QStringList plainParts(QString text, const QRegularExpression &noise, int &year)
    {
        static const QRegularExpression dashes {u"[\u2013\u2014]"_s};
        static const QRegularExpression years {u"(?<!\\d)(1[89]\\d\\d|20[0-4]\\d)(?!\\d)"_s};
        static const QRegularExpression brackets {u"[\\[({][^\\])}]*[\\])}]"_s};
        static const QRegularExpression split {u"\\s+-\\s+"_s};
        static const QRegularExpression onlyYears {u"^(?:1[89]\\d|20[0-4])\\d(?:\\s*-\\s*(?:1[89]|20)?\\d\\d)?$"_s};
        static const QRegularExpression lastYear {u"\\s*\\b(?:1[89]\\d|20[0-4])\\d\\b\\s*$"_s};
        text.replace(dashes, u"-"_s);
        for (auto iter = years.globalMatch(text); iter.hasNext();)
            year = iter.next().captured(1).toInt();
        text.replace(brackets, u" "_s);
        if (const QRegularExpressionMatch match = noise.match(text); match.hasMatch() && (match.capturedStart() > 0))
            text.truncate(match.capturedStart());
        QStringList parts;
        for (QString part : text.split(split, Qt::SkipEmptyParts))
        {
            if (const QString shorter = QString(part).remove(lastYear); !shorter.trimmed().isEmpty())
                part = shorter;
            if (part = trimmed(part); !part.isEmpty() && !onlyYears.match(part).hasMatch())
                parts.append(part);
        }
        return parts;
    }

    // "Miles Davis - Kind of Blue (1959) [FLAC 24-192]", "Daft_Punk-Random_Access_Memories-CD-FLAC-2013-PERFECT"
    void readAlbum(const QString &name, ReleaseInfo::Names &names)
    {
        static const QRegularExpression sound {u"\\b(?:flac|mp3|aac|alac|ape|wav|dsd\\d*|sacd|\\d{2,3} ?kbps|cbr|vbr|24[- ]?bit|16[- ]?bit|24[- ]\\d{2,3}|lossless|vinyl|cd-?rip|web-?flac|web|"
            u"tracks|cue|log|discography|mixtape)\\b"_s, QRegularExpression::CaseInsensitiveOption};
        const QString whole = withoutEnding(name);
        if (!whole.contains(u' ') && (whole.count(u'-') >= 2))
        {
            QStringList parts = whole.split(u'-');
            for (QString &part : parts)
                part = part.replace(u'_', u' ').replace(u'.', u' ').simplified();
            names.artist = parts.value(0);
            static const QRegularExpression brackets {u"\\s*\\([^)]*\\)"_s};
            names.title = trimmed(QString(parts.value(1)).remove(brackets));
            for (const QString &part : asConst(parts))
                names.year = isYear(part) ? part.toInt() : names.year;
            return;
        }
        const QStringList parts = plainParts(spaced(name), sound, names.year);
        names.artist = (parts.size() > 1) ? parts.first() : QString();
        names.title = (parts.size() > 1) ? parts[1] : parts.value(0);
    }

    // "Brandon Sanderson - Mistborn 01 - The Final Empire [Audiobook]", "Project Hail Mary by Andy Weir (epub)"
    void readBook(const QString &name, ReleaseInfo::Names &names)
    {
        static const QRegularExpression noise {u"\\b(?:audio ?books?|unabridged|abridged|audible|m4b|mp3|m4a|flac|\\d{2,3} ?kbps|e-?pub|mobi|azw3?|pdf|djvu|cbr|cbz|e-?books?|retail|non-?fiction|narrated by|read by)\\b"_s
            , QRegularExpression::CaseInsensitiveOption};
        static const QRegularExpression by {u"^(.+?)\\s+by\\s+(\\p{Lu}[\\w.'-]*(?:\\s+[\\w.'-]+){0,4})$"_s};
        const QStringList parts = plainParts(spaced(name), noise, names.year);
        if (parts.isEmpty())
            return;
        if (const QRegularExpressionMatch match = by.match(parts.last()); match.hasMatch())
        {
            names.title = match.captured(1);
            names.artist = match.captured(2);
            return;
        }
        names.artist = (parts.size() > 1) ? parts.first() : QString();
        names.title = parts.last();
    }

    // "ELDEN RING v1.10 + All DLCs [FitGirl Repack]", "Baldurs.Gate.3-RUNE"
    void readGame(const QString &name, ReleaseInfo::Names &names)
    {
        static const QRegularExpression noise {u"\\b(?:v ?\\d[\\w.]*|build \\d+|update \\d+|repack|multi ?\\d*|dlcs?|goty|gog|x64|win(?:dows)?|mac(?:os)?|linux|nsp|xci|switch|ps[345]|xbox|early access|deluxe edition|fitgirl|dodi|"
            u"elamigos|codex|cpy|skidrow|reloaded|plaza|rune|tenoke|flt|razor1911|hoodlum|darksiders|tinyiso|simplex|empress|chronos|i know)\\b|\\s\\+\\s"_s, QRegularExpression::CaseInsensitiveOption};
        QString text = name;
        text.replace(QRegularExpression(u"-(?=\\w+$)"_s), u" "_s);
        names.title = plainParts(spaced(text), noise, names.year).value(0);
    }

    ReleaseInfo::Kind kindFrom(const QString &name)
    {
        const auto option = QRegularExpression::CaseInsensitiveOption;
        static const QRegularExpression video {u"(?:2160|1440|1080|720|576|480)[pi]\\b|\\b(?:4k|uhd|blu-?ray|bdrip|brrip|remux|web-?dl|web-?rip|hdtv|dvd-?rip|hdrip|hdcam|x ?26[45]|h ?26[45]|hevc|xvid|divx|av1|s\\d{1,2} ?(?:e\\d{1,3})?|"
            u"seasons? \\d+|complete series|all (?:\\d+ )?(?:seasons|episodes)|(?<=\\w )trailers?(?=\\s*$)|mkv|avi|mp4)\\b"_s, option};
        static const QRegularExpression audiobook {u"\\b(?:audio ?books?|unabridged|abridged|narrated by|read by|m4b|audible|h\u00F6rbuch|audiolibro)\\b"_s, option};
        static const QRegularExpression music {u"\\b(?:flac|mp3|alac|aac|\\d{2,3} ?kbps|vbr|lossless|discography|vinyl|cd-?rip|sacd|dsd\\d*|ost|soundtrack|24[- ]?bit|16[- ]?bit|24[- ](?:44|48|88|96|176|192))\\b"_s, option};
        static const QRegularExpression book {u"\\b(?:e-?pub|mobi|azw3?|pdf|djvu|cbr|cbz|e-?books?|comics?|manga|magazine)\\b"_s, option};
        static const QRegularExpression game {u"\\b(?:fitgirl|dodi|elamigos|codex|cpy|skidrow|reloaded|plaza|rune|tenoke|flt|razor1911|hoodlum|gog|darksiders|tinyiso|simplex|empress|chronos|nsp|xci|ps[345]|xbox|pc game|repack)\\b"_s, option};
        static const QRegularExpression year {u"\\b(?:19[1-9]\\d|20[0-4]\\d)\\b"_s};
        const QString text = spaced(name) + u' ' + name.section(u'.', -1);
        if (video.match(text).hasMatch())
            return ReleaseInfo::Kind::Video;
        if (audiobook.match(text).hasMatch())
            return ReleaseInfo::Kind::Audiobook;
        if (music.match(text).hasMatch())
            return ReleaseInfo::Kind::Music;
        if (book.match(text).hasMatch())
            return ReleaseInfo::Kind::Book;
        if (game.match(text).hasMatch())
            return ReleaseInfo::Kind::Game;
        return year.match(text).hasMatch() ? ReleaseInfo::Kind::Video : ReleaseInfo::Kind::Other;
    }

    bool isGroup(const QString &text)
    {
        static const QRegularExpression about {u"^(?:non-?fiction|fiction|e-?pub|mobi|azw3?|pdf|djvu|cbr|cbz|e-?book|audio ?book|unabridged|abridged|m4b|novel|trilogy|illustrated|vinyl|lossless|deluxe|explicit|album|single|ep|lp|"
            u"soundtrack|ost|windows|linux|mac(?:os)?|portable|x64|pc)$"_s, QRegularExpression::CaseInsensitiveOption};
        if (about.match(text).hasMatch())
            return false;
        static const QRegularExpression pattern {u"^[\\p{L}\\p{N}][\\p{L}\\p{N}@&$!'._+\\-]{1,24}$"_s};
        static const QRegularExpression letter {u"\\p{L}"_s};
        static const QRegularExpression checksum {u"^[0-9A-Fa-f]{8}$"_s};
        if (!pattern.match(text).hasMatch() || !letter.match(text).hasMatch() || checksum.match(text).hasMatch() || isTechnical(text) || isYear(text))
            return false;
        // "x264-MP4", or a name that was cut off: "x265-", "x265 HEV"
        static const QStringList cut {u"hevc"_s, u"bluray"_s, u"truehd"_s, u"10bit"_s, u"eac3"_s, u"atmos"_s, u"webrip"_s};
        const QStringList parts = text.split(u'-');
        return std::ranges::none_of(parts, [&parts](const QString &part) { return part.isEmpty() || ((parts.size() > 1) && isTechnical(part)); })
            && std::ranges::none_of(cut, [&text](const QString &word) { return word.startsWith(text, Qt::CaseInsensitive); });
    }

    // Who released it: "...x265-FraMeSToR", "...[YTS.MX]", "[SubsPlease] ...", "... - Volitank"
    QString groupOf(const QString &name, const ReleaseInfo::Kind kind)
    {
        const auto option = QRegularExpression::CaseInsensitiveOption;
        static const QRegularExpression inBrackets {u"\\s*[\\[({]\\s*([^\\[\\](){}]*?)\\s*[\\])}]\\s*$"_s};
        static const QRegularExpression site {u"^(?:www\\.)?[\\w-]+\\.(?:com|org|net|to|io|cc|me|lol|mx|se|nu|tv|ws|co|xyz|re|it|ag|am|lt|pm|rs|info|club|site|online|app|vip|st|is|li|ch|ru|tf|wf|yt|ms|ph|fi|ink|win)$"
            u"|^(?:tgx|rartv|rarbg|eztvx?|ettv|1337x|glodls|xc|xxxclub|utr|public|req|request|read ?nfo|n1c|ext|btm|torrent ?galaxy|scene|p2p|web|hq|new|oldies|18\\+)$"_s, option};
        static const QRegularExpression yts {u"^yts\\b"_s, option};
        static const QRegularExpression separators {u"[\\s,._+/|]+"_s};
        static const QRegularExpression afterDash {u"(\\s?)[-~]\\s?([^\\s\\-\\[\\](){}]{2,26})$"_s};
        static const QRegularExpression inFront {u"^\\s*\\[([^\\]]{2,30})\\]"_s};
        static const QRegularExpression hasYear {u"(?<!\\d)(?:19[1-9]\\d|20[0-4]\\d)(?!\\d)"_s};
        static const QRegularExpression odd {u"(D-Z0N3|E-AC|C-W|T-SK|H-B|Mr-?Nick)$"_s, option};

        static const QRegularExpression repack {u"\\b(fitgirl|dodi|elamigos|kaos|xatab|decepticon|chovka|masquerade)\\b"_s, option};
        static const QRegularExpression decoration {u"[^\\p{L}\\p{N}\\])}!]+$"_s};
        if (const QRegularExpressionMatch match = repack.match(name); match.hasMatch())
            return match.captured(1);

        // the brackets at the end, from the last one on
        QString text = withoutEnding(name).remove(decoration);
        QString tag;
        QString bracketed;
        for (int i = 0; i < 8; ++i)
        {
            const QRegularExpressionMatch match = inBrackets.match(text);
            if (!match.hasMatch() || (match.capturedStart() == 0))
                break;
            const QString content = match.captured(1);
            if (yts.match(content).hasMatch())
                return u"YTS"_s;
            const QStringList words = content.split(separators, Qt::SkipEmptyParts);
            const bool isPlain = std::ranges::all_of(words, isTechnical) || isYear(content);
            const bool isSite = site.match(content).hasMatch();
            if (!isPlain && !isSite)
            {
                if (bracketed.isEmpty() && (words.size() == 1) && isGroup(content))
                    bracketed = content;
                // "(1080p BluRay x265 HEVC 10bit AAC 5.1 Tigole)"
                else if (bracketed.isEmpty() && (words.size() > 1) && isGroup(words.last()) && isTechnical(words[words.size() - 2]))
                    bracketed = words.last();
            }
            else if (isSite && tag.isEmpty())
            {
                tag = content;
            }
            text.truncate(match.capturedStart());
        }

        // "...x264-GoodFilms [Christmas]": what follows the dash is surer than any bracket
        const bool isVideo = videoWords().match(spaced(text)).hasMatch();
        if (const QRegularExpressionMatch match = odd.match(text); match.hasMatch())
            return match.captured(1);
        // "...Atmos.7.1-x-man" is from x-man. But "DTS-X" is a kind of sound (Dio, Jan 1: "Everything from man")
        static const QRegularExpression oneLetter {u"([^\\s._\\-]+)-(\\p{L}-([\\p{L}\\p{N}@&$!']{2,20}))$"_s};
        if (const QRegularExpressionMatch match = oneLetter.match(text); match.hasMatch() && isTechnical(match.captured(1))
            && (match.captured(1).compare(u"dts", Qt::CaseInsensitive) != 0) && isGroup(match.captured(3)))
        {
            return match.captured(2);
        }
        if (const QRegularExpressionMatch match = afterDash.match(text); match.hasMatch())
        {
            QString group = match.captured(2);
            // "-GROUP.something"
            if (group.contains(u'.') && !isGroup(group.section(u'.', -1)))
                group = group.section(u'.', 0, 0);
            if (isGroup(group) && (isVideo || (match.captured(1).isEmpty() && ((kind == ReleaseInfo::Kind::Game) || hasYear.match(text).hasMatch()))))
                return group;
        }
        if (!bracketed.isEmpty())
            return bracketed;
        if (const QRegularExpressionMatch match = inFront.match(name); match.hasMatch() && !site.match(match.captured(1)).hasMatch())
        {
            const QStringList words = match.captured(1).split(separators, Qt::SkipEmptyParts);
            if (!std::ranges::all_of(words, isTechnical) && isGroup(QString(match.captured(1)).remove(u' ')))
                return match.captured(1).trimmed();
        }
        if (isVideo)
        {
            // "... BluRay x264 YIFY"
            const QStringList words = text.split(separators, Qt::SkipEmptyParts);
            if ((words.size() > 3) && isGroup(words.last()) && isTechnical(words[words.size() - 2]))
                return words.last();
        }
        static const QRegularExpression known {u"^(rartv|rarbg|eztvx?|ettv|tgx)\\b"_s, option};
        return known.match(tag).captured(1);
    }
}

QString ReleaseInfo::Names::seasonText() const
{
    if (season < 0)
        return {};
    return (lastSeason > season) ? u"%1-%2"_s.arg(season).arg(lastSeason) : QString::number(season);
}

QString ReleaseInfo::Names::episodeText() const
{
    if (episode < 0)
        return {};
    return (lastEpisode > episode) ? u"%1-%2"_s.arg(episode).arg(lastEpisode) : QString::number(episode);
}

QString ReleaseInfo::Names::wholeTitle() const
{
    return (artist.isEmpty() || title.isEmpty()) ? QString(artist + title) : QString(artist + u" - "_s + title);
}

int ReleaseInfo::sourceTier() const
{
    if (source >= 6)
        return 3;
    if ((source == 5) || (source == 4) || (source < 0))
        return 2;
    if ((source == 3) || (source == 2))
        return 1;
    return 0;
}

QStringList ReleaseInfo::warnings(const qint64 size) const
{
    QStringList list;
    if (source == 0)
        list.append(u"Theater recording (CAM/TS)"_s);
    if ((source == 6) && reencoded)
        list.append(u"Says REMUX but also names an encoder (x264/x265), so it was re-encoded or mislabeled"_s);
    if (suspiciousFile)
        list.append(u"Name looks like a program or archive, not a video"_s);

    // Size checks only where the name clearly is a movie or a single episode
    const bool singleEpisode = isEpisode() && (episode >= 0);
    if ((size > 0) && (isMovie() || singleEpisode))
    {
        const double gib = static_cast<double>(size) / (1024.0 * 1024.0 * 1024.0);
        const double gb = static_cast<double>(size) / 1e9;
        const QString sizeText = QString::number(gb, 'f', (gb < 10) ? 1 : 0) + u" GB"_s;
        if (source == 6)
        {
            double minimum = 0;
            if (resolution >= 2160)
                minimum = singleEpisode ? 3 : 15;
            else if (resolution == 1080)
                minimum = singleEpisode ? 1.5 : 8;
            if ((minimum > 0) && (gib < minimum))
                list.append(u"Too small for a %1 REMUX (%2)"_s.arg(resolutionText(resolution), sizeText));
        }
        else if (resolution >= 2160)
        {
            if (gib < (singleEpisode ? 0.3 : 1.5))
                list.append(u"Too small for 4K (%1)"_s.arg(sizeText));
        }
        else if (resolution == 1080)
        {
            if (gib < (singleEpisode ? 0.15 : 0.4))
                list.append(u"Too small for 1080p (%1)"_s.arg(sizeText));
        }
    }
    return list;
}

ReleaseInfo parseRelease(const QString &name)
{
    ReleaseInfo info;
    const QString n = name.toLower();

    // --- Identity: title, year, season/episode
    const QStringList tokens = n.split(tokenSplitter(), Qt::SkipEmptyParts);
    static const QRegularExpression episodeToken {u"^s(\\d{1,2})e(\\d{1,3})(e\\d{1,3})*$"_s};
    static const QRegularExpression seasonToken {u"^s(\\d{1,2})$"_s};
    static const QRegularExpression crossToken {u"^(\\d{1,2})x(\\d{2,3})$"_s};
    for (qsizetype i = 1; i < tokens.size(); ++i)
    {
        const QString &token = tokens[i];
        if (const auto m = episodeToken.match(token); m.hasMatch())
        {
            info.season = m.captured(1).toInt();
            info.episode = m.captured(2).toInt();
        }
        else if (const auto m2 = seasonToken.match(token); m2.hasMatch())
        {
            info.season = m2.captured(1).toInt();
        }
        else if (const auto m3 = crossToken.match(token); m3.hasMatch())
        {
            info.season = m3.captured(1).toInt();
            info.episode = m3.captured(2).toInt();
        }
        else if ((token == u"season") && ((i + 1) < tokens.size()) && (tokens[i + 1].toInt() > 0))
        {
            info.season = tokens[i + 1].toInt();
        }
        else
        {
            continue;
        }
        // "Show.Name.2019.S01E02": drop a year right before the episode tag from the title
        qsizetype titleEnd = i;
        if ((titleEnd > 1) && isYear(tokens[titleEnd - 1]))
        {
            info.year = tokens[titleEnd - 1].toInt();
            --titleEnd;
        }
        info.title = joinTitle(tokens, titleEnd);
        break;
    }

    // Adult scene names ("Studio 2024 Performer Title XXX 1080p") aren't movies
    if ((info.season < 0) && !tokens.contains(u"xxx"_s))
    {
        qsizetype qualityStart = tokens.size();
        for (qsizetype i = 1; i < tokens.size(); ++i)
        {
            if (isQualityToken(tokens[i]))
            {
                qualityStart = i;
                break;
            }
        }
        // the last year before the technical part: "Blade.Runner.2049.2017.2160p" -> 2017.
        // Movie names put the year right before it (a few tags like "German DL" may sit between).
        for (qsizetype i = qualityStart - 1; i >= 1; --i)
        {
            if (isYear(tokens[i]))
            {
                if ((qualityStart - i) <= 4)
                {
                    info.year = tokens[i].toInt();
                    info.title = joinTitle(tokens, i);
                }
                break;
            }
        }
    }

    // --- Resolution
    static const QRegularExpression res2160 = re(u"(?<![a-z0-9])(2160p|4k|uhd)(?![a-z0-9])|(?<![0-9])2160(?![0-9])"_s);
    static const QRegularExpression res1080 = re(u"(?<![0-9])1080[pi]?(?![0-9a-z])"_s);
    static const QRegularExpression res720 = re(u"(?<![0-9])720p(?![a-z0-9])"_s);
    static const QRegularExpression resSD = re(u"(?<![0-9])(576|480)p(?![a-z0-9])"_s);
    if (has(n, res2160))
        info.resolution = 2160;
    else if (has(n, res1080))
        info.resolution = 1080;
    else if (has(n, res720))
        info.resolution = 720;
    else if (has(n, resSD))
        info.resolution = 480;

    // --- HDR
    static const QRegularExpression dv = re(u"(?<![a-z0-9])(dv|dovi)(?![a-z])|dolby[ ._-]?vision"_s);
    static const QRegularExpression hdr10plus = re(u"hdr10(\\+|plus|p)(?![a-z0-9])"_s);
    static const QRegularExpression hdr = re(u"(?<![a-z0-9])hdr(10)?(?![a-z+])"_s);
    static const QRegularExpression hlg = re(u"(?<![a-z0-9])hlg(?![a-z0-9])"_s);
    QStringList hdrParts;
    if (has(n, dv))
    {
        info.hdr = 3;
        hdrParts.append(u"DV"_s);
    }
    if (has(n, hdr10plus))
    {
        info.hdr = std::max(info.hdr, 2);
        hdrParts.append(u"HDR10+"_s);
    }
    else if (const auto m = hdr.match(n); m.hasMatch())
    {
        info.hdr = std::max(info.hdr, 1);
        hdrParts.append(m.captured(1).isEmpty() ? u"HDR"_s : u"HDR10"_s);
    }
    else if (has(n, hlg))
    {
        info.hdr = std::max(info.hdr, 1);
        hdrParts.append(u"HLG"_s);
    }
    // only the best format: DV beats HDR10+, which beats HDR10/HDR; nothing means SDR
    info.hdrText = hdrParts.isEmpty() ? u"SDR"_s : hdrParts.first();

    // --- Codec
    static const QRegularExpression x26x = re(u"(?<![a-z0-9])x26[45](?![a-z0-9])"_s);
    info.reencoded = has(n, x26x);
    static const QList<std::pair<QRegularExpression, QString>> codecs
    {
        {re(u"(?<![a-z0-9])(x265|h[ ._]?265|hevc)(?![a-z0-9])"_s), u"HEVC"_s},
        {re(u"(?<![a-z0-9])av1(?![a-z0-9])"_s), u"AV1"_s},
        {re(u"(?<![a-z0-9])(x264|h[ ._]?264|avc)(?![a-z0-9])"_s), u"AVC"_s},
        {re(u"(?<![a-z0-9])vc[ ._-]?1(?![0-9])"_s), u"VC-1"_s},
        {re(u"(?<![a-z0-9])mpeg[ ._-]?2(?![0-9])"_s), u"MPEG-2"_s},
        {re(u"(?<![a-z0-9])(xvid|divx)(?![a-z0-9])"_s), u"XviD"_s}
    };
    for (const auto &[regex, label] : codecs)
    {
        if (has(n, regex))
        {
            info.codec = label;
            break;
        }
    }

    // --- Source
    static const QRegularExpression remux = re(u"(?<![a-z0-9])(bd)?remux(?![a-z0-9])"_s);
    static const QRegularExpression fullDisc = re(u"(?<![a-z0-9])(bdmv|bd(25|50|66|100))(?![a-z0-9])|complete[ ._-]?(uhd[ ._-]?)?blu[ ._-]?ray"_s);
    static const QRegularExpression camStrong = re(u"(?<![a-z0-9])(cam|camrip|hdcam|hdts|telesync|telecine|hdtc|dvdscr|screener)(?![a-z0-9])"_s);
    static const QRegularExpression camWeak = re(u"(?<![a-z0-9])(ts|tc|scr)(?![a-z0-9])"_s);
    static const QRegularExpression bluray = re(u"(?<![a-z0-9])(blu[ ._-]?ray|bdrip|brrip|(?:jp|us|it|fr|de|ger|uk|hk|kr|br|au)bd)(?![a-z0-9])"_s);
    static const QRegularExpression webdl = re(u"(?<![a-z0-9])web[ ._-]?dl(?![a-z0-9])"_s);
    static const QRegularExpression webrip = re(u"(?<![a-z0-9])web[ ._-]?rip(?![a-z0-9])"_s);
    static const QRegularExpression web = re(u"(?<![a-z0-9])web(?![a-z0-9])"_s);
    static const QRegularExpression hdtv = re(u"(?<![a-z0-9])(hdtv|pdtv|dsr|tvrip)(?![a-z0-9])"_s);
    static const QRegularExpression dvd = re(u"(?<![a-z0-9])(dvdrip|dvdr|dvd|dvd5|dvd9)(?![a-z0-9])"_s);
    if (has(n, remux))
    {
        info.source = 6;
        info.sourceText = u"REMUX"_s;
    }
    else if (has(n, fullDisc))
    {
        info.source = 6;
        info.sourceText = u"Full disc"_s;
    }
    else if (has(n, camStrong) || (info.isMovie() && has(n, camWeak)))
    {
        // "TS" / "TC" only count for movies: in other names they often mean something else
        info.source = 0;
        info.sourceText = u"CAM/TS"_s;
    }
    else if (has(n, bluray))
    {
        info.source = 5;
        info.sourceText = u"Blu-ray"_s;
    }
    else if (has(n, webdl))
    {
        info.source = 4;
        info.sourceText = u"WEB-DL"_s;
    }
    else if (has(n, webrip))
    {
        info.source = 3;
        info.sourceText = u"WEBRip"_s;
    }
    else if (has(n, web))
    {
        info.source = 4;
        info.sourceText = u"WEB"_s;
    }
    else if (has(n, hdtv))
    {
        info.source = 2;
        info.sourceText = u"HDTV"_s;
    }
    else if (has(n, dvd))
    {
        info.source = 1;
        info.sourceText = u"DVD"_s;
        if (info.resolution == 0)
            info.resolution = 480;
    }

    // --- Audio
    static const QRegularExpression atmos = re(u"(?<![a-z0-9])atmos(?![a-z0-9])"_s);
    static const QRegularExpression dtsx = re(u"dts[ ._:-]?x(?![a-z0-9])"_s);
    static const QRegularExpression truehd = re(u"true[ ._-]?hd"_s);
    static const QRegularExpression dtsma = re(u"dts[ ._-]?(hd[ ._-]?)?ma(?![a-z])"_s);
    static const QRegularExpression dtshd = re(u"dts[ ._-]?hd"_s);
    static const QRegularExpression flac = re(u"(?<![a-z0-9])flac(?![a-z])"_s);
    static const QRegularExpression pcm = re(u"(?<![a-z0-9])l?pcm(?![a-z])"_s);
    static const QRegularExpression ddp = re(u"(?<![a-z0-9])(ddp|eac3|e[ ._-]ac[ ._-]?3)(?![a-z])|(?<![a-z0-9])dd\\+|dolby[ ._-]?digital[ ._-]?plus"_s);
    static const QRegularExpression dts = re(u"(?<![a-z0-9])dts(?![a-z])"_s);
    static const QRegularExpression dd = re(u"(?<![a-z0-9])(dd|ac3|ac[ ._-]3)(?![a-z+])"_s);
    static const QRegularExpression lossy = re(u"(?<![a-z0-9])(aac|opus|mp3)(?![a-z])"_s);
    static const QRegularExpression channels = re(u"(?<![0-9])([257])[ ._]([01])(?![0-9])"_s);

    QString base;
    if (has(n, dtsx))
    {
        base = u"DTS:X"_s;
        info.audio = 5;
    }
    else if (has(n, truehd))
    {
        base = u"TrueHD"_s;
        info.audio = 4;
    }
    else if (has(n, dtsma))
    {
        base = u"DTS-HD MA"_s;
        info.audio = 4;
    }
    else if (has(n, flac))
    {
        base = u"FLAC"_s;
        info.audio = 4;
    }
    else if (has(n, pcm))
    {
        base = u"PCM"_s;
        info.audio = 4;
    }
    else if (has(n, ddp))
    {
        base = u"DD+"_s;
        info.audio = 3;
    }
    else if (has(n, dtshd))
    {
        base = u"DTS-HD"_s;
        info.audio = 3;
    }
    else if (has(n, dts))
    {
        base = u"DTS"_s;
        info.audio = 3;
    }
    else if (has(n, dd))
    {
        base = u"DD"_s;
        info.audio = 2;
    }
    else if (const auto m = lossy.match(n); m.hasMatch())
    {
        base = m.captured(1).toUpper();
        info.audio = 1;
    }

    if (has(n, atmos))
    {
        // the top feature says enough: "TrueHD Atmos 7.1" -> "Atmos"
        info.audio = 5;
        info.audioText = u"Atmos"_s;
    }
    else if (info.audio == 5)
    {
        info.audioText = base;  // DTS:X
    }
    else
    {
        if (const auto m = channels.match(n); m.hasMatch() && (!base.isEmpty() || info.isMovie() || info.isEpisode()))
            base += (base.isEmpty() ? QString() : u" "_s) + m.captured(1) + u'.' + m.captured(2);
        info.audioText = base;
    }

    // --- Not a video at all?
    static const QRegularExpression badFile = re(u"\\.(exe|scr|bat|msi|lnk|zip|rar|7z|apk|dmg|pkg)$|(?<![a-z0-9])(password|codec)(?![a-z0-9])"_s);
    info.suspiciousFile = has(n, badFile);

    info.names.kind = kindFrom(name);
    switch (info.names.kind)
    {
    case ReleaseInfo::Kind::Music:
        readAlbum(name, info.names);
        break;
    case ReleaseInfo::Kind::Audiobook:
    case ReleaseInfo::Kind::Book:
        readBook(name, info.names);
        break;
    case ReleaseInfo::Kind::Game:
        readGame(name, info.names);
        break;
    default:
        readTitle(name, info.names);
        if (info.names.year == 0)
            info.names.year = info.year;
        break;
    }
    if (info.names.title.size() > 120)
        info.names.title.clear();
    // only a picture can be without HDR
    if ((info.hdr == 0) && (info.names.kind != ReleaseInfo::Kind::Video) && (info.names.kind != ReleaseInfo::Kind::Other))
        info.hdrText.clear();
    info.names.group = groupOf(name, info.names.kind);
    return info;
}

QString normalizeTitle(const QString &title)
{
    // "Amélie" and "Amelie" compare equal
    QString text = title.normalized(QString::NormalizationForm_KD).toLower();
    text.replace(u'&', u" and "_s);
    text.remove(u'\'');
    text.remove(QChar(0x2019));
    QString out;
    out.reserve(text.size());
    bool pendingSpace = false;
    for (const QChar c : text)
    {
        if (c.category() == QChar::Mark_NonSpacing)
            continue;
        if (c.isLetterOrNumber())
        {
            if (pendingSpace && !out.isEmpty())
                out.append(u' ');
            out.append(c);
            pendingSpace = false;
        }
        else
        {
            pendingSpace = true;
        }
    }
    return out;
}

QString resolutionText(const int resolution)
{
    switch (resolution)
    {
    case 2160:
        return u"2160p"_s;
    case 1080:
        return u"1080p"_s;
    case 720:
        return u"720p"_s;
    case 480:
        return u"SD"_s;
    default:
        return {};
    }
}

QString hdrTierText(const int hdr)
{
    switch (hdr)
    {
    case 3:
        return u"DV"_s;
    case 2:
        return u"HDR10+"_s;
    case 1:
        return u"HDR"_s;
    default:
        return {};
    }
}
