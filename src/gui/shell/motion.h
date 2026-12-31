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

#include <QPointer>
#include <QVariantAnimation>

class QEasingCurve;
class QObject;
class QWidget;

// How things move here: quick to start, soft to end, like the system's own. Nothing moves when somebody asked for less motion
namespace Motion
{
    bool isReduced();

    const QEasingCurve &smooth();       // no overshoot
    const QEasingCurve &bouncy();       // a little of it, for things that were let go

    // A value on its way to another one. Set anew while it's still moving, it goes on from where it is
    class Value final
    {
    public:
        explicit Value(double value = 0);
        ~Value();
        Value(const Value &) = delete;
        Value &operator=(const Value &) = delete;

        double now() const { return m_now; }
        double goal() const { return m_goal; }
        bool isMoving() const;
        operator double() const { return m_now; }

        void onChange(const std::function<void (double value)> &change);
        void onDone(const std::function<void ()> &done);
        void set(double value);                                 // at once
        void go(double value, int milliseconds = 300, bool isBouncy = false);

    private:
        double m_now = 0;
        double m_goal = 0;
        std::function<void (double)> m_change;
        std::function<void ()> m_done;
        QVariantAnimation *m_animation = nullptr;
    };

    // What the widget shows now fades into what it shows after the change
    void crossFade(QWidget *widget, const std::function<void ()> &change, int milliseconds = 220);
}
