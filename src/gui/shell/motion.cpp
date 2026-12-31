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

#include "motion.h"

#include <cmath>

#include <QEasingCurve>
#include <QPainter>
#include <QPixmap>
#include <QWidget>

#ifdef Q_OS_MACOS
#include "gui/macutilities.h"
#endif

namespace
{
    double settle(const double t)
    {
        // a spring without a bounce, as good as at rest at the end
        const double w = 8.5;
        return (1 - ((1 + (w * t)) * std::exp(-w * t))) / 0.99807;
    }

    double bounce(const double t)
    {
        const double damping = 0.72;
        const double w = 9.5;
        const double wd = w * std::sqrt(1 - (damping * damping));
        const double value = 1 - (std::exp(-damping * w * t) * (std::cos(wd * t) + (((damping * w) / wd) * std::sin(wd * t))));
        return (t >= 1) ? 1 : value;
    }

    QEasingCurve curveOf(const QEasingCurve::EasingFunction function)
    {
        QEasingCurve curve;
        curve.setCustomType(function);
        return curve;
    }

    // Lies over a widget and shows what was there before, less and less of it
    class Veil final : public QWidget
    {
    public:
        Veil(QWidget *parent, const QPixmap &before, const int milliseconds)
            : QWidget(parent)
            , m_before {before}
        {
            setAttribute(Qt::WA_TransparentForMouseEvents);
            setAttribute(Qt::WA_NoSystemBackground);
            setGeometry(parent->rect());
            m_opacity.onChange([this](double) { update(); });
            m_opacity.onDone([this] { deleteLater(); });
            show();
            raise();
            m_opacity.go(0, milliseconds);
        }

    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter painter {this};
            painter.setOpacity(m_opacity);
            painter.drawPixmap(0, 0, m_before);
        }

    private:
        QPixmap m_before;
        Motion::Value m_opacity {1};
    };
}

bool Motion::isReduced()
{
#ifdef Q_OS_MACOS
    return MacUtils::isMotionReduced();
#else
    return false;
#endif
}

const QEasingCurve &Motion::smooth()
{
    static const QEasingCurve curve = curveOf(&settle);
    return curve;
}

const QEasingCurve &Motion::bouncy()
{
    static const QEasingCurve curve = curveOf(&bounce);
    return curve;
}

Motion::Value::Value(const double value)
    : m_now {value}
    , m_goal {value}
{
}

Motion::Value::~Value()
{
    delete m_animation;
}

bool Motion::Value::isMoving() const
{
    return m_animation && (m_animation->state() == QAbstractAnimation::Running);
}

void Motion::Value::onChange(const std::function<void (double)> &change)
{
    m_change = change;
}

void Motion::Value::onDone(const std::function<void ()> &done)
{
    m_done = done;
}

void Motion::Value::set(const double value)
{
    if (m_animation)
        m_animation->stop();
    m_goal = value;
    if (value == m_now)
        return;
    m_now = value;
    if (m_change)
        m_change(value);
}

void Motion::Value::go(const double value, const int milliseconds, const bool isBouncy)
{
    if (value == m_goal)
        return;
    if (isReduced() || (milliseconds <= 0))
    {
        set(value);
        if (m_done)
            m_done();
        return;
    }
    if (!m_animation)
    {
        m_animation = new QVariantAnimation;
        QObject::connect(m_animation, &QVariantAnimation::valueChanged, m_animation, [this](const QVariant &now)
        {
            m_now = now.toDouble();
            if (m_change)
                m_change(m_now);
        });
        QObject::connect(m_animation, &QVariantAnimation::finished, m_animation, [this]
        {
            if (m_done)
                m_done();
        });
    }
    m_animation->stop();
    m_goal = value;
    m_animation->setStartValue(m_now);
    m_animation->setEndValue(value);
    m_animation->setDuration(milliseconds);
    m_animation->setEasingCurve(isBouncy ? bouncy() : smooth());
    m_animation->start();
}

void Motion::crossFade(QWidget *widget, const std::function<void ()> &change, const int milliseconds)
{
    if (isReduced() || !widget->isVisible() || widget->window()->isMinimized())
        return change();
    const QPixmap before = widget->grab();
    change();
    new Veil(widget, before, milliseconds);
}
