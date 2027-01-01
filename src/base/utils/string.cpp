/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2015  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2006  Christophe Dumez <chris@qbittorrent.org>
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

#include "string.h"

#include <algorithm>
#include <cmath>

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QLocale>
#include <QRegularExpression>
#include <QStringDecoder>
#include <QStringList>

QString Utils::String::repairEncoding(const QString &text)
{
    // the bytes behind the characters, Windows' own ones included
    const auto byteOf = [](const QChar c) -> int
    {
        static const QHash<char16_t, int> windows {{0x20AC, 0x80}, {0x201A, 0x82}, {0x0192, 0x83}, {0x201E, 0x84}, {0x2026, 0x85}, {0x2020, 0x86}, {0x2021, 0x87}, {0x02C6, 0x88}, {0x2030, 0x89}
            , {0x0160, 0x8A}, {0x2039, 0x8B}, {0x0152, 0x8C}, {0x017D, 0x8E}, {0x2018, 0x91}, {0x2019, 0x92}, {0x201C, 0x93}, {0x201D, 0x94}, {0x2022, 0x95}, {0x2013, 0x96}, {0x2014, 0x97}
            , {0x02DC, 0x98}, {0x2122, 0x99}, {0x0161, 0x9A}, {0x203A, 0x9B}, {0x0153, 0x9C}, {0x017E, 0x9E}, {0x0178, 0x9F}};
        return (c.unicode() < 0x100) ? c.unicode() : windows.value(c.unicode(), -1);
    };
    const auto lengthOf = [](const int lead) { return ((lead >= 0xC2) && (lead <= 0xDF)) ? 2 : ((lead >= 0xE0) && (lead <= 0xEF)) ? 3 : ((lead >= 0xF0) && (lead <= 0xF4)) ? 4 : 0; };

    if (std::ranges::none_of(text, [](const QChar c) { return (c.unicode() >= 0xC2) && (c.unicode() <= 0xF4); }))
        return text;

    // as many whole characters in a row as there are from there on
    const auto charactersAt = [&text, &byteOf, &lengthOf](const qsizetype from, int &count)
    {
        QByteArray bytes;
        count = 0;
        for (qsizetype at = from; at < text.size();)
        {
            const int length = lengthOf(byteOf(text[at]));
            if ((length == 0) || ((at + length) > text.size()))
                break;
            QByteArray one {1, static_cast<char>(byteOf(text[at]))};
            for (int k = 1; k < length; ++k)
            {
                if (const int next = byteOf(text[at + k]); (next >= 0x80) && (next <= 0xBF))
                    one.append(static_cast<char>(next));
            }
            if (one.size() != length)
                break;
            bytes += one;
            at += length;
            ++count;
        }
        return bytes;
    };

    QString result;
    result.reserve(text.size());
    bool isRepaired = false;
    // once two in a row were like that, all of it is
    bool isBroken = false;
    for (qsizetype i = 0; (i < text.size()) && !isBroken; ++i)
    {
        int count = 0;
        charactersAt(i, count);
        isBroken = (count > 1);
    }
    for (qsizetype i = 0; i < text.size();)
    {
        int count = 0;
        const QByteArray bytes = charactersAt(i, count);
        // a single one can be meant as it stands ("CAFÉ–BAR"). These never are: "Ã©" for "é" and "â€™" for an apostrophe
        const int lead = byteOf(text[i]);
        const int next = (count == 1) ? byteOf(text[i + 1]) : 0;
        const bool isMeant = (count > 0) && (isBroken || (lead == 0xC3) || ((lead == 0xC2) && (next >= 0xA0)) || ((lead == 0xE2) && (next == 0x80)));
        QStringDecoder decoder {QStringDecoder::Utf8};
        if (const QString whole = isMeant ? QString(decoder(bytes)) : QString(); isMeant && !decoder.hasError())
        {
            result += whole;
            i += bytes.size();
            isRepaired = true;
            continue;
        }
        result += text[i++];
    }
    if (!isRepaired)
        return text;
    // where it was cut in the middle of a character
    static const QRegularExpression halves {u"[\u00C2-\u00F4]?\uFFFD+"_s};
    return result.remove(halves);
}

// to send numbers instead of strings with suffixes
QString Utils::String::fromDouble(const double n, const int precision)
{
    /* HACK because QString rounds up. Eg QString::number(0.999*100.0, 'f', 1) == 99.9
    ** but QString::number(0.9999*100.0, 'f' ,1) == 100.0 The problem manifests when
    ** the number has more digits after the decimal than we want AND the digit after
    ** our 'wanted' is >= 5. In this case our last digit gets rounded up. So for each
    ** precision we add an extra 0 behind 1 in the below algorithm. */

    const double prec = std::pow(10.0, precision);
    return QLocale::system().toString(std::floor(n * prec) / prec, 'f', precision);
}

QString Utils::String::fromLatin1(const std::string_view string)
{
    return QString::fromLatin1(string.data(), string.size());
}

QString Utils::String::fromLocal8Bit(const std::string_view string)
{
    return QString::fromLocal8Bit(string.data(), string.size());
}

QString Utils::String::wildcardToRegexPattern(const QString &pattern)
{
#if (QT_VERSION >= QT_VERSION_CHECK(6, 6, 1))
    return QRegularExpression::wildcardToRegularExpression(pattern
            , (QRegularExpression::UnanchoredWildcardConversion | QRegularExpression::NonPathWildcardConversion));
#else
    return QRegularExpression::wildcardToRegularExpression(pattern, QRegularExpression::UnanchoredWildcardConversion);
#endif
}

QStringList Utils::String::splitCommand(const QString &command)
{
    QStringList ret;
    ret.reserve(32);

    bool inQuotes = false;
    QString tmp;
    for (const QChar c : command)
    {
        if (c == u' ')
        {
            if (!inQuotes)
            {
                if (!tmp.isEmpty())
                {
                    ret.append(tmp);
                    tmp.clear();
                }

                continue;
            }
        }
        else if (c == u'"')
        {
            inQuotes = !inQuotes;
        }

        tmp.append(c);
    }

    if (!tmp.isEmpty())
        ret.append(tmp);

    return ret;
}

std::optional<bool> Utils::String::parseBool(const QString &string)
{
    if (string.compare(u"true", Qt::CaseInsensitive) == 0)
        return true;
    if (string.compare(u"false", Qt::CaseInsensitive) == 0)
        return false;

    return std::nullopt;
}

std::optional<int> Utils::String::parseInt(const QString &string)
{
    bool ok = false;
    const int result = string.toInt(&ok);
    if (ok)
        return result;

    return std::nullopt;
}

std::optional<double> Utils::String::parseDouble(const QString &string)
{
    bool ok = false;
    const double result = string.toDouble(&ok);
    if (ok)
        return result;

    return std::nullopt;
}
