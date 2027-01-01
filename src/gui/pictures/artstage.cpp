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

#include "artstage.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include <QAbstractButton>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QWheelEvent>

#include "base/global.h"
#include "gui/shell/shellstyle.h"
#include "gui/shell/motion.h"
#include "gui/shell/symbols.h"
#include "pictureswipe.h"

using namespace std::chrono_literals;

namespace
{
    const QString KEY = u"art"_s;
    const int ARROW = 26;
    const double WIDE = 16.0 / 9;
    const double NEAR = 0.04;           // as good as the same shape
}

// To the one before or the next one. Round, and clear on any picture
class ArrowButton final : public QAbstractButton
{
public:
    ArrowButton(const bool isBack, QWidget *parent)
        : QAbstractButton(parent)
        , m_isBack {isBack}
    {
        setFixedSize(ARROW, ARROW);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::ArrowCursor);
        setAccessibleName(isBack ? ArtStage::tr("Previous Picture") : ArtStage::tr("Next Picture"));
        setToolTip(accessibleName());
        m_warmth.onChange([this](double) { update(); });
    }

protected:
    void enterEvent(QEnterEvent *) override { m_warmth.go(1, 160); }
    void leaveEvent(QEvent *) override { m_warmth.go(0, 200); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter {this};
        painter.setRenderHint(QPainter::Antialiasing);
        const double depth = isDown() ? 0.86 : (0.46 + (0.26 * m_warmth));
        painter.setPen(QPen(QColor(255, 255, 255, 46), 1));
        painter.setBrush(QColor(14, 14, 18, static_cast<int>(depth * 255)));
        painter.drawEllipse(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        Symbols::paint(&painter, rect().translated((m_isBack ? -1 : 1), 0), (m_isBack ? u"chevron.left"_s : u"chevron.right"_s), 11, QColor(255, 255, 255, 240), 700);
    }

private:
    bool m_isBack = false;
    Motion::Value m_warmth;
};

ArtStage::ArtStage(QWidget *parent)
    : QWidget(parent)
    , m_swipe {new PictureSwipe(this)}
    , m_back {new ArrowButton(true, this)}
    , m_next {new ArrowButton(false, this)}
    , m_countTimer {new QTimer(this)}
{
    setFocusPolicy(Qt::TabFocus);
    setMouseTracking(true);
    m_back->hide();
    m_next->hide();
    connect(m_back, &QAbstractButton::clicked, this, [this] { step(-1); });
    connect(m_next, &QAbstractButton::clicked, this, [this] { step(1); });
    connect(m_swipe, &PictureSwipe::moved, this, qOverload<>(&QWidget::update));
    connect(m_swipe, &PictureSwipe::settled, this, [this](const QString &, const int index) { setCurrent(index); });
    m_countTimer->setSingleShot(true);
    m_countTimer->setInterval(1600ms);
    connect(m_countTimer, &QTimer::timeout, this, qOverload<>(&QWidget::update));
    connect(Pictures::instance(), &Pictures::pictureReady, this, [this](const QString &address)
    {
        if (!std::ranges::any_of(asConst(m_show.pictures), [&address](const Picture &picture) { return picture.small == address; }))
            return;
        update();
        // now it's known how wide it is
        if (!isCover(m_current) && (m_show.pictures.value(picture()).small == address))
        {
            const double before = ratioOf(m_current);
            pixmapOf(m_current);
            if (std::abs(ratioOf(m_current) - before) > NEAR)
                emit reshaped();
        }
    });
}

void ArtStage::show(const Show &show)
{
    const bool isSame = (show.key == m_show.key);
    const bool hadCover = m_show.hasCover;
    const bool isCoverNew = (show.cover.cacheKey() != m_show.cover.cacheKey()) || (show.isSquare != m_show.isSquare);
    if (isSame && !isCoverNew && (show.hasCover == m_show.hasCover) && (show.pictures == m_show.pictures) && (show.symbol == m_show.symbol))
        return;
    m_show = show;
    if (isCoverNew)
        m_coverPixmap = {};
    // the artwork goes in front of the others, also when it comes late. Whoever has turned on already stays where he is
    if (!isSame)
        m_current = 0;
    else if ((hadCover != m_show.hasCover) && (m_current > 0))
        m_current += m_show.hasCover ? 1 : -1;
    m_current = std::clamp(m_current, 0, std::max(0, (count() - 1)));
    if (!isSame)
        m_countTimer->stop();
    place();
    sayWhere();
    update();
}

void ArtStage::setOnPicture(const bool isOnPicture)
{
    m_isOnPicture = isOnPicture;
    update();
}

int ArtStage::count() const
{
    return static_cast<int>(m_show.pictures.size()) + (m_show.hasCover ? 1 : 0);
}

int ArtStage::current() const
{
    return m_current;
}

bool ArtStage::isCover(const int index) const
{
    return m_show.hasCover && (index == 0);
}

int ArtStage::picture() const
{
    return m_current - (m_show.hasCover ? 1 : 0);
}

void ArtStage::setPicture(const int picture)
{
    setCurrent(picture + (m_show.hasCover ? 1 : 0));
}

void ArtStage::step(const int by)
{
    const int all = count();
    if (all < 2)
        return;
    const int next = (((m_current + by) % all) + all) % all;
    pixmapOf(next);         // which says how wide it is, when it's here
    if ((std::abs(next - m_current) == 1) && (std::abs(ratioOf(next) - ratio()) <= NEAR) && isVisible() && !Motion::isReduced())
        m_swipe->turn({.key = KEY, .count = all, .current = m_current, .width = (width() + 10)}, next);
    else
        setCurrent(next);
}

void ArtStage::setReshape(const std::function<void (const std::function<void ()> &)> &reshape)
{
    m_reshape = reshape;
}

double ArtStage::ratio() const
{
    return ratioOf(m_current);
}

double ArtStage::ratioOf(const int index) const
{
    if (isCover(index) || (count() == 0))
        return m_show.isSquare ? 1 : (2.0 / 3);
    return m_ratios.value(m_show.pictures.value(index - (m_show.hasCover ? 1 : 0)).small, (m_show.isSquare ? 1 : WIDE));
}

void ArtStage::setCurrent(const int index)
{
    if ((index < 0) || (index >= count()) || (index == m_current))
        return;
    pixmapOf(index);
    const auto change = [this, index]
    {
        m_current = index;
        m_countTimer->start();
        sayWhere();
        update();
    };
    if (m_reshape && (std::abs(ratioOf(index) - ratio()) > NEAR))
    {
        m_reshape([this, change]
        {
            m_swipe->stop();
            change();
        });
    }
    else
    {
        change();
    }
    // the next one is there when it's turned to
    if (const int next = picture() + 1; (next > 0) && (next < m_show.pictures.size()))
        Pictures::instance()->prefetch(m_show.pictures[next].small);
    emit turned(picture());
}

void ArtStage::sayWhere()
{
    const QString what = isCover(m_current) ? tr("Artwork") : (count() > 0) ? tr("Picture") : tr("No Picture");
    setAccessibleName((count() > 1) ? tr("%1, %2 of %3").arg(what, QString::number(m_current + 1), QString::number(count())) : what);
}

void ArtStage::place()
{
    const bool areThere = (count() > 1) && (width() >= (2 * ARROW) + 20);
    m_back->setVisible(areThere);
    m_next->setVisible(areThere);
    m_back->move(6, ((height() - ARROW) / 2));
    m_next->move((width() - ARROW - 6), ((height() - ARROW) / 2));
}

QPixmap ArtStage::pixmapOf(const int index) const
{
    if (isCover(index))
    {
        if (m_coverPixmap.isNull() && !m_show.cover.isNull() && !size().isEmpty())
        {
            // as high as the place it has when it's shown, however wide that is right now
            const qreal ratio = devicePixelRatioF();
            const QSize pixels = QSizeF((height() * ratioOf(0) * ratio), (height() * ratio)).toSize();
            QImage image = m_show.cover.scaled(pixels, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            image = image.copy(((image.width() - pixels.width()) / 2), ((image.height() - pixels.height()) / 2), pixels.width(), pixels.height());
            m_coverPixmap = QPixmap::fromImage(image);
            m_coverPixmap.setDevicePixelRatio(ratio);
        }
        return m_coverPixmap;
    }
    const QString address = m_show.pictures.value(index - (m_show.hasCover ? 1 : 0)).small;
    if (address.isEmpty())
        return {};
    const QPixmap pixmap = Pictures::instance()->pixmap(address, QSize(std::max(width(), 320), std::max(height(), 180)), devicePixelRatioF());
    if (!pixmap.isNull() && !m_ratios.contains(address))
        m_ratios.insert(address, std::clamp((pixmap.width() / static_cast<double>(std::max(1, pixmap.height()))), 0.5, 2.5));
    return pixmap;
}

void ArtStage::paintEvent(QPaintEvent *)
{
    QPainter painter {this};
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QRectF area = rect();
    const qreal radius = m_show.isSquare ? 8 : 7;
    const QColor ink = m_isOnPicture ? QColor(255, 255, 255) : palette().color(QPalette::WindowText);
    QPainterPath shape;
    shape.addRoundedRect(area, radius, radius);
    painter.setClipPath(shape);

    const auto paintOne = [&](const int index, const qreal x)
    {
        const QPixmap picture = pixmapOf(index);
        if (picture.isNull())
        {
            painter.fillRect(area.translated(x, 0), Shell::faded(ink, (m_isOnPicture ? 0.10 : 0.06)));
            Symbols::paint(&painter, rect().translated(qRound(x), 0), ((isCover(index) || (count() == 0)) ? m_show.symbol : u"photo"_s), 34, Shell::faded(ink, 0.5), 400);
            return;
        }
        const QSizeF own = picture.deviceIndependentSize();
        const bool isFilling = std::abs((own.width() / own.height()) - (area.width() / area.height())) < 0.06;
        const QSizeF fitted = own.scaled(area.size(), (isFilling ? Qt::KeepAspectRatioByExpanding : Qt::KeepAspectRatio));
        if (!isFilling)
            painter.fillRect(area.translated(x, 0), Shell::faded(ink, (m_isOnPicture ? 0.10 : 0.06)));
        painter.drawPixmap(QRectF(QPointF((((area.width() - fitted.width()) / 2) + x), ((area.height() - fitted.height()) / 2)), fitted), picture, QRectF(picture.rect()));
    };
    if (m_swipe->isMoving(KEY) && (count() > 1))
    {
        const double position = m_swipe->position();
        const int first = std::clamp(static_cast<int>(std::floor(position)), 0, (count() - 1));
        const double by = (position - first) * (width() + 10);
        paintOne(first, -by);
        if (first < (count() - 1))
            paintOne((first + 1), (width() + 10 - by));
    }
    else
    {
        paintOne(m_current, 0);
    }
    painter.setClipping(false);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen((m_isOnPicture ? QColor(255, 255, 255, 34) : QColor(0, 0, 0, 30)), 1));
    painter.drawRoundedRect(area.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);

    if ((count() > 1) && (underMouse() || m_countTimer->isActive()))
    {
        painter.setFont(Shell::font(11, QFont::Medium));
        const QString text = tr("%1 of %2").arg(QString::number(m_current + 1), QString::number(count()));
        const QFontMetrics metrics {painter.font()};
        const QSize plate {(metrics.horizontalAdvance(text) + 16), (metrics.height() + 5)};
        const QRectF box {((area.width() - plate.width()) / 2), (area.height() - plate.height() - 8), static_cast<qreal>(plate.width()), static_cast<qreal>(plate.height())};
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(14, 14, 18, 150));
        painter.drawRoundedRect(box, (box.height() / 2), (box.height() / 2));
        painter.setPen(QColor(255, 255, 255, 235));
        painter.drawText(box, Qt::AlignCenter, text);
    }
    if (hasFocus())
    {
        painter.setPen(QPen(Shell::faded((m_isOnPicture ? QColor(Qt::white) : palette().color(QPalette::Accent)), 0.8), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(area.adjusted(1, 1, -1, -1), radius, radius);
    }
}

void ArtStage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (event->size().height() != event->oldSize().height())
        m_coverPixmap = {};
    place();
}

void ArtStage::enterEvent(QEnterEvent *event)
{
    setCursor((count() > 0) ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
    QWidget::enterEvent(event);
}

void ArtStage::leaveEvent(QEvent *event)
{
    update();
    QWidget::leaveEvent(event);
}

void ArtStage::keyPressEvent(QKeyEvent *event)
{
    if (event->modifiers() & ~Qt::KeypadModifier)
        return QWidget::keyPressEvent(event);
    switch (event->key())
    {
    case Qt::Key_Left:
        return step(-1);
    case Qt::Key_Right:
        return step(1);
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (count() > 0)
            emit pressed();
        return;
    default:
        return QWidget::keyPressEvent(event);
    }
}

void ArtStage::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons().testFlag(Qt::LeftButton))
        m_swipe->move(event->position());
}

void ArtStage::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        m_swipe->press(event->position(), {.key = KEY, .count = count(), .current = m_current, .width = (width() + 10)});
    else
        QWidget::mousePressEvent(event);
}

void ArtStage::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return QWidget::mouseReleaseEvent(event);
    if (!m_swipe->release() && rect().contains(event->position().toPoint()) && (count() > 0))
        emit pressed();
}

void ArtStage::wheelEvent(QWheelEvent *event)
{
    if (m_swipe->wheel(event, {.key = KEY, .count = count(), .current = m_current, .width = (width() + 10)}))
        event->accept();
    else
        QWidget::wheelEvent(event);
}
