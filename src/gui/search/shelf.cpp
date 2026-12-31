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

#include "shelf.h"

#include <algorithm>
#include <cmath>

#include <QFontDatabase>
#include <QHelpEvent>
#include <QJsonObject>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include "base/global.h"
#include "base/settingvalue.h"
#include "gui/pictures/pictures.h"
#include "gui/shell/symbols.h"
#include "plexlibrary.h"
#include "releaseinfo.h"

namespace
{
    const int HEAD = 34;
    const int WIDE = 96;
    const int HIGH = 144;
    const int WORDS = 36;
    const int GAP = 16;
    const int EDGE = 16;

    SettingValue<bool> &isOpenSetting()
    {
        static SettingValue<bool> value {u"Dio/ShelfOpen"_s};
        return value;
    }

    QFont fontOf(const qreal points, const QFont::Weight weight = QFont::Normal)
    {
        QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
        font.setPointSizeF(points);
        font.setWeight(weight);
        return font;
    }

    QColor withAlpha(QColor color, const qreal alpha)
    {
        color.setAlphaF(static_cast<float>(alpha));
        return color;
    }

    // Its pictures belong to nobody else, so they go with it
    QString pageName(const QString &person)
    {
        return u"shelf:"_s + person;
    }
}

Shelf::Shelf(const QString &person, QWidget *parent)
    : QWidget(parent)
    , m_person {person}
    , m_isOpen {isOpenSetting().get(true)}
{
    setObjectName(u"shelf"_s);
    setMouseTracking(true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAccessibleName(tr("Movies and Shows with %1").arg(person));
    m_scroll.onChange([this](double) { update(); });
    m_height.onChange([this](double) { setFixedHeight(qRound(m_height.now())); });
    m_height.set(1);
    setFixedHeight(1);

    auto *pictures = Pictures::instance();
    connect(pictures, &Pictures::worksKnown, this, [this](const QString &who, const QJsonArray &works)
    {
        if ((who == m_person) && !m_isKnown)
            take(works);
    });
    connect(pictures, &Pictures::pictureReady, this, [this](const QString &address)
    {
        if (std::ranges::any_of(asConst(m_works), [&address](const Work &work) { return work.poster == address; }))
            update();
    });
    pictures->askWorks(person);
}

Shelf::~Shelf()
{
    Pictures::instance()->forgetPages({pageName(m_person)});
}

QString Shelf::person() const
{
    return m_person;
}

QJsonArray Shelf::works() const
{
    return m_json;
}

void Shelf::take(const QJsonArray &works)
{
    m_isKnown = true;
    // the few without a poster at the end, so the row has no gaps
    for (const bool isWithPoster : {true, false})
    {
        for (const QJsonValue &one : works)
        {
            if (one[u"poster"].toString().isEmpty() != isWithPoster)
                m_json.append(one);
        }
    }
    QJsonArray posters;
    for (const QJsonValue &one : asConst(m_json))
    {
        Work work {.title = one[u"title"].toString(), .year = one[u"year"].toInt(), .isShow = (one[u"kind"].toString() == u"show"), .poster = one[u"poster"].toString()};
        const QString name = work.isShow ? (work.title + u" S01 2160p") : u"%1 %2 2160p"_s.arg(work.title, QString::number(work.year));
        using State = PlexLibrary::Match::State;
        const State state = PlexLibrary::instance()->lookup(name, parseRelease(name)).state;
        work.isOwned = (state == State::Yes) || (state == State::Worse);
        posters.append(QJsonObject {{u"small"_s, work.poster}, {u"big"_s, work.poster}});
        m_works.append(work);
    }
    Pictures::instance()->setPage(pageName(m_person), posters);
    updateSize();
    emit changed();
}

QSize Shelf::sizeHint() const
{
    return {400, (m_works.isEmpty() ? 1 : m_isOpen ? (HEAD + HIGH + WORDS + 14) : HEAD)};
}

void Shelf::updateSize()
{
    m_height.go(sizeHint().height(), 340);
    update();
}

QRectF Shelf::placeOf(const int index) const
{
    return {(EDGE + (index * (WIDE + GAP)) - m_scroll.now()), HEAD, WIDE, HIGH};
}

int Shelf::at(const QPoint &pos) const
{
    if (!m_isOpen)
        return -1;
    for (int i = 0; i < m_works.size(); ++i)
    {
        if (placeOf(i).adjusted(0, 0, 0, WORDS).contains(pos))
            return i;
    }
    return -1;
}

double Shelf::most() const
{
    return std::max(0.0, ((2.0 * EDGE) + (m_works.size() * (WIDE + GAP)) - GAP - width()));
}

void Shelf::page(const int direction)
{
    const double step = std::max(1.0, std::floor((width() - (2.0 * EDGE)) / (WIDE + GAP))) * (WIDE + GAP);
    m_scroll.go(std::clamp((m_scroll.goal() + (direction * step)), 0.0, most()), 460);
}

void Shelf::hover(const int index)
{
    if (index == m_hovered)
        return;
    const auto lift = [this](const int one, const double to)
    {
        if (one < 0)
            return;
        auto &value = m_lifts[one];
        if (!value)
        {
            value = std::make_unique<Motion::Value>();
            value->onChange([this](double) { update(); });
        }
        value->go(to, 260);
    };
    lift(m_hovered, 0);
    m_hovered = index;
    lift(m_hovered, 1);
}

void Shelf::paintEvent(QPaintEvent *)
{
    if (m_works.isEmpty())
        return;
    QPainter painter {this};
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    const QColor ink = palette().color(QPalette::WindowText);

    // ---- what it is, and a way to put it away
    painter.setFont(fontOf(13, QFont::DemiBold));
    painter.setPen(ink);
    const QString title = tr("Movies and Shows with %1").arg(m_person);
    painter.drawText(QRectF(EDGE, 0, (width() - (2 * EDGE)), HEAD), (Qt::AlignLeft | Qt::AlignVCenter), title);
    Symbols::paint(&painter, QRectF((EDGE + painter.fontMetrics().horizontalAdvance(title) + 8), 0, 14, HEAD), (m_isOpen ? u"chevron.down"_s : u"chevron.right"_s), 10, withAlpha(ink, 0.5), 700);
    if (height() <= HEAD)
        return;

    const qreal ratio = devicePixelRatioF();
    for (int i = 0; i < m_works.size(); ++i)
    {
        const Work &work = m_works[i];
        const QRectF place = placeOf(i);
        if ((place.right() < -20) || (place.left() > (width() + 20)))
            continue;
        const auto iter = m_lifts.find(i);
        const double lift = (iter == m_lifts.end()) ? 0 : iter->second->now();
        const QRectF art = place.adjusted((-3 * lift), (-3 * lift), (3 * lift), (3 * lift));
        QPainterPath shape;
        shape.addRoundedRect(art, 9, 9);
        painter.setPen(Qt::NoPen);
        for (int n = 1; n <= 7; ++n)
        {
            painter.setBrush(QColor(0, 0, 0, static_cast<int>(3 + (4 * lift))));
            painter.drawRoundedRect(art.adjusted(-n, (-n + 2 + (2 * lift)), n, (n + 2 + (2 * lift))), (9 + n), (9 + n));
        }
        painter.save();
        painter.setClipPath(shape);
        const QPixmap pixmap = Pictures::instance()->pixmap(work.poster, QSize((WIDE + 6), (HIGH + 9)), ratio, true);
        if (pixmap.isNull())
        {
            painter.fillPath(shape, withAlpha(ink, 0.07));
            Symbols::paint(&painter, art, (work.isShow ? u"tv"_s : u"film"_s), 24, withAlpha(ink, 0.28));
        }
        else
        {
            painter.drawPixmap(art, pixmap, QRectF(QPointF(0, 0), QSizeF(pixmap.size())));
        }
        painter.restore();
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(withAlpha(ink, 0.12), 1));
        painter.drawRoundedRect(art.adjusted(0.5, 0.5, -0.5, -0.5), 8.5, 8.5);
        if (work.isOwned)
        {
            const QRectF badge {(art.right() - 24), (art.bottom() - 24), 18, 18};
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(0, 0, 0, 120));
            painter.drawEllipse(badge);
            Symbols::paint(&painter, badge, u"checkmark"_s, 9.5, Qt::white, 700);
        }

        const QFont font = fontOf(11.5, QFont::Medium);
        painter.setFont(font);
        painter.setPen(ink);
        const QRectF words {place.x(), (place.bottom() + 6), WIDE, 15};
        painter.drawText(words, (Qt::AlignLeft | Qt::AlignVCenter), painter.fontMetrics().elidedText(work.title, Qt::ElideRight, WIDE));
        painter.setFont(fontOf(11));
        painter.setPen(withAlpha(ink, 0.55));
        painter.drawText(words.translated(0, 15), (Qt::AlignLeft | Qt::AlignVCenter), QString::number(work.year));
    }

    // ---- further to the left and to the right
    if (!m_isWarm)
        return;
    for (const int side : {-1, 1})
    {
        if ((side < 0) ? (m_scroll.goal() <= 0) : (m_scroll.goal() >= most()))
            continue;
        const QRectF button {((side < 0) ? 6.0 : (width() - 34.0)), (HEAD + (HIGH / 2.0) - 14), 28, 28};
        painter.setPen(QPen(withAlpha(ink, 0.12), 1));
        painter.setBrush(withAlpha(palette().color(QPalette::Window), 0.92));
        painter.drawEllipse(button);
        Symbols::paint(&painter, button, ((side < 0) ? u"chevron.left"_s : u"chevron.right"_s), 12, ink, 600);
    }
}

bool Shelf::event(QEvent *event)
{
    if (event->type() == QEvent::Enter)
    {
        m_isWarm = true;
        update();
    }
    else if (event->type() == QEvent::ToolTip)
    {
        const auto *help = static_cast<QHelpEvent *>(event);
        const int index = at(help->pos());
        QToolTip::showText(help->globalPos(), ((index < 0) ? QString() : m_works[index].isOwned ? tr("%1 (%2), in your library").arg(m_works[index].title, QString::number(m_works[index].year))
            : tr("%1 (%2)").arg(m_works[index].title, QString::number(m_works[index].year))), this);
        return true;
    }
    return QWidget::event(event);
}

void Shelf::leaveEvent(QEvent *event)
{
    m_isWarm = false;
    hover(-1);
    update();
    QWidget::leaveEvent(event);
}

void Shelf::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint pos = event->position().toPoint();
    hover(at(pos));
    setCursor(((m_hovered >= 0) || (pos.y() < HEAD)) ? Qt::PointingHandCursor : Qt::ArrowCursor);
    QWidget::mouseMoveEvent(event);
}

void Shelf::mousePressEvent(QMouseEvent *event)
{
    m_pressed = (event->button() == Qt::LeftButton) ? at(event->position().toPoint()) : -1;
}

void Shelf::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton)
        return;
    const QPoint pos = event->position().toPoint();
    if (pos.y() < HEAD)
    {
        m_isOpen = !m_isOpen;
        isOpenSetting() = m_isOpen;
        return updateSize();
    }
    if (m_isWarm && (pos.y() > (HEAD + 20)) && (pos.y() < (HEAD + HIGH - 20)))
    {
        if ((pos.x() < 36) && (m_scroll.goal() > 0))
            return page(-1);
        if ((pos.x() > (width() - 36)) && (m_scroll.goal() < most()))
            return page(1);
    }
    if (const int index = at(pos); (index >= 0) && (index == m_pressed))
        emit picked(m_works[index].title, m_works[index].year, m_works[index].isShow);
}

void Shelf::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_scroll.goal() > most())
        m_scroll.set(most());
}

void Shelf::wheelEvent(QWheelEvent *event)
{
    const QPoint delta = event->pixelDelta().isNull() ? (event->angleDelta() / 4) : event->pixelDelta();
    if (std::abs(delta.x()) <= std::abs(delta.y()))
        return event->ignore();
    m_scroll.set(std::clamp((m_scroll.now() - delta.x()), 0.0, most()));
    hover(at(event->position().toPoint()));
    event->accept();
}
