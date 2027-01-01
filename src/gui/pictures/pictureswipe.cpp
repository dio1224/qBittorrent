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
#include "pictureswipe.h"

#include <algorithm>
#include <cmath>

#include <QEasingCurve>
#include <QVariantAnimation>
#include <QWheelEvent>

namespace
{
    const double ENOUGH = 7;        // pixels, until it's clear that it goes sideways
    const int NOTCH = 120;
}

PictureSwipe::PictureSwipe(QObject *parent)
    : QObject(parent)
    , m_animation {new QVariantAnimation(this)}
{
    m_animation->setDuration(230);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value)
    {
        m_position = value.toDouble();
        emit moved(m_on.key);
    });
    connect(m_animation, &QVariantAnimation::finished, this, [this]
    {
        m_isMoving = false;
        emit moved(m_on.key);
    });
}

bool PictureSwipe::isMoving(const QString &key) const
{
    return m_isMoving && (m_on.key == key);
}

double PictureSwipe::position() const
{
    return m_position;
}

QString PictureSwipe::key() const
{
    return m_on.key;
}

void PictureSwipe::leave()
{
    if (!m_isMoving)
        m_on = {};
}

void PictureSwipe::turn(const On &on, const int index)
{
    begin(on);
    goTo(index);
}

void PictureSwipe::stop()
{
    m_animation->stop();
    m_isMoving = false;
}

void PictureSwipe::begin(const On &on)
{
    if (m_animation->state() == QAbstractAnimation::Running)
    {
        // caught while it still moves: it goes on from there
        const bool isSame = (m_on.key == on.key);
        const double position = m_position;
        m_animation->stop();
        if (!isSame)
            emit moved(m_on.key);
        m_on = on;
        m_position = isSame ? position : on.current;
    }
    else
    {
        m_on = on;
        m_position = on.current;
    }
    m_isMoving = true;
    m_start = std::round(m_position);
    m_speed = 0;
    m_since.start();
}

void PictureSwipe::moveBy(const double pixels)
{
    // past the first and the last one it only gives a little
    const bool isPast = (m_position < 0) || (m_position > (m_on.count - 1));
    const double by = (-pixels / std::max(1, m_on.width)) * (isPast ? 0.3 : 1);
    m_position = std::clamp((m_position + by), -0.3, (m_on.count - 0.7));
    const double passed = std::max<qint64>(1, m_since.restart()) / 1000.0;
    m_speed = (0.6 * m_speed) + (0.4 * (by / passed));
    emit moved(m_on.key);
}

void PictureSwipe::settle()
{
    if (!m_isMoving || (m_animation->state() == QAbstractAnimation::Running))
        return;
    if (m_since.elapsed() > 120)
        m_speed = 0;        // it was held still before it was let go
    const double aim = m_position + std::clamp((m_speed * 0.2), -0.7, 0.7);
    int index = static_cast<int>(std::round(aim));
    // one at a time, unless it was pulled farther than that
    if (std::abs(m_position - m_start) < 1)
        index = std::clamp(index, (static_cast<int>(m_start) - 1), (static_cast<int>(m_start) + 1));
    goTo(std::clamp(index, 0, (m_on.count - 1)));
}

void PictureSwipe::goTo(const int index)
{
    m_animation->stop();
    m_isMoving = true;
    m_animation->setStartValue(m_position);
    m_animation->setEndValue(static_cast<double>(index));
    m_animation->start();
    emit settled(m_on.key, index);
}

bool PictureSwipe::wheel(const QWheelEvent *event, const On &on)
{
    const QPointF by = event->pixelDelta().isNull() ? (QPointF(event->angleDelta()) / 3) : QPointF(event->pixelDelta());
    switch (event->phase())
    {
    case Qt::NoScrollPhase:
        {
            // a mouse with a wheel that goes sideways, or with Shift
            const QPoint angle = event->angleDelta();
            if ((on.count < 2) || (std::abs(angle.x()) <= std::abs(angle.y())))
                return false;
            m_notches += angle.x();
            if (std::abs(m_notches) < NOTCH)
                return true;
            const int step = (m_notches > 0) ? -1 : 1;
            m_notches = 0;
            if (m_animation->state() != QAbstractAnimation::Running)
                begin(on);
            goTo(std::clamp((static_cast<int>(std::round(m_animation->state() == QAbstractAnimation::Running ? m_animation->endValue().toDouble() : m_position)) + step), 0, (m_on.count - 1)));
            return true;
        }
    case Qt::ScrollMomentum:
        return m_way == Way::Sideways;      // it has stopped by itself
    case Qt::ScrollEnd:
        if (m_way == Way::Sideways)
            settle();
        return m_way == Way::Sideways;
    case Qt::ScrollBegin:
        m_way = Way::Unknown;
        m_travel = {};
        m_under = on;
        break;
    default:
        break;
    }

    if (m_way == Way::Unknown)
    {
        m_travel += by;
        if ((std::abs(m_travel.x()) + std::abs(m_travel.y())) < 3)
            return false;
        m_way = ((m_under.count > 1) && (std::abs(m_travel.x()) > std::abs(m_travel.y()))) ? Way::Sideways : Way::Other;
        if (m_way == Way::Sideways)
            begin(m_under);
    }
    if (m_way != Way::Sideways)
        return false;
    moveBy(by.x());
    return true;
}

void PictureSwipe::press(const QPointF &pos, const On &on)
{
    m_pressedOn = on;
    m_pressed = pos;
    m_isDragging = false;
}

bool PictureSwipe::move(const QPointF &pos)
{
    if (m_pressedOn.count < 2)
        return false;
    if (!m_isDragging)
    {
        const QPointF by = pos - m_pressed;
        if ((std::abs(by.x()) < ENOUGH) || (std::abs(by.x()) < std::abs(by.y())))
            return false;
        m_isDragging = true;
        m_last = m_pressed.x();
        begin(m_pressedOn);
    }
    moveBy(pos.x() - m_last);
    m_last = pos.x();
    return true;
}

bool PictureSwipe::release()
{
    const bool wasDragging = m_isDragging;
    m_isDragging = false;
    m_pressedOn = {};
    if (wasDragging)
        settle();
    return wasDragging;
}
