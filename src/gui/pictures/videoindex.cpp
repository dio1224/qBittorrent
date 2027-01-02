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

#include "videoindex.h"

#include <algorithm>
#include <functional>
#include <utility>

#include <QtEndian>

#include "base/global.h"

using namespace VideoIndex;

namespace
{
    const qint64 KB = 1024;
    const qint64 MB = 1024 * KB;
    const qint64 FIRST_LOOK = 64 * KB;

    quint64 bigEndian(const QByteArray &data, const qsizetype at, const int bytes)
    {
        quint64 value = 0;
        for (int i = 0; i < bytes; ++i)
            value = (value << 8) | static_cast<quint8>(data.at(at + i));
        return value;
    }

    quint64 littleEndian(const QByteArray &data, const qsizetype at, const int bytes)
    {
        quint64 value = 0;
        for (int i = (bytes - 1); i >= 0; --i)
            value = (value << 8) | static_cast<quint8>(data.at(at + i));
        return value;
    }

    // Reads a stretch as a whole, or notes that it's missing
    class Reader
    {
    public:
        Reader(const qint64 size, const Read &read, QList<Part> &needs)
            : m_size {size}
            , m_read {read}
            , m_needs {needs}
        {
        }

        // Up to the end of the file. "ahead" is how much is asked for when it isn't there
        bool get(const qint64 from, const qint64 count, QByteArray &data, const qint64 ahead = 0)
        {
            const qint64 to = std::min(m_size, (from + count));
            if ((from < 0) || (from >= to))
                return false;
            data = m_read(from, (to - from));
            if (data.size() >= (to - from))
                return true;
            data.clear();
            m_needs.append({.from = from, .to = std::min(m_size, (from + std::max(count, ahead)))});
            return false;
        }

        bool isMissing() const
        {
            return !m_needs.isEmpty();
        }

    private:
        qint64 m_size = 0;
        const Read &m_read;
        QList<Part> &m_needs;
    };

    // ---- Matroska and WebM

    struct Element
    {
        quint32 id = 0;
        qint64 at = 0;          // where its header is
        qint64 body = 0;        // and what's in it
        qint64 size = -1;       // of the body; -1: not said
        qint64 end() const { return (size < 0) ? -1 : (body + size); }
    };

    bool readElement(const QByteArray &data, const qsizetype at, const qint64 base, Element &element)
    {
        if (at >= data.size())
            return false;
        const auto first = static_cast<quint8>(data.at(at));
        const int idLength = (first & 0x80) ? 1 : (first & 0x40) ? 2 : (first & 0x20) ? 3 : (first & 0x10) ? 4 : 0;
        if ((idLength == 0) || ((at + idLength) >= data.size()))
            return false;
        element.id = static_cast<quint32>(bigEndian(data, at, idLength));

        const auto second = static_cast<quint8>(data.at(at + idLength));
        int length = 1;
        while ((length <= 8) && !(second & (0x100 >> length)))
            ++length;
        if ((length > 8) || ((at + idLength + length) > data.size()))
            return false;
        const quint64 mask = (1ULL << (7 * length)) - 1;
        const quint64 size = bigEndian(data, (at + idLength), length) & mask;
        element.at = base + at;
        element.body = base + at + idLength + length;
        element.size = (size == mask) ? -1 : static_cast<qint64>(size);
        return true;
    }

    // "Void", the name for nothing, over the header of something. A player jumps over it then
    QByteArray nothing(const qint64 header, const qint64 body)
    {
        QByteArray patch;
        qint64 left = header;
        if (left > 9)
        {
            // one of its own for the bytes that are too many
            const qint64 spare = left - 9 - 2;
            patch.append(char(0xEC));
            patch.append(static_cast<char>(0x80 | std::max<qint64>(0, spare)));
            patch.append(std::max<qint64>(0, spare), '\0');
            left = header - patch.size();
        }
        const int length = static_cast<int>(left - 1);
        if ((length < 1) || (length > 8) || (body >= ((1LL << (7 * length)) - 1)))
            return {};
        patch.append(char(0xEC));
        const quint64 size = static_cast<quint64>(body) | (1ULL << (7 * length));
        for (int i = (length - 1); i >= 0; --i)
            patch.append(static_cast<char>((size >> (8 * i)) & 0xFF));
        return patch;
    }

    // Its list of where things are: the index of the pictures, and another list like this one
    void readPlaces(const QByteArray &list, const qsizetype from, const qint64 segment, qint64 &cues, qint64 &other)
    {
        for (qsizetype place = from; place < list.size();)
        {
            Element entry;
            if (!readElement(list, place, 0, entry) || (entry.end() < 0) || (entry.end() > list.size()))
                break;
            quint32 id = 0;
            qint64 position = -1;
            for (qsizetype inner = entry.body; (entry.id == 0x4DBB) && (inner < entry.end());)
            {
                Element field;
                if (!readElement(list, inner, 0, field) || (field.end() < 0) || (field.end() > entry.end()) || (field.size > 8))
                    break;
                if (field.id == 0x53AB)
                    id = static_cast<quint32>(bigEndian(list, field.body, static_cast<int>(field.size)));
                else if (field.id == 0x53AC)
                    position = static_cast<qint64>(bigEndian(list, field.body, static_cast<int>(field.size)));
                inner = field.end();
            }
            if ((id == 0x1C53BB6B) && (position >= 0))
                cues = segment + position;
            else if ((id == 0x114D9B74) && (position >= 0))
                other = segment + position;
            place = entry.end();
        }
    }

    void lookAtMatroska(Look &look, Reader &reader, const qint64 size)
    {
        QByteArray data;
        Element element;
        if (!reader.get(0, FIRST_LOOK, data) || !readElement(data, 0, 0, element) || (element.end() < 0))
            return;
        qint64 at = element.end();
        if (!readElement(data, at, 0, element) || (element.id != 0x18538067))
            return;
        const qint64 segment = element.body;
        at = segment;

        qint64 cues = -1;
        qint64 other = -1;
        for (int i = 0; (i < 64) && (at < size); ++i)
        {
            if (!reader.get(at, 16, data, (16 * KB)) || !readElement(data, 0, at, element))
                break;
            if ((element.id == 0x1F43B675) || (element.size < 0))       // the pictures start here
            {
                look.head = element.at;
                break;
            }
            switch (element.id)
            {
            case 0x114D9B74:    // where the other things are
                if (QByteArray list; (element.size <= (64 * KB)) && reader.get(element.body, element.size, list))
                    readPlaces(list, 0, segment, cues, other);
                break;
            case 0x1941A469:    // fonts, often many megabytes of them
                if (element.size > (128 * KB))
                {
                    if (const QByteArray patch = nothing((element.body - element.at), element.size); patch.size() == (element.body - element.at))
                    {
                        look.patches.insert(element.at, patch);
                        look.blanks.append({.from = element.body, .to = std::min(size, element.end())});
                    }
                }
                break;
            case 0x1C53BB6B:
                cues = element.at;
                break;
            default:
                break;
            }
            if (element.size <= (4 * MB))
            {
                if (!look.patches.contains(element.at))
                    look.index.append({.from = element.at, .to = element.end()});
            }
            at = element.end();
        }

        if (QByteArray list; (cues < 0) && (other > 0) && (other < size) && reader.get(other, 16, data, (96 * KB)) && readElement(data, 0, other, element)
            && (element.id == 0x114D9B74) && (element.size > 0) && (element.size < MB) && reader.get(element.body, element.size, list))
        {
            readPlaces(list, 0, segment, cues, other);
        }
        if (((cues < 0) || (cues >= size)) && reader.isMissing())
            return;
        if ((cues < 0) || (cues >= size))
        {
            // nothing says where which time is. It can be read from some place on, though
            if ((look.head > 0) && !reader.isMissing())
            {
                look.kind = Look::Kind::Window;
                look.format = u"matroska"_s;
                look.start = look.head;
            }
            return;
        }
        if (reader.get(cues, 16, data, (96 * KB)) && readElement(data, 0, cues, element) && (element.id == 0x1C53BB6B) && (element.size > 0))
            look.index.append({.from = cues, .to = std::min(size, element.end())});
    }

    // ---- MP4 and QuickTime

    void lookAtMp4(Look &look, Reader &reader, const qint64 size)
    {
        qint64 at = 0;
        for (int i = 0; (i < 64) && (at < size); ++i)
        {
            QByteArray data;
            if (!reader.get(at, 16, data, FIRST_LOOK) || (data.size() < 8))
                return;
            qint64 length = static_cast<qint64>(bigEndian(data, 0, 4));
            if ((length == 1) && (data.size() >= 16))
                length = static_cast<qint64>(bigEndian(data, 8, 8));
            else if (length == 0)
                length = size - at;
            if (length < 8)
                return;
            if (data.mid(4, 4) == "moov")
            {
                look.index.append({.from = at, .to = std::min(size, (at + std::min<qint64>(length, (48 * MB))))});
                return;
            }
            at += length;
        }
    }

    // ---- AVI. Its index is at the end, and long: every bit of sound has a line in it

    void lookAtAvi(Look &look, Reader &reader, const qint64 size)
    {
        qint64 at = 12;
        for (int i = 0; (i < 64) && (at < size); ++i)
        {
            QByteArray data;
            if (!reader.get(at, 12, data, FIRST_LOOK) || (data.size() < 12))
                return;
            const qint64 length = static_cast<qint64>(littleEndian(data, 4, 4));
            if ((data.left(4) == "LIST") && (data.mid(8, 4) == "movi"))
            {
                look.kind = Look::Kind::Window;
                look.format = u"avi"_s;
                look.head = at + 12;
                look.start = look.head;
                look.step = 2;
                return;
            }
            at += 8 + length + (length & 1);
        }
    }

    // ---- Windows Media

    void lookAtAsf(Look &look, Reader &reader, const qint64 size)
    {
        QByteArray data;
        if (!reader.get(0, 30, data) || (data.size() < 30))
            return;
        const qint64 header = static_cast<qint64>(littleEndian(data, 16, 8));
        if ((header < 30) || (header > (4 * MB)) || !reader.get(0, (header + 50), data) || (data.size() < (header + 50)))
            return;
        static const QByteArray properties = QByteArray::fromHex("A1DCAB8C47A9CF118EE400C00C205365");
        const qsizetype place = data.indexOf(properties);
        if ((place < 0) || ((place + 104) > header))
            return;
        const int packet = static_cast<int>(littleEndian(data, (place + 92), 4));
        if ((packet < 64) || (packet > (1 * MB)) || ((header + 50) >= size))
            return;
        look.kind = Look::Kind::Window;
        look.format = u"asf"_s;
        look.head = header + 50;
        look.start = look.head;
        look.step = packet;
    }

    // ---- Recorded streams

    bool hasSync(const QByteArray &data, const int first, const int step)
    {
        for (int i = 0; i < 5; ++i)
        {
            if (((first + (i * step)) >= data.size()) || (data.at(first + (i * step)) != 0x47))
                return false;
        }
        return true;
    }
}

Look VideoIndex::lookAt(const qint64 size, const Read &read)
{
    Look look;
    Reader reader {size, read, look.needs};
    QByteArray data;
    if (!reader.get(0, 2048, data, FIRST_LOOK) || (data.size() < 16))
        return look;

    static const QByteArray asf = QByteArray::fromHex("3026B2758E66CF11A6D900AA0062CE6C");
    if (data.startsWith(QByteArray::fromHex("1A45DFA3")))
    {
        lookAtMatroska(look, reader, size);
    }
    else if (data.startsWith("RIFF") && (data.mid(8, 4) == "AVI "))
    {
        lookAtAvi(look, reader, size);
    }
    else if (data.startsWith(asf))
    {
        lookAtAsf(look, reader, size);
    }
    else if (data.startsWith(QByteArray::fromHex("000001BA")))
    {
        look.kind = Look::Kind::Window;
        look.format = u"mpeg"_s;
        look.step = 2048;
    }
    else if (hasSync(data, 0, 188) || hasSync(data, 4, 192))
    {
        look.kind = Look::Kind::Window;
        look.format = u"mpegts"_s;
        look.step = hasSync(data, 0, 188) ? 188 : 192;
    }
    else if (static const QList<QByteArray> boxes {"ftyp", "moov", "mdat", "wide", "free", "skip", "pnot"}; boxes.contains(data.mid(4, 4)))
    {
        lookAtMp4(look, reader, size);
    }
    return look;
}

// ---- A film that knows where its pictures are

namespace
{
    QByteArray bigNumber(const quint64 value, const int bytes)
    {
        QByteArray data;
        for (int i = (bytes - 1); i >= 0; --i)
            data.append(static_cast<char>((value >> (8 * i)) & 0xFF));
        return data;
    }

    QByteArray box(const char *name, const QByteArray &content)
    {
        return bigNumber((content.size() + 8), 4) + name + content;
    }

    struct Box
    {
        QByteArray name;
        qint64 at = 0;
        qint64 body = 0;
        qint64 end = 0;
    };

    // The boxes between two places. False when one of their names isn't there yet
    bool readBoxes(Reader &reader, qint64 at, const qint64 end, const qint64 ahead, QList<Box> &boxes)
    {
        while ((at + 8) <= end)
        {
            QByteArray data;
            if (!reader.get(at, std::min<qint64>(16, (end - at)), data, ahead) || (data.size() < 8))
                return false;
            Box b {.name = data.mid(4, 4), .at = at, .body = (at + 8), .end = (at + static_cast<qint64>(bigEndian(data, 0, 4)))};
            if ((bigEndian(data, 0, 4) == 1) && (data.size() >= 16))
            {
                b.body = at + 16;
                b.end = at + static_cast<qint64>(bigEndian(data, 8, 8));
            }
            else if (bigEndian(data, 0, 4) == 0)
            {
                b.end = end;
            }
            if ((b.end <= at) || (b.end > end) || (boxes.size() > 200))
                return true;
            boxes.append(b);
            at = b.end;
        }
        return true;
    }

    const Box *find(const QList<Box> &boxes, const char *name)
    {
        const auto iter = std::ranges::find(boxes, QByteArray(name), &Box::name);
        return (iter == boxes.cend()) ? nullptr : &*iter;
    }
}

void Film::open(const qint64 size, const Read &read)
{
    if (m_isOpen || m_isOver)
        return;
    m_size = size;
    m_needs.clear();
    if (m_kind == Kind::None)
    {
        QByteArray data;
        Reader reader {size, read, m_needs};
        if (!reader.get(0, 64, data, FIRST_LOOK) || (data.size() < 16))
        {
            m_isOver = m_needs.isEmpty();
            return;
        }
        static const QList<QByteArray> names {"ftyp", "moov", "mdat", "wide", "free", "skip", "pnot"};
        if (data.startsWith(QByteArray::fromHex("1A45DFA3")))
            m_kind = Kind::Matroska;
        else if (names.contains(data.mid(4, 4)))
            m_kind = Kind::Mp4;
    }
    if (m_kind == Kind::Matroska)
        openMatroska(read);
    else if (m_kind == Kind::Mp4)
        openMp4(read);
    if (m_isOpen)
        m_needs.clear();
    m_isOver = !m_isOpen && m_needs.isEmpty();
}

bool Film::isOpen() const { return m_isOpen; }
const QList<Part> &Film::needs() const { return m_needs; }
double Film::length() const { return m_length; }
QString Film::format() const { return (m_kind == Kind::Matroska) ? u"matroska"_s : u"mov"_s; }

void Film::openMatroska(const Read &read)
{
    Reader reader {m_size, read, m_needs};
    QByteArray data;
    Element element;
    if (!reader.get(0, 256, data, FIRST_LOOK) || !readElement(data, 0, 0, element) || (element.end() < 0) || (element.end() > 200))
        return;
    const QByteArray first = data.left(element.end());
    if (!readElement(data, element.end(), 0, element) || (element.id != 0x18538067))
        return;
    const qint64 segment = element.body;

    qint64 cues = -1;
    qint64 otherList = -1;
    double scale = 1'000'000;
    double duration = 0;
    QByteArray info;
    QByteArray tracks;
    qint64 at = segment;
    for (int i = 0; (i < 64) && (at < m_size); ++i)
    {
        if (!reader.get(at, 16, data, (16 * KB)) || !readElement(data, 0, at, element))
            break;
        if ((element.id == 0x1F43B675) || (element.size < 0))
            break;
        const auto whole = [&reader, &element](QByteArray &content) { return (element.size <= (16 * MB)) && reader.get(element.at, (element.end() - element.at), content); };
        if (element.id == 0x114D9B74)       // where the other things are
        {
            QByteArray list;
            if (whole(list))
                readPlaces(list, (element.body - element.at), segment, cues, otherList);
        }
        else if (element.id == 0x1549A966)
        {
            whole(info);
        }
        else if (element.id == 0x1654AE6B)
        {
            whole(tracks);
        }
        else if (element.id == 0x1C53BB6B)
        {
            cues = element.at;
        }
        if (!info.isEmpty() && !tracks.isEmpty() && ((cues >= 0) || (otherList >= 0)))
            break;
        at = element.end();
    }
    // some keep a short one in front that only says where the real one is
    if (QByteArray other; (cues < 0) && (otherList > 0) && (otherList < m_size) && reader.get(otherList, 16, data, (96 * KB)) && readElement(data, 0, otherList, element)
        && (element.id == 0x114D9B74) && (element.size > 0) && (element.size < MB) && reader.get(element.body, element.size, other))
    {
        readPlaces(other, 0, segment, cues, otherList);
    }

    QByteArray list;
    if ((cues > 0) && (cues < m_size) && reader.get(cues, 16, data, (128 * KB)) && readElement(data, 0, cues, element) && (element.id == 0x1C53BB6B)
        && (element.size > 0) && (element.size < (16 * MB)))
    {
        reader.get(element.body, element.size, list);
    }
    if (info.isEmpty() || tracks.isEmpty() || list.isEmpty() || reader.isMissing())
        return;

    const auto each = [](const QByteArray &content, const qsizetype from, const qsizetype to, const std::function<void (const Element &)> &use)
    {
        for (qsizetype place = from; place < to;)
        {
            Element e;
            if (!readElement(content, place, 0, e) || (e.end() < 0) || (e.end() > to))
                break;
            use(e);
            place = e.end();
        }
    };
    const auto number = [](const QByteArray &content, const Element &e) { return ((e.size > 0) && (e.size <= 8)) ? bigEndian(content, e.body, static_cast<int>(e.size)) : 0; };

    each(info, 0, info.size(), [&](const Element &top)
    {
        each(info, top.body, top.end(), [&](const Element &e)
        {
            if (e.id == 0x2AD7B1)
                scale = static_cast<double>(std::max<quint64>(1, number(info, e)));
            else if ((e.id == 0x4489) && (e.size == 8))
                duration = qFromBigEndian<double>(info.constData() + e.body);
            else if ((e.id == 0x4489) && (e.size == 4))
                duration = qFromBigEndian<float>(info.constData() + e.body);
        });
    });
    each(tracks, 0, tracks.size(), [&](const Element &top)
    {
        each(tracks, top.body, top.end(), [&](const Element &entry)
        {
            quint64 track = 0;
            quint64 kind = 0;
            each(tracks, entry.body, entry.end(), [&](const Element &e)
            {
                if (e.id == 0xD7)
                    track = number(tracks, e);
                else if (e.id == 0x83)
                    kind = number(tracks, e);
            });
            if ((kind == 1) && (m_track == 0))
                m_track = track;
        });
    });
    each(list, 0, list.size(), [&](const Element &point)
    {
        if (point.id != 0xBB)
            return;
        Cue cue;
        bool isOurs = false;
        each(list, point.body, point.end(), [&](const Element &e)
        {
            if (e.id == 0xB3)
                cue.time = static_cast<double>(number(list, e)) * scale / 1e9;
            if ((e.id != 0xB7) || isOurs)
                return;
            quint64 track = 0;
            qint64 cluster = -1;
            qint64 inside = -1;
            each(list, e.body, e.end(), [&](const Element &field)
            {
                if (field.id == 0xF7)
                    track = number(list, field);
                else if (field.id == 0xF1)
                    cluster = static_cast<qint64>(number(list, field));
                else if (field.id == 0xF0)
                    inside = static_cast<qint64>(number(list, field));
            });
            if ((track == m_track) && (cluster >= 0))
            {
                isOurs = true;
                cue.cluster = segment + cluster;
                cue.inside = inside;
            }
        });
        if (isOurs && (cue.cluster < m_size))
            m_cues.append(cue);
    });
    if (m_cues.isEmpty() || (m_track == 0) || (m_track > 126))
        return;
    m_length = (duration > 0) ? (duration * scale / 1e9) : m_cues.last().time;
    // a segment and a cluster that don't say how long they are, and a clock that starts at nothing
    m_head = first + QByteArray::fromHex("1853806701FFFFFFFFFFFFFF") + info + tracks + QByteArray::fromHex("1F43B67501FFFFFFFFFFFFFFE78100");
    m_isOpen = true;
}

QByteArray Film::cutMatroska(const int picture, const Read &read, QList<Part> &needs) const
{
    const Cue &cue = m_cues[picture];
    const qint64 GUESS = 224 * KB;
    Reader reader {m_size, read, needs};
    QByteArray data;
    Element element;
    // both at once: the first says exactly where the second is, but it's never far from there
    const bool isThere = reader.get(cue.cluster, 16, data);
    if (cue.inside >= 0)
    {
        QByteArray part;
        reader.get((cue.cluster + 5 + cue.inside), GUESS, part);
    }
    if (!isThere || !readElement(data, 0, cue.cluster, element) || (element.id != 0x1F43B675))
        return {};

    qint64 at = element.body + std::max<qint64>(0, cue.inside);
    for (int i = 0; (i < 3000) && (at < (element.body + (12 * MB))); ++i)
    {
        Element block;
        if (!reader.get(at, 40, data, GUESS) || !readElement(data, 0, at, block) || (block.end() < 0))
            return {};
        const qsizetype body = block.body - at;
        bool isIt = false;
        if (block.id == 0xA3)
            isIt = ((body + 4) <= data.size()) && (static_cast<quint8>(data.at(body)) == (0x80 | m_track)) && (static_cast<quint8>(data.at(body + 3)) & 0x80);
        else if (Element inner; (block.id == 0xA0) && readElement(data, body, at, inner) && (inner.id == 0xA1) && ((inner.body - at) < data.size()))
            isIt = (static_cast<quint8>(data.at(inner.body - at)) == (0x80 | m_track));
        else if ((block.id == 0x1F43B675) || ((cue.inside >= 0) && (i == 0) && (block.id != 0xA0)))
            return {};
        if (isIt)
        {
            if ((block.size > (24 * MB)) || !reader.get(at, (block.end() - at), data))
                return {};
            needs.clear();
            return m_head + data;
        }
        at = block.end();
    }
    return {};
}

void Film::openMp4(const Read &read)
{
    Reader reader {m_size, read, m_needs};
    QList<Box> boxes;
    // the pictures may come before what says where they are
    qint64 at = 0;
    Box movie;
    for (int i = 0; (i < 64) && (at < m_size); ++i)
    {
        QByteArray data;
        if (!reader.get(at, 16, data, FIRST_LOOK) || (data.size() < 8))
            return;
        qint64 length = static_cast<qint64>(bigEndian(data, 0, 4));
        qint64 header = 8;
        if ((length == 1) && (data.size() >= 16))
        {
            length = static_cast<qint64>(bigEndian(data, 8, 8));
            header = 16;
        }
        else if (length == 0)
        {
            length = m_size - at;
        }
        if (length < header)
            return;
        if (data.mid(4, 4) == "moov")
        {
            movie = {.name = "moov", .at = at, .body = (at + header), .end = std::min(m_size, (at + length))};
            break;
        }
        at += length;
    }
    if (movie.end == 0)
        return;
    // a short one is quicker as a whole than bit by bit
    const qint64 SHORT = 1536 * KB;
    if (QByteArray all; ((movie.end - movie.at) <= SHORT) && !reader.get(movie.at, (movie.end - movie.at), all))
        return;
    // only as far as the pictures' own track: there may be two dozen for the sound after it
    for (qint64 place = movie.body; (place + 8) <= movie.end;)
    {
        QByteArray name;
        if (!reader.get(place, 16, name, FIRST_LOOK) || (name.size() < 16))
            return;
        qint64 length = static_cast<qint64>(bigEndian(name, 0, 4));
        const qint64 body = place + ((length == 1) ? 16 : 8);
        if (length == 1)
            length = static_cast<qint64>(bigEndian(name, 8, 8));
        if ((length < 8) || ((place + length) > movie.end))
            return;
        const Box track {.name = name.mid(4, 4), .at = place, .body = body, .end = (place + length)};
        place = track.end;
        boxes.append(track);
        if (track.name != "trak")
            continue;
        QList<Box> inTrack;
        QList<Box> inMedia;
        QList<Box> inInfo;
        QList<Box> inTable;
        QByteArray data;
        if (!readBoxes(reader, track.body, track.end, (32 * KB), inTrack))
            return;
        const Box *media = find(inTrack, "mdia");
        if (!media)
            continue;
        if (!readBoxes(reader, media->body, media->end, (32 * KB), inMedia))
            return;
        const Box *handler = find(inMedia, "hdlr");
        if (!handler)
            continue;
        if (!reader.get(handler->body, 12, data))
            return;
        if (data.mid(8, 4) != "vide")
            continue;
        if (((track.end - track.at) <= SHORT) && !reader.get(track.at, (track.end - track.at), data))
            return;

        const Box *info = find(inMedia, "minf");
        const Box *clock = find(inMedia, "mdhd");
        const Box *header = find(inTrack, "tkhd");
        const Box *film = find(boxes, "mvhd");
        if (!info || !clock || !header || !film)
            return;
        if (!readBoxes(reader, info->body, info->end, (32 * KB), inInfo))
            return;
        const Box *table = find(inInfo, "stbl");
        if (!table || !readBoxes(reader, table->body, table->end, (32 * KB), inTable))
            return;
        const Box *looks = find(inTable, "stsd");
        const Box *times = find(inTable, "stts");
        const Box *whole = find(inTable, "stss");
        const Box *runs = find(inTable, "stsc");
        const Box *sizes = find(inTable, "stsz");
        const Box *small = find(inTable, "stz2");
        const Box *places = find(inTable, "stco");
        const Box *farPlaces = find(inTable, "co64");
        if (!looks || !times || !runs || !(sizes || small) || !(places || farPlaces))
            return;

        // all of it at once, whatever's missing
        const auto take = [&reader](const Box *b, QByteArray &content) { return !b || reader.get(b->at, (b->end - b->at), content); };
        QByteArray other;
        QByteArray sizesHead;
        QByteArray placesHead;
        const Box *sizeBox = sizes ? sizes : small;
        const Box *placeBox = places ? places : farPlaces;
        bool isAll = true;
        for (const auto &[b, content] : {std::pair<const Box *, QByteArray *> {film, &m_boxes[0]}, {header, &m_boxes[1]}, {clock, &m_boxes[2]}, {handler, &m_boxes[3]}
            , {looks, &m_kindBox}, {times, &m_times}, {whole, &m_whole}, {runs, &m_runs}})
        {
            isAll = take(b, *content) && isAll;
        }
        isAll = reader.get(sizeBox->body, 12, sizesHead) && isAll;
        isAll = reader.get(placeBox->body, 8, placesHead) && isAll;
        QByteArray infoBoxes;
        for (const Box &b : asConst(inInfo))
        {
            if ((b.name == "stbl") || ((b.end - b.at) > (64 * KB)))
                continue;
            isAll = reader.get(b.at, (b.end - b.at), other) && isAll;
            infoBoxes += other;
        }
        if (!isAll)
            return;

        m_infoBoxes = infoBoxes;
        m_isSmall = !sizes;
        m_isLong = !places;
        m_sameSize = sizes ? static_cast<quint32>(bigEndian(sizesHead, 4, 4)) : 0;
        m_count = static_cast<quint32>(bigEndian(sizesHead, 8, 4));
        m_sizes = {.at = (sizeBox->body + 12), .size = (sizeBox->end - sizeBox->body - 12)};
        m_places = {.at = (placeBox->body + 8), .size = (placeBox->end - placeBox->body - 8)};
        const bool isNewClock = (static_cast<quint8>(m_boxes[2].at(8)) == 1);
        if (m_boxes[2].size() < (isNewClock ? 44 : 32))
            return;
        m_scale = static_cast<double>(bigEndian(m_boxes[2], (isNewClock ? 28 : 20), 4));
        m_length = (m_scale > 0) ? (static_cast<double>(bigEndian(m_boxes[2], (isNewClock ? 32 : 24), (isNewClock ? 8 : 4))) / m_scale) : 0;
        // one that comes in bits has nothing in these
        if ((m_count == 0) || (m_scale <= 0) || (m_times.size() < 24) || (m_runs.size() < 28) || (m_isSmall) || (!m_whole.isEmpty() && (m_whole.size() < 20)))
            return;
        m_isOpen = true;
        return;
    }
}

int Film::near(const double time) const
{
    if (m_kind == Kind::Matroska)
    {
        const auto iter = std::ranges::lower_bound(m_cues, time, {}, &Cue::time);
        const int index = static_cast<int>(iter - m_cues.cbegin());
        if (iter == m_cues.cend())
            return static_cast<int>(m_cues.size()) - 1;
        return ((index > 0) && ((time - m_cues[index - 1].time) < (iter->time - time))) ? (index - 1) : index;
    }

    // which picture is shown then
    double left = time * m_scale;
    quint32 sample = 0;
    const auto entries = static_cast<qsizetype>(bigEndian(m_times, 12, 4));
    for (qsizetype i = 0; (i < entries) && ((16 + (i * 8) + 8) <= m_times.size()); ++i)
    {
        const auto count = static_cast<quint32>(bigEndian(m_times, (16 + (i * 8)), 4));
        const auto each = static_cast<double>(bigEndian(m_times, (20 + (i * 8)), 4));
        if (left < (each * count))
        {
            sample += static_cast<quint32>(left / std::max(1.0, each));
            break;
        }
        left -= each * count;
        sample += count;
    }
    sample = std::min(sample, (m_count - 1));
    if (m_whole.isEmpty())
        return static_cast<int>(sample);

    // and the whole one that is closest to it
    const int count = static_cast<int>(std::min<qint64>(static_cast<qint64>(bigEndian(m_whole, 12, 4)), ((m_whole.size() - 16) / 4)));
    int low = 0;
    int high = count - 1;
    const auto at = [this](const int i) { return static_cast<quint32>(bigEndian(m_whole, (16 + (i * 4)), 4)) - 1; };
    while (low < high)
    {
        const int middle = (low + high + 1) / 2;
        (at(middle) <= sample) ? (low = middle) : (high = middle - 1);
    }
    return (((low + 1) < count) && ((at(low + 1) - sample) < (sample - std::min(sample, at(low))))) ? (low + 1) : low;
}

QByteArray Film::cutMp4(const int picture, const Read &read, QList<Part> &needs) const
{
    const quint32 sample = m_whole.isEmpty() ? static_cast<quint32>(picture) : (static_cast<quint32>(bigEndian(m_whole, (16 + (static_cast<qsizetype>(picture) * 4)), 4)) - 1);
    if (sample >= m_count)
        return {};

    // the chunk it's in, and what comes before it there
    const auto runs = static_cast<qsizetype>(bigEndian(m_runs, 12, 4));
    quint64 before = 0;
    quint64 chunk = 0;
    quint64 firstInChunk = 0;
    bool isFound = false;
    for (qsizetype i = 0; (i < runs) && ((16 + (i * 12) + 12) <= m_runs.size()); ++i)
    {
        const quint64 first = bigEndian(m_runs, (16 + (i * 12)), 4);
        const quint64 each = bigEndian(m_runs, (20 + (i * 12)), 4);
        const bool isLast = ((i + 1) >= runs) || ((16 + (i * 12) + 24) > m_runs.size());
        const quint64 next = isLast ? (first + m_count) : bigEndian(m_runs, (28 + (i * 12)), 4);
        if ((each == 0) || (next < first) || (first == 0))
            return {};
        const quint64 inRun = (next - first) * each;
        if (isLast || (sample < (before + inRun)))
        {
            chunk = first + ((sample - before) / each);
            firstInChunk = before + (((sample - before) / each) * each);
            isFound = true;
            break;
        }
        before += inRun;
    }
    if (!isFound)
        return {};

    Reader reader {m_size, read, needs};
    const int width = m_isLong ? 8 : 4;
    const qint64 placeAt = (static_cast<qint64>(chunk) - 1) * width;
    if ((placeAt + width) > m_places.size)
        return {};
    QByteArray place;
    bool isThere = reader.get((m_places.at + placeAt), width, place);
    qint64 offset = 0;
    qint64 size = m_sameSize;
    if (m_sameSize == 0)
    {
        QByteArray sizes;
        const qint64 count = static_cast<qint64>(sample - firstInChunk) + 1;
        if (((static_cast<qint64>(firstInChunk) + count) * 4) > m_sizes.size)
            return {};
        isThere = reader.get((m_sizes.at + (static_cast<qint64>(firstInChunk) * 4)), (count * 4), sizes) && isThere;
        for (qint64 i = 0; isThere && (i < count); ++i)
        {
            size = static_cast<qint64>(bigEndian(sizes, (i * 4), 4));
            if (i < (count - 1))
                offset += size;
        }
    }
    else
    {
        offset = static_cast<qint64>(sample - firstInChunk) * m_sameSize;
    }
    if (!isThere)
        return {};
    offset += static_cast<qint64>(bigEndian(place, 0, width));
    QByteArray data;
    if ((size <= 0) || (size > (24 * MB)) || ((offset + size) > m_size) || !reader.get(offset, size, data))
        return {};

    // a film of one picture
    const QByteArray none(4, '\0');
    const QByteArray one = bigNumber(1, 4);
    const auto movie = [&](const quint32 at)
    {
        const QByteArray table = m_kindBox + box("stts", (none + one + one + one)) + box("stss", (none + one + one)) + box("stsc", (none + one + one + one + one))
            + box("stsz", (none + none + one + bigNumber(size, 4))) + box("stco", (none + one + bigNumber(at, 4)));
        return box("moov", (m_boxes[0] + box("trak", (m_boxes[1] + box("mdia", (m_boxes[2] + m_boxes[3] + box("minf", (m_infoBoxes + box("stbl", table)))))))));
    };
    const QByteArray start = box("ftyp", "isom" + none + "isommp42");
    const auto at = static_cast<quint32>(start.size() + movie(0).size() + 8);
    return start + movie(at) + bigNumber((data.size() + 8), 4) + "mdat" + data;
}

// When each of its whole pictures is shown, and where the chunk begins that it's in
QList<Film::Mark> Film::marksMp4(const Read &read, QList<Part> &needs) const
{
    QList<Mark> marks;
    Reader reader {m_size, read, needs};
    QByteArray places;
    if ((m_places.size <= 0) || (m_places.size > (16 * MB)) || !reader.get(m_places.at, m_places.size, places))
        return marks;

    const int width = m_isLong ? 8 : 4;
    const auto chunks = static_cast<quint64>(places.size() / width);
    const auto entries = static_cast<qsizetype>(std::min<qint64>(static_cast<qint64>(bigEndian(m_times, 12, 4)), ((m_times.size() - 16) / 8)));
    const auto runs = static_cast<qsizetype>(std::min<qint64>(static_cast<qint64>(bigEndian(m_runs, 12, 4)), ((m_runs.size() - 16) / 12)));
    const qint64 whole = m_whole.isEmpty() ? 0 : std::min<qint64>(static_cast<qint64>(bigEndian(m_whole, 12, 4)), ((m_whole.size() - 16) / 4));
    // where all of them are whole ones, one every second or so is enough
    const quint32 step = m_whole.isEmpty() ? std::max<quint32>(1, static_cast<quint32>(m_count / std::max(1.0, m_length))) : 1;

    // all three lists go on with the pictures, so each is gone through once
    qsizetype entry = 0;
    quint64 entryFirst = 0;
    double entryTime = 0;
    qsizetype run = 0;
    quint64 runFirst = 0;
    for (qint64 i = 0; m_whole.isEmpty() ? ((i * step) < m_count) : (i < whole); ++i)
    {
        const quint64 sample = m_whole.isEmpty() ? static_cast<quint64>(i * step) : (bigEndian(m_whole, (16 + (i * 4)), 4) - 1);
        while (entry < entries)
        {
            const quint64 count = bigEndian(m_times, (16 + (entry * 8)), 4);
            if (sample < (entryFirst + count))
                break;
            entryFirst += count;
            entryTime += static_cast<double>(count) * static_cast<double>(bigEndian(m_times, (20 + (entry * 8)), 4));
            ++entry;
        }
        quint64 chunk = 0;
        while (run < runs)
        {
            const quint64 first = bigEndian(m_runs, (16 + (run * 12)), 4);
            const quint64 each = bigEndian(m_runs, (20 + (run * 12)), 4);
            const bool isLast = (run + 1) >= runs;
            const quint64 next = isLast ? 0 : bigEndian(m_runs, (28 + (run * 12)), 4);
            if ((each == 0) || (first == 0) || (!isLast && (next < first)))
                return {};
            if (isLast || (sample < (runFirst + ((next - first) * each))))
            {
                chunk = first + ((sample - runFirst) / each);
                break;
            }
            runFirst += (next - first) * each;
            ++run;
        }
        if ((entry >= entries) || (chunk == 0) || (chunk > chunks))
            break;
        const double time = (entryTime + (static_cast<double>(sample - entryFirst) * static_cast<double>(bigEndian(m_times, (20 + (entry * 8)), 4)))) / m_scale;
        marks.append({.time = time, .place = static_cast<qint64>(bigEndian(places, (static_cast<qsizetype>(chunk - 1) * width), width))});
    }
    return marks;
}

QList<Stretch> Film::stretches(const QList<Part> &here, const Read &read, QList<Part> &needs) const
{
    if (!m_isOpen)
        return {};
    // what follows is found by its place, so they have to go up. They do in every film that's made to be watched from the front
    QList<Mark> marks;
    const auto add = [&marks](const Mark &mark)
    {
        if (marks.isEmpty() || (mark.place >= marks.last().place))
            marks.append(mark);
    };
    if (m_kind == Kind::Mp4)
    {
        for (const Mark &mark : asConst(marksMp4(read, needs)))
            add(mark);
    }
    else
    {
        for (const Cue &cue : m_cues)
            add({.time = cue.time, .place = cue.cluster});
    }

    QList<Stretch> found;
    for (const Part &part : here)
    {
        const auto first = std::ranges::lower_bound(marks, part.from, {}, &Mark::place);
        const auto after = std::ranges::upper_bound(marks, part.to, {}, &Mark::place);
        if ((first == marks.cend()) || (first >= after))
            continue;
        // up to the last one that begins in it, and to the end when the end is there
        const bool isEnd = (part.to >= m_size);
        const Mark &last = *(after - 1);
        const double to = isEnd ? std::max(m_length, last.time) : last.time;
        if (to > first->time)
            found.append({.from = first->time, .to = to, .start = first->place, .end = (isEnd ? m_size : last.place)});
    }
    return found;
}

QByteArray Film::cut(const int picture, const Read &read, QList<Part> &needs) const
{
    needs.clear();
    if (!m_isOpen || (picture < 0))
        return {};
    if (m_kind == Kind::Matroska)
        return (picture < m_cues.size()) ? cutMatroska(picture, read, needs) : QByteArray();
    return cutMp4(picture, read, needs);
}

// ---- Archives

Contents VideoIndex::readZip(const qint64 size, const Read &read, const IsWanted &isWanted)
{
    Contents contents;
    Reader reader {size, read, contents.needs};
    const qint64 tailAt = std::max<qint64>(0, (size - (66 * KB)));
    QByteArray tail;
    if (!reader.get(tailAt, (66 * KB), tail))
        return contents;

    // the list is at the end, and at its own end it says where it begins
    const qsizetype last = tail.lastIndexOf(QByteArray("PK\x05\x06", 4));
    if ((last < 0) || ((last + 22) > tail.size()))
        return contents;
    contents.isReadable = true;
    qint64 listSize = static_cast<qint64>(littleEndian(tail, (last + 12), 4));
    qint64 listAt = static_cast<qint64>(littleEndian(tail, (last + 16), 4));
    if ((last >= 20) && (tail.mid((last - 20), 4) == QByteArray("PK\x06\x07", 4)))
    {
        QByteArray more;
        if (!reader.get(static_cast<qint64>(littleEndian(tail, (last - 12), 8)), 56, more))
            return contents;
        if ((more.size() == 56) && more.startsWith(QByteArray("PK\x06\x06", 4)))
        {
            listSize = static_cast<qint64>(littleEndian(more, 40, 8));
            listAt = static_cast<qint64>(littleEndian(more, 48, 8));
        }
    }
    QByteArray list;
    if ((listSize <= 0) || (listSize > (16 * MB)) || !reader.get(listAt, listSize, list))
        return contents;

    struct Entry
    {
        Inner inner;
        qint64 at = 0;
        qint64 packed = 0;
    };
    QList<Entry> entries;
    for (qsizetype at = 0; (at + 46) <= list.size();)
    {
        if (list.mid(at, 4) != QByteArray("PK\x01\x02", 4))
            break;
        const int flags = static_cast<int>(littleEndian(list, (at + 8), 2));
        const int method = static_cast<int>(littleEndian(list, (at + 10), 2));
        Entry entry;
        entry.packed = static_cast<qint64>(littleEndian(list, (at + 20), 4));
        entry.inner.size = static_cast<qint64>(littleEndian(list, (at + 24), 4));
        const qsizetype nameLength = static_cast<qsizetype>(littleEndian(list, (at + 28), 2));
        const qsizetype extraLength = static_cast<qsizetype>(littleEndian(list, (at + 30), 2));
        const qsizetype commentLength = static_cast<qsizetype>(littleEndian(list, (at + 32), 2));
        entry.at = static_cast<qint64>(littleEndian(list, (at + 42), 4));
        entry.inner.name = QString::fromUtf8(list.mid((at + 46), nameLength));
        entry.inner.isLocked = (flags & 1) || (method == 99);
        entry.inner.isPacked = (method != 0);

        // numbers that need more room are further back
        for (qsizetype extra = at + 46 + nameLength; ((extra + 4) <= (at + 46 + nameLength + extraLength)) && ((extra + 4) <= list.size());)
        {
            const int kind = static_cast<int>(littleEndian(list, extra, 2));
            const qsizetype length = static_cast<qsizetype>(littleEndian(list, (extra + 2), 2));
            qsizetype place = extra + 4;
            if ((kind == 1) && ((place + length) <= list.size()))
            {
                for (qint64 *number : {&entry.inner.size, &entry.packed, &entry.at})
                {
                    if ((*number == 0xFFFFFFFFLL) && ((place + 8) <= (extra + 4 + length)))
                    {
                        *number = static_cast<qint64>(littleEndian(list, place, 8));
                        place += 8;
                    }
                }
            }
            extra += 4 + length;
        }
        at += 46 + nameLength + extraLength + commentLength;
        if ((entry.inner.size > 0) && !entry.inner.name.endsWith(u'/') && isWanted(entry.inner.name))
            entries.append(entry);
    }

    // where one really starts is only known when its own line is seen
    std::ranges::stable_sort(entries, [](const Entry &left, const Entry &right) { return left.inner.size > right.inner.size; });
    if (entries.size() > 24)
        entries.resize(24);
    for (Entry &entry : entries)
    {
        QByteArray line;
        if (entry.inner.isLocked)
        {
            contents.files.append(entry.inner);
            continue;
        }
        if (!reader.get(entry.at, 30, line, (4 * KB)) || (line.size() < 30) || !line.startsWith(QByteArray("PK\x03\x04", 4)))
            continue;
        const qint64 start = entry.at + 30 + static_cast<qint64>(littleEndian(line, 26, 2)) + static_cast<qint64>(littleEndian(line, 28, 2));
        if (entry.inner.isPacked)
            entry.inner.parts = {{.from = entry.at, .to = std::min(size, (start + entry.packed))}};
        else
            entry.inner.parts = {{.from = start, .to = std::min(size, (start + entry.inner.size))}};
        contents.files.append(entry.inner);
    }
    return contents;
}

namespace
{
    struct RarBlock
    {
        enum class Kind { Other, File, End, Locked };

        Kind kind = Kind::Other;
        qint64 length = 0;          // of its header
        qint64 data = 0;            // what follows it
        qint64 size = 0;            // unpacked
        QString name;
        bool isPacked = false;
        bool isLocked = false;
        bool goesOn = false;        // it began in an earlier volume
    };

    bool readNumber(const QByteArray &data, qsizetype &at, quint64 &number)
    {
        number = 0;
        for (int i = 0; i < 10; ++i)
        {
            if (at >= data.size())
                return false;
            const auto byte = static_cast<quint8>(data.at(at++));
            number |= static_cast<quint64>(byte & 0x7F) << (7 * i);
            if (!(byte & 0x80))
                return true;
        }
        return false;
    }

    bool readRar4(const QByteArray &data, RarBlock &block)
    {
        if (data.size() < 7)
            return false;
        const auto kind = static_cast<quint8>(data.at(2));
        const int flags = static_cast<int>(littleEndian(data, 3, 2));
        block.length = static_cast<qint64>(littleEndian(data, 5, 2));
        if ((block.length < 7) || (kind < 0x72) || (kind > 0x7B))
            return false;
        if (((flags & 0x8000) || (kind == 0x74) || (kind == 0x7A)) && (data.size() >= 11))
            block.data = static_cast<qint64>(littleEndian(data, 7, 4));
        if (kind == 0x73)
            block.kind = (flags & 0x80) ? RarBlock::Kind::Locked : RarBlock::Kind::Other;
        else if (kind == 0x7B)
            block.kind = RarBlock::Kind::End;
        if (((kind != 0x74) && (kind != 0x7A)) || (data.size() < 32))
            return true;

        block.size = static_cast<qint64>(littleEndian(data, 11, 4));
        const int method = static_cast<quint8>(data.at(25));
        const qsizetype nameLength = static_cast<qsizetype>(littleEndian(data, 26, 2));
        qsizetype nameAt = 32;
        if ((flags & 0x100) && (data.size() >= 40))
        {
            block.data |= static_cast<qint64>(littleEndian(data, 32, 4)) << 32;
            block.size |= static_cast<qint64>(littleEndian(data, 36, 4)) << 32;
            nameAt = 40;
        }
        if (kind == 0x7A)
            return true;
        QByteArray name = data.mid(nameAt, nameLength);
        if (const qsizetype end = name.indexOf('\0'); end >= 0)
            name.truncate(end);
        block.name = QString::fromUtf8(name).replace(u'\\', u'/');
        block.isPacked = (method != 0x30);
        block.isLocked = (flags & 0x04);
        block.goesOn = (flags & 0x01);
        if ((flags & 0xE0) != 0xE0)
            block.kind = RarBlock::Kind::File;
        return true;
    }

    bool readRar5(const QByteArray &data, RarBlock &block)
    {
        qsizetype at = 4;
        quint64 headerSize = 0;
        quint64 kind = 0;
        quint64 flags = 0;
        quint64 extraSize = 0;
        quint64 dataSize = 0;
        if (!readNumber(data, at, headerSize) || (headerSize == 0) || (headerSize > (2 * MB)))
            return false;
        const qsizetype end = at + static_cast<qsizetype>(headerSize);
        if (!readNumber(data, at, kind) || !readNumber(data, at, flags))
            return false;
        if ((flags & 1) && !readNumber(data, at, extraSize))
            return false;
        if ((flags & 2) && !readNumber(data, at, dataSize))
            return false;
        block.length = end;
        block.data = static_cast<qint64>(dataSize);
        if (kind == 4)
            block.kind = RarBlock::Kind::Locked;
        else if (kind == 5)
            block.kind = RarBlock::Kind::End;
        if (kind != 2)
            return true;

        quint64 fileFlags = 0;
        quint64 size = 0;
        quint64 attributes = 0;
        quint64 packing = 0;
        quint64 system = 0;
        quint64 nameLength = 0;
        if (!readNumber(data, at, fileFlags) || !readNumber(data, at, size) || !readNumber(data, at, attributes))
            return false;
        at += ((fileFlags & 2) ? 4 : 0) + ((fileFlags & 4) ? 4 : 0);
        if (!readNumber(data, at, packing) || !readNumber(data, at, system) || !readNumber(data, at, nameLength))
            return false;
        block.size = static_cast<qint64>(size);
        block.name = QString::fromUtf8(data.mid(at, static_cast<qsizetype>(nameLength)));
        block.isPacked = (((packing >> 7) & 7) != 0);
        block.goesOn = (flags & 0x08);
        for (qsizetype extra = end - static_cast<qsizetype>(extraSize); (extraSize > 0) && (extra > 0) && (extra < std::min(end, data.size()));)
        {
            quint64 length = 0;
            quint64 what = 0;
            if (!readNumber(data, extra, length) || (length == 0))
                break;
            const qsizetype next = extra + static_cast<qsizetype>(length);
            if (readNumber(data, extra, what) && (what == 1))
                block.isLocked = true;
            extra = next;
        }
        if (!(fileFlags & 1))
            block.kind = RarBlock::Kind::File;
        return true;
    }
}

Contents VideoIndex::readRar(const QList<qint64> &volumes, const Read &read, const IsWanted &isWanted)
{
    Contents contents;
    qint64 total = 0;
    for (const qint64 size : volumes)
        total += size;
    Reader reader {total, read, contents.needs};

    // every volume begins with a line about what's in it, so they can all be asked for at once
    qint64 start = 0;
    for (const qint64 size : volumes)
    {
        QByteArray data;
        reader.get(start, std::min<qint64>(size, 512), data, (4 * KB));
        start += size;
    }
    if (reader.isMissing())
        return contents;

    QList<Inner> all;
    qint64 mainEnd = 0;
    start = 0;
    for (const qint64 size : volumes)
    {
        const qint64 end = start + size;
        QByteArray data;
        if (!reader.get(start, 16, data))
            return contents;
        const bool isNew = data.startsWith(QByteArray("Rar!\x1A\x07\x01\x00", 8));
        if (!isNew && !data.startsWith(QByteArray("Rar!\x1A\x07\x00", 7)))
        {
            // maybe a part is missing. What was there until here can still be used
            break;
        }
        contents.isReadable = true;
        qint64 at = start + (isNew ? 8 : 7);
        for (int i = 0; (i < 400) && ((at + 7) < end); ++i)
        {
            RarBlock block;
            if (!reader.get(at, std::min<qint64>((end - at), 512), data, (4 * KB)))
                break;
            if (!(isNew ? readRar5(data, block) : readRar4(data, block)))
                break;
            if (block.length > data.size())
            {
                // a long name, or a lot said about it
                if (!reader.get(at, std::min<qint64>((end - at), block.length), data, block.length) || !(isNew ? readRar5(data, block) : readRar4(data, block)))
                    break;
            }
            if (block.kind == RarBlock::Kind::Locked)
            {
                contents.isLocked = true;
                return contents;
            }
            if (block.kind == RarBlock::Kind::End)
                break;
            const qint64 body = at + block.length;
            if (block.kind == RarBlock::Kind::File)
            {
                const Part part {.from = body, .to = std::min(end, (body + block.data))};
                if (block.goesOn && !all.isEmpty() && (all.last().name == block.name))
                {
                    all.last().parts.append(part);
                }
                else if (!block.goesOn)
                {
                    Inner inner {.name = block.name, .size = block.size, .parts = {part}, .isPacked = block.isPacked, .isLocked = block.isLocked};
                    // to unpack it, its own line and the archive's are needed as well
                    if (block.isPacked)
                        inner.parts = {{.from = start, .to = mainEnd}, {.from = at, .to = part.to}};
                    all.append(inner);
                }
            }
            else if (mainEnd <= start)
            {
                mainEnd = body + block.data;
            }
            at = body + block.data;
        }
        if (reader.isMissing())
            return contents;
        start = end;
    }
    for (const Inner &inner : asConst(all))
    {
        if ((inner.size > 0) && isWanted(inner.name))
            contents.files.append(inner);
    }
    return contents;
}
