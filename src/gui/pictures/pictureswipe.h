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

#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QString>

class QVariantAnimation;
class QWheelEvent;

// Dio: goes through the pictures of one result or download like on a phone: with two fingers, or with the button held down.
// The picture comes along with them, and stops at the next one
class PictureSwipe final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(PictureSwipe)

public:
    // The pictures under the mouse
    struct On
    {
        QString key;
        int count = 0;
        int current = 0;
        int width = 1;      // of one of them
    };

    explicit PictureSwipe(QObject *parent);

    bool isMoving(const QString &key) const;
    double position() const;            // of the one that's moving: 2.3 is a little past the third picture
    QString key() const;                // the one that was moved last, until the mouse leaves it
    void leave();
    void turn(const On &on, int index);     // by itself, to one beside it
    void stop();

    // True when it's theirs, and nothing else should happen
    bool wheel(const QWheelEvent *event, const On &on);
    void press(const QPointF &pos, const On &on);
    bool move(const QPointF &pos);
    bool release();                     // it was moved, so that wasn't a click

signals:
    void moved(const QString &key);
    void settled(const QString &key, int index);

private:
    enum class Way
    {
        Unknown,
        Sideways,
        Other
    };

    void begin(const On &on);
    void moveBy(double pixels);
    void settle();
    void goTo(int index);

    On m_on;
    QVariantAnimation *m_animation = nullptr;
    bool m_isMoving = false;
    double m_position = 0;
    double m_start = 0;
    double m_speed = 0;                 // pictures a second
    QElapsedTimer m_since;

    // two fingers
    On m_under;
    Way m_way = Way::Other;
    QPointF m_travel;
    int m_notches = 0;

    // the button
    On m_pressedOn;
    QPointF m_pressed;
    double m_last = 0;
    bool m_isDragging = false;
};
