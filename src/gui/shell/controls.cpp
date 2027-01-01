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

#include "controls.h"

#include <algorithm>
#include <cmath>

#include <QAbstractItemView>
#include <QEnterEvent>
#include <QKeyEvent>
#include <QLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

#include "base/global.h"
#include "shellstyle.h"
#include "symbols.h"

namespace
{
    const int PILL_HEIGHT = 28;
}

// ---- Pill

Pill::Pill(const QString &text, const QString &symbol, QWidget *parent)
    : QAbstractButton(parent)
    , m_symbol {symbol}
{
    setText(text);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setFocusPolicy(Qt::TabFocus);
    setMouseTracking(true);
    m_warmth.onChange([this](double) { update(); });
    connect(this, &QAbstractButton::clicked, this, [this]
    {
        if (m_menu)
            m_menu->popup(mapToGlobal(QPoint(0, (height() + 5))));
    });
}

void Pill::setSymbol(const QString &symbol)
{
    m_symbol = symbol;
    updateGeometry();
    update();
}

Pill *Pill::insteadOf(QAbstractButton *button, const QString &text, const QString &symbol)
{
    auto *pill = new Pill(text, symbol, button->parentWidget());
    pill->setToolTip(button->toolTip());
    pill->setEnabled(button->isEnabled());
    if (QLayout *layout = button->parentWidget() ? button->parentWidget()->layout() : nullptr)
        delete layout->replaceWidget(button, pill, Qt::FindChildrenRecursively);
    button->hide();
    connect(pill, &QAbstractButton::clicked, button, [button] { button->click(); });
    return pill;
}

void Pill::setMenu(QMenu *menu)
{
    m_menu = menu;
    setArrow(menu);
}

void Pill::setArrow(const bool hasArrow)
{
    m_hasArrow = hasArrow;
    updateGeometry();
    update();
}

void Pill::setClosable(const bool isClosable)
{
    m_isClosable = isClosable;
    updateGeometry();
    update();
}

void Pill::setOn(const bool isOn)
{
    if (isOn == m_isOn)
        return;
    m_isOn = isOn;
    update();
}

void Pill::setProminent(const bool isProminent)
{
    m_isProminent = isProminent;
    update();
}

void Pill::setWordless(const bool isWordless)
{
    if (isWordless == m_isWordless)
        return;
    m_isWordless = isWordless;
    if (toolTip().isEmpty())
        setToolTip(text());
    updateGeometry();
    update();
}

QString Pill::words() const
{
    return (m_isWordless && !m_symbol.isEmpty()) ? QString() : text();
}

int Pill::wholeWidth() const
{
    const QFontMetrics metrics {Shell::font(13, (m_isProminent ? QFont::DemiBold : QFont::Medium))};
    return sizeHint().width() + (words().isEmpty() && !text().isEmpty() ? (12 + std::min(280, metrics.horizontalAdvance(text()))) : 0);
}

QSize Pill::sizeHint() const
{
    const QFontMetrics metrics {Shell::font(13, (m_isProminent ? QFont::DemiBold : QFont::Medium))};
    int width = 24;
    if (!m_symbol.isEmpty())
        width += words().isEmpty() ? 8 : 20;
    if (!words().isEmpty())
        width += std::min(280, metrics.horizontalAdvance(words()));
    if (m_isClosable)
        width += 16;
    else if (m_hasArrow)
        width += 13;
    return {width, PILL_HEIGHT};
}

QSize Pill::minimumSizeHint() const
{
    return sizeHint();
}

QRectF Pill::closeRect() const
{
    return {(width() - 25.0), 0, 22, static_cast<qreal>(height())};
}

void Pill::paintEvent(QPaintEvent *)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    const QPalette &palette = this->palette();
    const QColor accent = Shell::accent(palette);
    if (!isEnabled())
        painter.setOpacity(0.4);

    QColor ground;
    QColor ink = Shell::ink(palette);
    const double warmth = m_warmth.now();
    if (m_isProminent)
    {
        const QColor fill = Shell::accentFill(palette);
        ground = isDown() ? fill.darker(116) : fill.lighter(100 + static_cast<int>(7 * warmth));
        ink = Qt::white;
    }
    else if (m_isOn || isChecked())
    {
        ground = Shell::faded(accent, ((Shell::isDark(palette) ? 0.26 : 0.13) + (0.06 * warmth) + (isDown() ? 0.08 : 0)));
        ink = accent;
    }
    else
    {
        ground = Shell::faded(ink, ((Shell::isDark(palette) ? 0.10 : 0.06) + (0.05 * warmth) + (isDown() ? 0.07 : 0)));
    }
    const QRectF rect = QRectF(this->rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    painter.setPen(Qt::NoPen);
    painter.setBrush(ground);
    painter.drawRoundedRect(rect, (rect.height() / 2), (rect.height() / 2));
    if (hasFocus())
    {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(Shell::faded(accent, 0.6), 2.5));
        painter.drawRoundedRect(rect.adjusted(0.8, 0.8, -0.8, -0.8), (rect.height() / 2), (rect.height() / 2));
    }

    // in the middle when it's wider than it has to be
    const double extra = std::max(0.0, ((width() - sizeHint().width()) / 2.0));
    double left = 12 + extra;
    double right = width() - 12 - extra;
    if (!m_symbol.isEmpty())
    {
        Symbols::paint(&painter, (words().isEmpty() ? QRectF(rect) : QRectF((left - 1), 0, 16, height())), m_symbol, 12.5, ink, (m_isProminent ? 600 : 500));
        left += 20;
    }
    if (m_isClosable)
    {
        Symbols::paint(&painter, closeRect(), u"xmark"_s, 8.5, Shell::faded(ink, (m_isCloseHovered ? 1.0 : 0.55)), 700);
        right -= 14;
    }
    else if (m_hasArrow)
    {
        Symbols::paint(&painter, QRectF((width() - 24), 0, 14, height()), u"chevron.down"_s, 8.5, Shell::faded(ink, 0.6), 700);
        right -= 13;
    }
    painter.setFont(Shell::font(13, (m_isProminent ? QFont::DemiBold : QFont::Medium)));
    painter.setPen(ink);
    painter.drawText(QRectF(left, -0.5, (right - left + 2), height()), (Qt::AlignLeft | Qt::AlignVCenter)
        , painter.fontMetrics().elidedText(words(), Qt::ElideRight, static_cast<int>(right - left + 2)));
}

void Pill::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::EnabledChange)
        update();
    QAbstractButton::changeEvent(event);
}

void Pill::enterEvent(QEnterEvent *event)
{
    m_warmth.go(1, 160);
    QAbstractButton::enterEvent(event);
}

void Pill::leaveEvent(QEvent *event)
{
    m_warmth.go(0, 220);
    m_isCloseHovered = false;
    QAbstractButton::leaveEvent(event);
}

void Pill::mouseMoveEvent(QMouseEvent *event)
{
    const bool isClose = m_isClosable && closeRect().contains(event->position());
    if (isClose != m_isCloseHovered)
    {
        m_isCloseHovered = isClose;
        update();
    }
    QAbstractButton::mouseMoveEvent(event);
}

void Pill::mousePressEvent(QMouseEvent *event)
{
    m_isClosePressed = m_isClosable && (event->button() == Qt::LeftButton) && closeRect().contains(event->position());
    if (!m_isClosePressed)
        QAbstractButton::mousePressEvent(event);
}

void Pill::mouseReleaseEvent(QMouseEvent *event)
{
    if (std::exchange(m_isClosePressed, false))
    {
        if (closeRect().contains(event->position()))
            emit closeClicked();
        return;
    }
    QAbstractButton::mouseReleaseEvent(event);
}

// ---- TightRow

TightRow::TightRow(QWidget *page, QLayout *row)
    : QObject(page)
    , m_page {page}
    , m_row {row}
{
    page->installEventFilter(this);
}

bool TightRow::eventFilter(QObject *watched, QEvent *event)
{
    if ((watched == m_page) && ((event->type() == QEvent::Resize) || (event->type() == QEvent::Show)))
        look();
    return QObject::eventFilter(watched, event);
}

void TightRow::look()
{
    const QMargins margins = m_row->contentsMargins();
    int whole = margins.left() + margins.right();
    QList<Pill *> pills;
    for (int i = 0; i < m_row->count(); ++i)
    {
        const QLayoutItem *item = m_row->itemAt(i);
        QWidget *widget = item->widget();
        if (!widget || widget->isHidden())
            continue;
        auto *pill = qobject_cast<Pill *>(widget);
        whole += (pill ? pill->wholeWidth() : item->sizeHint().width()) + m_row->spacing();
        if (pill)
            pills.append(pill);
    }
    const bool isTight = whole > m_page->width();
    for (Pill *pill : asConst(pills))
        pill->setWordless(isTight);
}

// ---- SegmentedBar

SegmentedBar::SegmentedBar(const QStringList &names, QWidget *parent)
    : QWidget(parent)
    , m_names {names}
{
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    setFocusPolicy(Qt::TabFocus);
    setMouseTracking(true);
    for (Motion::Value *value : {&m_left, &m_width, &m_shown})
        value->onChange([this](double) { update(); });
}

int SegmentedBar::current() const
{
    return m_current;
}

void SegmentedBar::setCurrent(const int index)
{
    if (index == m_current)
        return;
    const bool wasShown = m_current >= 0;
    m_current = index;
    if (index >= 0)
    {
        const QRectF place = placeOf(index);
        if (wasShown && isVisible())
        {
            m_left.go(place.left(), 320);
            m_width.go(place.width(), 320);
        }
        else
        {
            m_left.set(place.left());
            m_width.set(place.width());
        }
    }
    m_shown.go(((index >= 0) ? 1 : 0), 180);
    update();
}

QSize SegmentedBar::sizeHint() const
{
    const QFontMetricsF metrics {Shell::font(12.5, QFont::Medium)};
    double whole = 4;
    for (const QString &name : m_names)
        whole += metrics.horizontalAdvance(name) + 26;
    return {static_cast<int>(std::ceil(whole)), 28};
}

QSize SegmentedBar::minimumSizeHint() const
{
    return {110, 28};
}

double SegmentedBar::room() const
{
    // all of them move closer together when there's less
    const QFontMetricsF metrics {Shell::font(12.5, QFont::Medium)};
    double words = 0;
    for (const QString &name : m_names)
        words += metrics.horizontalAdvance(name);
    return (width() > 40) ? std::min(26.0, ((width() - 4.0 - words) / m_names.size())) : 26.0;
}

bool SegmentedBar::isFolded() const
{
    return room() < 11;
}

QRectF SegmentedBar::foldedPlace() const
{
    const QFontMetricsF metrics {Shell::font(12.5, QFont::DemiBold)};
    const double wide = std::min<double>(width(), (metrics.horizontalAdvance(m_names.value(std::max(0, m_current))) + 42));
    return {((width() - wide) / 2), 0, wide, 28};
}

QRectF SegmentedBar::placeOf(const int index) const
{
    const QFontMetricsF metrics {Shell::font(12.5, QFont::Medium)};
    const double extra = room();
    double left = 2;
    for (int i = 0; i < index; ++i)
        left += metrics.horizontalAdvance(m_names[i]) + extra;
    return {left, 2, (metrics.horizontalAdvance(m_names.value(index)) + extra), 24};
}

QList<std::pair<QString, QRect>> SegmentedBar::places() const
{
    if (isFolded())
        return {{m_names.value(std::max(0, m_current)), foldedPlace().toRect()}};
    QList<std::pair<QString, QRect>> list;
    for (int i = 0; i < m_names.size(); ++i)
        list.append({m_names[i], placeOf(i).toRect()});
    return list;
}

int SegmentedBar::at(const QPointF &pos) const
{
    if (isFolded())
        return -1;
    for (int i = 0; i < m_names.size(); ++i)
    {
        if (placeOf(i).adjusted(0, -2, 0, 2).contains(pos))
            return i;
    }
    return -1;
}

void SegmentedBar::paintEvent(QPaintEvent *)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    const bool isDark = Shell::isDark(palette());
    if (isFolded())
    {
        const QRectF place = foldedPlace();
        painter.setPen(Qt::NoPen);
        painter.setBrush(Shell::faded(Shell::ink(palette()), (isDark ? 0.12 : 0.07)));
        painter.drawRoundedRect(place, 14, 14);
        if (hasFocus())
        {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(Shell::faded(Shell::accent(palette()), 0.6), 2.5));
            painter.drawRoundedRect(place.adjusted(1.2, 1.2, -1.2, -1.2), 13, 13);
        }
        painter.setFont(Shell::font(12.5, QFont::DemiBold));
        painter.setPen(Shell::ink(palette()));
        painter.drawText(place.adjusted(14, -0.5, -26, 0), (Qt::AlignLeft | Qt::AlignVCenter)
            , painter.fontMetrics().elidedText(m_names.value(std::max(0, m_current)), Qt::ElideRight, static_cast<int>(place.width() - 38)));
        Symbols::paint(&painter, QRectF((place.right() - 25), place.top(), 14, place.height()), u"chevron.up.chevron.down"_s, 9, Shell::faded(Shell::ink(palette()), 0.65), 700);
        return;
    }
    const QRectF track {0, 0, (placeOf(static_cast<int>(m_names.size()) - 1).right() + 2), 28};
    painter.setPen(Qt::NoPen);
    painter.setBrush(Shell::faded(Shell::ink(palette()), (isDark ? 0.09 : 0.06)));
    painter.drawRoundedRect(track, 14, 14);
    if (m_shown.now() > 0)
    {
        const QRectF knob {m_left.now(), 2, m_width.now(), 24};
        painter.setOpacity(m_shown.now());
        if (!isDark)
        {
            for (int i = 1; i <= 3; ++i)
            {
                painter.setBrush(QColor(0, 0, 0, 8));
                painter.drawRoundedRect(knob.adjusted(-0.5, (0.5 * i), 0.5, (0.6 * i)), 12, 12);
            }
        }
        painter.setBrush(isDark ? QColor(255, 255, 255, 44) : QColor(255, 255, 255));
        painter.drawRoundedRect(knob, 12, 12);
        painter.setOpacity(1);
    }
    for (int i = 0; i < m_names.size(); ++i)
    {
        const bool isOn = (i == m_current);
        const QRectF place = placeOf(i);
        painter.setFont(Shell::font(12.5, (isOn ? QFont::DemiBold : QFont::Medium)));
        painter.setPen(Shell::faded(Shell::ink(palette()), (isOn ? 1.0 : (i == m_hovered) ? 0.85 : 0.62)));
        painter.drawText(place.adjusted(4, -0.5, -4, 0), Qt::AlignCenter, painter.fontMetrics().elidedText(m_names[i], Qt::ElideRight, static_cast<int>(place.width() - 6)));
    }
    if (hasFocus())
    {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(Shell::faded(Shell::accent(palette()), 0.6), 2.5));
        painter.drawRoundedRect(track.adjusted(1.2, 1.2, -1.2, -1.2), 13, 13);
    }
}

void SegmentedBar::resizeEvent(QResizeEvent *event)
{
    if (m_current >= 0)
    {
        const QRectF place = placeOf(m_current);
        m_left.set(place.left());
        m_width.set(place.width());
    }
    QWidget::resizeEvent(event);
}

void SegmentedBar::showMenu()
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    for (int i = 0; i < m_names.size(); ++i)
    {
        QAction *action = menu->addAction(m_names[i], this, [this, i]
        {
            if (i != m_current)
                emit clicked(i);
        });
        action->setCheckable(true);
        action->setChecked(i == m_current);
    }
    menu->popup(mapToGlobal((foldedPlace().bottomLeft() + QPointF(0, 5)).toPoint()));
}

void SegmentedBar::mousePressEvent(QMouseEvent *event)
{
    if (isFolded())
    {
        if ((event->button() == Qt::LeftButton) && foldedPlace().contains(event->position()))
            showMenu();
        return;
    }
    if (const int index = at(event->position()); (event->button() == Qt::LeftButton) && (index >= 0))
        emit clicked(index);
}

void SegmentedBar::mouseMoveEvent(QMouseEvent *event)
{
    if (const int index = at(event->position()); index != m_hovered)
    {
        m_hovered = index;
        update();
    }
}

void SegmentedBar::leaveEvent(QEvent *event)
{
    m_hovered = -1;
    update();
    QWidget::leaveEvent(event);
}

void SegmentedBar::keyPressEvent(QKeyEvent *event)
{
    if (isFolded() && ((event->key() == Qt::Key_Space) || (event->key() == Qt::Key_Down)))
        return showMenu();
    const int step = (event->key() == Qt::Key_Left) ? -1 : (event->key() == Qt::Key_Right) ? 1 : 0;
    if (step == 0)
        return QWidget::keyPressEvent(event);
    if (const int index = m_current + step; (index >= 0) && (index < m_names.size()))
        emit clicked(index);
}

// ---- Popover

Popover::Popover(QWidget *parent)
    : QFrame(parent, (Qt::Popup | Qt::FramelessWindowHint))
    , m_layout {new QVBoxLayout(this)}
{
    setAttribute(Qt::WA_TranslucentBackground);
    m_layout->setContentsMargins(16, 14, 16, 14);
    m_layout->setSpacing(10);
    m_layout->setSizeConstraint(QLayout::SetFixedSize);
}

QVBoxLayout *Popover::content() const
{
    return m_layout;
}

void Popover::popUp(QWidget *anchor)
{
    adjustSize();
    const QRect screen = anchor->screen()->availableGeometry();
    QPoint corner = anchor->mapToGlobal(QPoint(0, (anchor->height() + 6)));
    if ((corner.y() + height()) > screen.bottom())
        corner.setY(anchor->mapToGlobal(QPoint(0, 0)).y() - height() - 6);
    corner.setX(std::clamp(corner.x(), (screen.left() + 8), std::max((screen.left() + 8), (screen.right() - width() - 8))));
    move(corner);
    show();
}

void Popover::hideEvent(QHideEvent *event)
{
    QFrame::hideEvent(event);
    emit closed();
}

void Popover::keyPressEvent(QKeyEvent *event)
{
    if ((event->key() == Qt::Key_Return) || (event->key() == Qt::Key_Enter))
        return static_cast<void>(close());
    QFrame::keyPressEvent(event);
}

void Popover::paintEvent(QPaintEvent *)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    const bool isDark = Shell::isDark(palette());
    painter.setBrush(isDark ? QColor(48, 48, 51) : QColor(252, 252, 253));
    painter.setPen(QPen(Shell::faded(Shell::ink(palette()), (isDark ? 0.16 : 0.10)), 1));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 14, 14);
}

// ---- Banner

Banner::Banner(QWidget *parent)
    : QFrame(parent)
{
    setContentsMargins(0, 0, 0, 0);
}

void Banner::paintEvent(QPaintEvent *)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Shell::fill(palette()));
    painter.drawRoundedRect(QRectF(rect()), 10, 10);
}

// ---- EmptyWords

EmptyWords::EmptyWords(QAbstractItemView *view, std::function<QString ()> words)
    : QWidget(view->viewport())
    , m_view {view}
    , m_words {std::move(words)}
{
    setAttribute(Qt::WA_TransparentForMouseEvents);
    view->viewport()->installEventFilter(this);
    const QAbstractItemModel *model = view->model();
    connect(model, &QAbstractItemModel::modelReset, this, &EmptyWords::look);
    connect(model, &QAbstractItemModel::rowsInserted, this, &EmptyWords::look);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &EmptyWords::look);
    look();
}

void EmptyWords::look()
{
    // on its way out it's only a plain object any more
    if (!qobject_cast<QAbstractItemView *>(static_cast<QObject *>(m_view)))
        return;
    const bool isEmpty = m_view->model()->rowCount(m_view->rootIndex()) == 0;
    setGeometry(m_view->viewport()->rect().adjusted(20, 0, -20, 0));
    setVisible(isEmpty);
    if (isEmpty)
        update();
}

void EmptyWords::paintEvent(QPaintEvent *)
{
    const QString words = m_words();
    if (accessibleName() != words)
        setAccessibleName(words);
    QPainter painter {this};
    painter.setFont(Shell::font(13));
    painter.setPen(Shell::faded(Shell::ink(m_view->palette()), 0.5));
    painter.drawText(rect(), (Qt::AlignCenter | Qt::TextWordWrap), words);
}

bool EmptyWords::eventFilter(QObject *watched, QEvent *event)
{
    if ((event->type() == QEvent::Resize) || (event->type() == QEvent::Show))
        look();
    return QWidget::eventFilter(watched, event);
}

// ---- EmptyState

EmptyState::EmptyState(const QString &symbol, const QString &title, const QString &text, QWidget *parent)
    : QWidget(parent)
    , m_symbol {symbol}
    , m_title {title}
    , m_text {text}
{
    setAccessibleName(title);
}

void EmptyState::setTexts(const QString &title, const QString &text)
{
    if ((title == m_title) && (text == m_text))
        return;
    m_title = title;
    m_text = text;
    setAccessibleName(title);
    update();
}

void EmptyState::setBusy(const bool isBusy)
{
    if (isBusy == (m_spin && m_spin->isActive()))
        return;
    if (!m_spin)
    {
        m_spin = new QTimer(this);
        m_spin->setInterval(90);
        connect(m_spin, &QTimer::timeout, this, [this]
        {
            ++m_turn;
            update();
        });
    }
    if (isBusy)
        m_spin->start();
    else
        m_spin->stop();
    update();
}

void EmptyState::addButton(QAbstractButton *button)
{
    m_button = button;
    button->setParent(this);
    resizeEvent(nullptr);
}

void EmptyState::paintEvent(QPaintEvent *)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    const double middle = height() / 2.0;
    const double top = middle - 96;
    const QRectF art {((width() / 2.0) - 44), top, 88, 78};
    if (m_spin && m_spin->isActive())
        Shell::paintWheel(&painter, art.center(), 17, Shell::ink(palette()), m_turn);
    else if (m_symbol.isEmpty())
        Shell::paintGlider(&painter, art);
    else
        Symbols::paint(&painter, art, m_symbol, 50, Shell::faint(palette()), 400);
    painter.setPen(Shell::ink(palette()));
    painter.setFont(Shell::font(20, QFont::DemiBold));
    painter.drawText(QRectF(20, (art.bottom() + 14), (width() - 40), 28), Qt::AlignCenter, painter.fontMetrics().elidedText(m_title, Qt::ElideRight, (width() - 40)));
    painter.setPen(Shell::quiet(palette()));
    painter.setFont(Shell::font(13));
    const double wide = std::min(420.0, (width() - 40.0));
    painter.drawText(QRectF(((width() - wide) / 2), (art.bottom() + 46), wide, 60), (Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap), m_text);
}

void EmptyState::resizeEvent(QResizeEvent *event)
{
    if (m_button)
    {
        m_button->adjustSize();
        m_button->move(((width() - m_button->width()) / 2), ((height() / 2) + 84));
    }
    if (event)
        QWidget::resizeEvent(event);
}

void Shell::paintWheel(QPainter *painter, const QPointF &middle, const double radius, const QColor &color, const int turn)
{
    painter->save();
    painter->translate(middle);
    for (int i = 0; i < 8; ++i)
    {
        painter->save();
        painter->rotate(45.0 * i);
        const int age = ((turn - i) % 8 + 8) % 8;
        painter->setPen(QPen(Shell::faded(color, (0.75 - (0.082 * age))), (radius * 0.3), Qt::SolidLine, Qt::RoundCap));
        painter->drawLine(QPointF(0, (-radius * 0.5)), QPointF(0, -radius));
        painter->restore();
    }
    painter->restore();
}

// ---- The glider

void Shell::paintGlider(QPainter *painter, const QRectF &rect)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->translate(rect.center());
    const double scale = std::min((rect.width() / 100), (rect.height() / 88));
    painter->scale(scale, scale);

    // a paper glider on its way up, seen from the side: the far wing, the body's fold, the near wing
    QPainterPath far;
    far.moveTo(46, -36);
    far.lineTo(-46, -4);
    far.lineTo(-16, 9);
    far.closeSubpath();
    QPainterPath fold;
    fold.moveTo(46, -36);
    fold.lineTo(-16, 9);
    fold.lineTo(-11, 36);
    fold.lineTo(2, 17);
    fold.closeSubpath();
    QPainterPath near;
    near.moveTo(46, -36);
    near.lineTo(2, 17);
    near.lineTo(27, 28);
    near.closeSubpath();

    QLinearGradient light {-40, 20, 46, -36};
    light.setColorAt(0, QColor(0x43, 0x76, 0xFA));
    light.setColorAt(1, QColor(0x80, 0xDC, 0xFE));
    QLinearGradient deep {-10, 36, 46, -36};
    deep.setColorAt(0, QColor(0x1B, 0x3F, 0xB4));
    deep.setColorAt(1, QColor(0x3D, 0x7C, 0xF0));
    painter->setPen(QPen(QBrush(light), 2.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(light);
    painter->drawPath(far);
    painter->drawPath(near);
    painter->setPen(QPen(QBrush(deep), 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter->setBrush(deep);
    painter->drawPath(fold);
    // where it came from
    painter->setBrush(Qt::NoBrush);
    for (const auto &[from, to, alpha] : {std::tuple(-46.0, -34.0, 0.5), std::tuple(-28.0, -20.0, 0.35)})
    {
        painter->setPen(QPen(QColor(0x43, 0x76, 0xFA, static_cast<int>(255 * alpha)), 3, Qt::SolidLine, Qt::RoundCap));
        painter->drawLine(QPointF(from, (20 - (from * 0.36) - 6)), QPointF(to, (20 - (to * 0.36) - 10)));
    }
    painter->restore();
}
