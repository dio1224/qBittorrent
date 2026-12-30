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

#include <cstdint>

namespace BitTorrent
{
    // Dio: when a download should ask for new seeders before its trackers' own schedule. Fed once a minute.
    class SeederSearchTiming
    {
    public:
        static constexpr std::int64_t MINUTE = 60 * 1000;
        static constexpr std::int64_t SLOW_RATE = 1024 * 1024;               // bytes per second
        static constexpr std::int64_t STALLED_EVERY = 5 * MINUTE;
        static constexpr std::int64_t LONG_STALLED_EVERY = 15 * MINUTE;      // once it has been stalled for LONG_STALLED
        static constexpr std::int64_t LONG_STALLED = 3 * 60 * MINUTE;
        static constexpr std::int64_t SLOW_EVERY = 15 * MINUTE;

        // True when it is time to ask. nowMs has to keep growing.
        bool update(const std::int64_t rate, const std::int64_t nowMs)
        {
            const Mode mode = (rate <= 0) ? Mode::Stalled : (rate < SLOW_RATE) ? Mode::Slow : Mode::Fast;

            // A gap means that the computer slept or the torrent was away: start over
            if ((m_lastUpdate >= 0) && ((nowMs - m_lastUpdate) > (5 * MINUTE)))
                *this = {};
            m_lastUpdate = nowMs;

            // One odd minute doesn't count as a change
            if (mode != m_mode)
            {
                if (mode != m_candidate)
                {
                    m_candidate = mode;
                    m_candidateSince = nowMs;
                }
                if ((m_mode != Mode::Unknown) && ((nowMs - m_candidateSince) < (2 * MINUTE)))
                    return false;

                // m_lastAsk stays, so that switching back and forth can't ask more often
                m_mode = mode;
                m_since = m_candidateSince;
            }
            m_candidate = m_mode;

            if (m_lastAsk < 0)
                m_lastAsk = nowMs;      // it has just asked by itself, when it started

            std::int64_t interval = SLOW_EVERY;
            if (m_mode == Mode::Fast)
                return false;
            if (m_mode == Mode::Stalled)
                interval = ((nowMs - m_since) >= LONG_STALLED) ? LONG_STALLED_EVERY : STALLED_EVERY;

            // The timer isn't exact, so a few seconds early is fine
            if ((nowMs - m_lastAsk) < (interval - (5 * 1000)))
                return false;

            m_lastAsk = nowMs;
            return true;
        }

    private:
        enum class Mode {Unknown, Stalled, Slow, Fast};

        Mode m_mode = Mode::Unknown;
        Mode m_candidate = Mode::Unknown;
        std::int64_t m_candidateSince = -1;
        std::int64_t m_since = -1;
        std::int64_t m_lastAsk = -1;
        std::int64_t m_lastUpdate = -1;
    };
}
