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

#pragma once

#include <functional>

#include <QByteArray>
#include <QList>
#include <QMap>
#include <QString>

// Dio: what the beginning of a video, or the list in an archive, says about where the rest is, so only those bytes have to be
// loaded. Everything here only looks at bytes it's given. When some are missing it says which, and is asked again once they're
// there.
namespace VideoIndex
{
    // A stretch of a file, in bytes; "to" isn't part of it
    struct Part
    {
        qint64 from = 0;
        qint64 to = 0;

        bool operator==(const Part &other) const = default;
    };

    // What's there from a place on, up to so many bytes; less, or nothing, when it isn't there yet
    using Read = std::function<QByteArray (qint64 from, qint64 most)>;

    struct Look
    {
        enum class Kind
        {
            Jump,           // a player finds any time in it by its index
            Window          // it can be read from anywhere: "head", and then what comes from some place on
        };

        Kind kind = Kind::Jump;
        QList<Part> needs;                  // look again when these are there
        QList<Part> index;                  // what a player reads before it can go to a place
        QMap<qint64, QByteArray> patches;   // shown instead of what's really there: a big thing that nobody needs, as nothing
        QList<Part> blanks;                 // and what's in it, so it isn't loaded
        // for a window
        QString format;                     // as ffmpeg calls it
        qint64 head = 0;                    // how much of the beginning belongs in front of it
        qint64 start = 0;                   // where the pictures start
        int step = 1;                       // it can start at every so many bytes from there
    };

    Look lookAt(qint64 size, const Read &read);

    // Of a film: from when to when, and where that is in the file
    struct Stretch
    {
        double from = 0;
        double to = 0;
        qint64 start = 0;
        qint64 end = 0;
    };

    // A film that says where each of its whole pictures is (Matroska, MP4). Then nothing but its header, that list and those
    // pictures has to be loaded: a few megabytes of a film that has fifty thousand
    class Film
    {
    public:
        enum class Kind { None, Matroska, Mp4 };

        // Again, with the same one, as long as it needs something
        void open(qint64 size, const Read &read);

        bool isOpen() const;                // it knows where they are
        const QList<Part> &needs() const;
        double length() const;              // in seconds
        QString format() const;             // as ffmpeg calls what cut() makes

        int near(double time) const;        // the picture that's closest to that
        // A small film with only that picture in it. Empty when something for it isn't there yet, or when it isn't what it should be
        QByteArray cut(int picture, const Read &read, QList<Part> &needs) const;
        // What can be played of it when only these parts of the file are there, each from a whole picture on
        QList<Stretch> stretches(const QList<Part> &here, const Read &read, QList<Part> &needs) const;

    private:
        struct Cue
        {
            double time = 0;
            qint64 cluster = 0;
            qint64 inside = -1;
        };

        struct Table
        {
            qint64 at = -1;
            qint64 size = 0;
        };

        struct Mark
        {
            double time = 0;
            qint64 place = 0;
        };

        void openMatroska(const Read &read);
        void openMp4(const Read &read);
        QByteArray cutMatroska(int picture, const Read &read, QList<Part> &needs) const;
        QByteArray cutMp4(int picture, const Read &read, QList<Part> &needs) const;
        QList<Mark> marksMp4(const Read &read, QList<Part> &needs) const;

        Kind m_kind = Kind::None;
        bool m_isOpen = false;
        bool m_isOver = false;              // nothing can be known about it
        qint64 m_size = 0;
        double m_length = 0;
        QList<Part> m_needs;
        QByteArray m_head;                  // what belongs in front of a picture

        // Matroska
        quint64 m_track = 0;
        QList<Cue> m_cues;

        // MP4
        double m_scale = 0;                 // of its clock, a second
        QByteArray m_boxes[4];              // about the film, the track, its clock and how it's made
        QByteArray m_kindBox;
        QByteArray m_infoBoxes;
        QByteArray m_times;                 // how many pictures last how long
        QByteArray m_whole;                 // which of them are whole ones; empty when all are
        QByteArray m_runs;                  // how many are in a chunk
        Table m_sizes;
        Table m_places;
        quint32 m_sameSize = 0;
        quint32 m_count = 0;
        bool m_isLong = false;              // places take 8 bytes
        bool m_isSmall = false;
    };

    // ---- Archives

    struct Inner
    {
        QString name;
        qint64 size = 0;
        QList<Part> parts;                  // of the archive; all its volumes one after the other count as one file
        bool isPacked = false;              // really compressed: only from its beginning on, and "parts" is what to unpack
        bool isLocked = false;              // with a password
    };

    struct Contents
    {
        QList<Part> needs;
        QList<Inner> files;
        bool isLocked = false;              // not even the names can be seen
        bool isReadable = false;            // it's an archive this knows
    };

    using IsWanted = std::function<bool (const QString &name)>;

    Contents readZip(qint64 size, const Read &read, const IsWanted &isWanted);
    Contents readRar(const QList<qint64> &volumes, const Read &read, const IsWanted &isWanted);
}
