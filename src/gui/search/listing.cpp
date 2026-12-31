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

#include "listing.h"

#include <algorithm>
#include <cstdlib>

#include <QByteArray>
#include <QRegularExpression>

#include "base/global.h"

namespace
{
    QString base32ToHex(const QString &base32)
    {
        const QString alphabet = u"ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"_s;
        QByteArray bytes;
        quint64 buffer = 0;
        int bits = 0;
        for (const QChar c : base32.toUpper())
        {
            const qsizetype value = alphabet.indexOf(c);
            if (value < 0)
                return {};
            buffer = (buffer << 5) | static_cast<quint64>(value);
            bits += 5;
            if (bits >= 8)
            {
                bits -= 8;
                bytes.append(static_cast<char>((buffer >> bits) & 0xFF));
            }
        }
        return (bytes.size() == 20) ? QString::fromLatin1(bytes.toHex()) : QString();
    }
}

QString Listing::normalizedName(const QString &name)
{
    QString out;
    out.reserve(name.size());
    bool pendingSpace = false;
    for (const QChar c : name)
    {
        if (c.isLetterOrNumber())
        {
            if (pendingSpace && !out.isEmpty())
                out.append(u' ');
            out.append(c.toLower());
            pendingSpace = false;
        }
        else
        {
            pendingSpace = true;
        }
    }
    return out;
}

QString Listing::infoHashOf(const QString &url)
{
    static const QRegularExpression btihRegex {u"btih:([0-9A-Za-z]{32,40})"_s, QRegularExpression::CaseInsensitiveOption};
    if (const QRegularExpressionMatch match = btihRegex.match(url); match.hasMatch())
    {
        const QString hash = match.captured(1);
        if (hash.size() == 40)
            return hash.toLower();
        if (hash.size() == 32)
            return base32ToHex(hash);
    }

    static const QRegularExpression hexRegex {u"(?<![0-9A-Fa-f])[0-9A-Fa-f]{40}(?![0-9A-Fa-f])"_s};
    if (const QRegularExpressionMatch match = hexRegex.match(url); match.hasMatch())
        return match.captured(0).toLower();
    return {};
}

bool Listing::sizesClose(const qlonglong a, const qlonglong b, const double tolerance)
{
    if ((a <= 0) || (b <= 0))
        return false;
    return static_cast<double>(std::abs(a - b)) <= (tolerance * static_cast<double>(std::max(a, b)));
}
