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

#include "viewbar.h"

#include <QAbstractButton>
#include <QAction>
#include <QActionGroup>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSlider>
#include <QToolTip>
#include <QTreeView>

#include "base/global.h"
#include "listviews.h"
#include "pictures.h"
#include "viewoptions.h"

namespace
{
    enum class Glyph
    {
        Icons,
        List,
        Gallery,
        Groups,
        Options,
        Small,
        Large
    };

    QColor faded(QColor color, const double alpha)
    {
        color.setAlphaF(static_cast<float>(alpha));
        return color;
    }

    // Drawn around its middle
    void paintGlyph(QPainter *painter, const QPointF &middle, const Glyph glyph, const QColor &color)
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->translate(middle);
        painter->setPen(QPen(color, 1.5, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);
        switch (glyph)
        {
        case Glyph::Icons:
            for (const QPointF &corner : {QPointF(-7, -7), QPointF(1.5, -7), QPointF(-7, 1.5), QPointF(1.5, 1.5)})
                painter->drawRoundedRect(QRectF(corner, QSizeF(5.5, 5.5)), 1.4, 1.4);
            break;
        case Glyph::List:
            for (const double y : {-5.0, 0.0, 5.0})
            {
                painter->drawLine(QPointF(-3.5, y), QPointF(8, y));
                painter->drawPoint(QPointF(-7.5, y));
            }
            break;
        case Glyph::Gallery:
            painter->drawRoundedRect(QRectF(-8.5, -7, 17, 9), 1.8, 1.8);
            for (const double x : {-7.5, -2.5, 2.5, 7.5})
                painter->drawLine(QPointF((x - 0.8), 6), QPointF((x + 0.8), 6));
            break;
        case Glyph::Groups:
            painter->drawLine(QPointF(-8, -7), QPointF(8, -7));
            painter->drawLine(QPointF(-8, 1), QPointF(8, 1));
            for (const double y : {-4.2, 3.8})
            {
                for (const double x : {-7.5, -1.6, 4.3})
                    painter->drawRoundedRect(QRectF(x, y, 3.2, 2.6), 0.6, 0.6);
            }
            break;
        case Glyph::Options:
            for (const auto &[y, x] : {std::pair(-4.5, 3.0), std::pair(0.0, -3.5), std::pair(4.5, 1.0)})
            {
                painter->drawLine(QPointF(-8, y), QPointF((x - 2.2), y));
                painter->drawLine(QPointF((x + 2.2), y), QPointF(8, y));
                painter->drawEllipse(QPointF(x, y), 1.9, 1.9);
            }
            break;
        case Glyph::Small:
        case Glyph::Large:
            {
                const double half = (glyph == Glyph::Small) ? 4.5 : 8;
                painter->drawRoundedRect(QRectF(-half, (-half * 0.72), (2 * half), (1.44 * half)), 1.8, 1.8);
                QPainterPath hill;
                hill.moveTo((-half * 0.72), (half * 0.42));
                hill.lineTo((-half * 0.2), (-half * 0.18));
                hill.lineTo((half * 0.15), (half * 0.18));
                hill.lineTo((half * 0.35), 0);
                hill.lineTo((half * 0.72), (half * 0.42));
                painter->setPen(QPen(color, ((glyph == Glyph::Small) ? 1.0 : 1.3), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                painter->drawPath(hill);
            }
            break;
        }
        painter->restore();
    }

    class GlyphLabel final : public QWidget
    {
    public:
        GlyphLabel(const Glyph glyph, QWidget *parent)
            : QWidget(parent)
            , m_glyph {glyph}
        {
            setFixedSize(20, 28);
        }

    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter painter {this};
            paintGlyph(&painter, QPointF((width() / 2.0), (height() / 2.0)), m_glyph, faded(palette().color(QPalette::WindowText), (isEnabled() ? 0.6 : 0.25)));
        }

    private:
        Glyph m_glyph;
    };

    const QList<std::pair<Look::Mode, Glyph>> MODES {{Look::Mode::Icons, Glyph::Icons}, {Look::Mode::List, Glyph::List}, {Look::Mode::Gallery, Glyph::Gallery}};

    QString nameOf(const Look::Mode mode)
    {
        return (mode == Look::Mode::Icons) ? ViewBar::tr("as Icons") : (mode == Look::Mode::Gallery) ? ViewBar::tr("as Gallery") : ViewBar::tr("as List");
    }
}

// The three of them side by side, the one that's on lit up
class ModeButtons final : public QWidget
{
public:
    explicit ModeButtons(ViewBar *bar)
        : QWidget(bar)
        , m_bar {bar}
    {
        setFixedSize(((WIDTH * static_cast<int>(MODES.size())) + 6), 30);
        setMouseTracking(true);
        setAccessibleName(ViewBar::tr("View"));
    }

    void setMode(const Look::Mode mode)
    {
        m_mode = mode;
        QWidget::update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter {this};
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor ink = palette().color(QPalette::WindowText);
        painter.setPen(Qt::NoPen);
        painter.setBrush(faded(ink, 0.07));
        painter.drawRoundedRect(rect(), (height() / 2.0), (height() / 2.0));
        for (int i = 0; i < MODES.size(); ++i)
        {
            const QRectF place = placeOf(i);
            const bool isOn = (MODES[i].first == m_mode);
            if (isOn || (i == m_hovered))
            {
                painter.setBrush(faded(ink, (isOn ? 0.17 : 0.07)));
                painter.drawRoundedRect(place, (place.height() / 2), (place.height() / 2));
            }
            paintGlyph(&painter, place.center(), MODES[i].second, faded(ink, (isOn ? 1.0 : 0.72)));
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        const int now = at(event->position());
        if (now != m_hovered)
        {
            m_hovered = now;
            QWidget::update();
        }
    }

    void leaveEvent(QEvent *) override
    {
        m_hovered = -1;
        QWidget::update();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        const int now = at(event->position());
        if ((event->button() == Qt::LeftButton) && (now >= 0) && m_bar->views())
            m_bar->views()->setMode(MODES[now].first);
    }

    bool event(QEvent *event) override
    {
        if (event->type() == QEvent::ToolTip)
        {
            const auto *help = static_cast<QHelpEvent *>(event);
            if (const int now = at(help->pos()); now >= 0)
                QToolTip::showText(help->globalPos(), ViewBar::tr("Show %1").arg(nameOf(MODES[now].first)), this, placeOf(now).toRect());
            return true;
        }
        return QWidget::event(event);
    }

private:
    static const int WIDTH = 40;

    QRectF placeOf(const int index) const { return {(3.0 + (index * WIDTH)), 3, WIDTH, (height() - 6.0)}; }
    int at(const QPointF &pos) const
    {
        const int index = static_cast<int>((pos.x() - 3) / WIDTH);
        return ((pos.x() >= 3) && (index < MODES.size())) ? index : -1;
    }

    ViewBar *m_bar = nullptr;
    Look::Mode m_mode = Look::Mode::List;
    int m_hovered = -1;
};

// One button in the same look, with a small arrow when a menu belongs to it
class ViewButton final : public QAbstractButton
{
public:
    ViewButton(const int glyph, const bool hasArrow, QWidget *parent)
        : QAbstractButton(parent)
        , m_glyph {static_cast<Glyph>(glyph)}
        , m_hasArrow {hasArrow}
    {
        setFixedSize((hasArrow ? 54 : 38), 30);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter {this};
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor ink = palette().color(QPalette::WindowText);
        painter.setPen(Qt::NoPen);
        painter.setBrush(faded(ink, ((isDown() || isChecked()) ? 0.2 : underMouse() ? 0.13 : 0.07)));
        painter.drawRoundedRect(rect(), (height() / 2.0), (height() / 2.0));
        const QColor color = faded(ink, (isEnabled() ? 0.85 : 0.3));
        paintGlyph(&painter, QPointF((m_hasArrow ? 21.0 : (width() / 2.0)), (height() / 2.0)), m_glyph, color);
        if (m_hasArrow)
        {
            painter.setPen(QPen(color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            painter.setBrush(Qt::NoBrush);
            const double y = height() / 2.0;
            painter.drawPolyline(QPolygonF {{37, (y - 1.8)}, {40.5, (y + 1.8)}, {44, (y - 1.8)}});
        }
    }

private:
    Glyph m_glyph;
    bool m_hasArrow = false;
};

ViewBar::ViewBar(QWidget *parent)
    : QWidget(parent)
    , m_modes {new ModeButtons(this)}
    , m_groups {new ViewButton(static_cast<int>(Glyph::Groups), true, this)}
    , m_small {new GlyphLabel(Glyph::Small, this)}
    , m_size {new QSlider(Qt::Horizontal, this)}
    , m_large {new GlyphLabel(Glyph::Large, this)}
    , m_more {new ViewButton(static_cast<int>(Glyph::Options), false, this)}
{
    setObjectName(u"viewBar"_s);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_groups->setToolTip(tr("Group and sort"));
    m_more->setToolTip(tr("View options"));
    m_size->setToolTip(tr("Size of the pictures. Two fingers on the trackpad do it, too"));
    m_size->setAccessibleName(tr("Size of the pictures"));
    m_size->setRange(0, 1000);
    m_size->setFixedWidth(104);
    m_size->setFocusPolicy(Qt::NoFocus);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(6, 0, 10, 0);
    layout->setSpacing(4);
    layout->addWidget(m_modes);
    layout->addSpacing(4);
    layout->addWidget(m_groups);
    layout->addSpacing(6);
    layout->addWidget(m_small);
    layout->addWidget(m_size);
    layout->addWidget(m_large);
    layout->addSpacing(4);
    layout->addWidget(m_more);

    connect(m_size, &QSlider::valueChanged, this, [this](const int value)
    {
        if (!m_views)
            return;
        const auto [least, most] = Look::range(m_views->look()->mode());
        m_views->look()->setSize(least + qRound((most - least) * (value / 1000.0)));
    });
    connect(m_groups, &QAbstractButton::clicked, this, [this]
    {
        if (!m_views)
            return;
        auto *menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        QMenu *groups = menu->addMenu(tr("Group By"));
        fillGroupMenu(groups, m_views);
        groups->setEnabled(m_views->mode() == Look::Mode::Icons);
        fillSortMenu(menu->addMenu(tr("Sort By")), m_views);
        menu->popup(m_groups->mapToGlobal(QPoint(0, (m_groups->height() + 4))));
    });
    connect(m_more, &QAbstractButton::clicked, this, &ViewBar::showOptions);

    // the same for the menu, with the Finder's keys
    auto *modes = new QActionGroup(this);
    for (const auto &[mode, glyph] : MODES)
    {
        auto *action = new QAction(nameOf(mode), modes);
        action->setCheckable(true);
        action->setData(static_cast<int>(mode));
        if (mode == Look::Mode::Gallery)
            action->setShortcuts({QKeySequence(Qt::CTRL | Qt::Key_4), QKeySequence(Qt::CTRL | Qt::Key_3)});
        else
            action->setShortcut(Qt::CTRL | ((mode == Look::Mode::Icons) ? Qt::Key_1 : Qt::Key_2));
        connect(action, &QAction::triggered, this, [this, mode]
        {
            if (m_views)
                m_views->setMode(mode);
        });
        m_modeActions.append(action);
    }
    m_groupMenu = new QMenu(tr("Group By"), this);
    connect(m_groupMenu, &QMenu::aboutToShow, this, [this] { fillGroupMenu(m_groupMenu, m_views); });
    m_sortMenu = new QMenu(tr("Sort By"), this);
    connect(m_sortMenu, &QMenu::aboutToShow, this, [this] { fillSortMenu(m_sortMenu, m_views); });
    m_optionsAction = new QAction(tr("Show View Options"), this);
    m_optionsAction->setShortcut(Qt::CTRL | Qt::Key_J);
    connect(m_optionsAction, &QAction::triggered, this, &ViewBar::showOptions);

    update();
}

ListViews *ViewBar::views() const
{
    return m_views;
}

QList<QAction *> ViewBar::menuActions() const
{
    return m_modeActions + QList<QAction *> {m_groupMenu->menuAction(), m_sortMenu->menuAction(), m_optionsAction};
}

QMenu *ViewBar::arrangeMenu(QWidget *parent)
{
    auto *menu = new QMenu(parent);
    QMenu *groups = menu->addMenu(tr("Group By"));
    QMenu *order = menu->addMenu(tr("Sort By"));
    menu->addSeparator();
    menu->addAction(m_optionsAction);
    const auto fill = [this, groups, order]
    {
        fillGroupMenu(groups, m_views);
        fillSortMenu(order, m_views);
        groups->menuAction()->setEnabled(m_views && (m_views->mode() == Look::Mode::Icons));
        order->menuAction()->setEnabled(!m_views.isNull());
    };
    connect(menu, &QMenu::aboutToShow, this, fill);
    fill();
    return menu;
}

void ViewBar::setViews(ListViews *views)
{
    if (views == m_views)
        return;
    if (m_views)
    {
        disconnect(m_views, nullptr, this, nullptr);
        disconnect(m_views->look(), nullptr, this, nullptr);
    }
    m_views = views;
    if (views)
    {
        connect(views, &QObject::destroyed, this, &ViewBar::update, Qt::QueuedConnection);
        connect(views, &ListViews::shown, this, &ViewBar::update);
        connect(views->look(), &Look::changed, this, &ViewBar::update);
        connect(views->look(), &Look::modeChanged, this, &ViewBar::update);
        connect(Pictures::instance(), &Pictures::switched, this, &ViewBar::update, Qt::UniqueConnection);
    }
    if (m_options)
        m_options->setViews(views);
    update();
}

void ViewBar::update()
{
    const bool isThere = !m_views.isNull();
    const Look::Mode mode = isThere ? m_views->mode() : Look::Mode::List;
    m_modes->setMode(mode);
    m_groups->setEnabled(isThere);
    m_more->setEnabled(isThere);
    const bool hasPictures = isThere && Pictures::instance()->isEnabled();
    for (QWidget *widget : {m_small, static_cast<QWidget *>(m_size), m_large})
        widget->setEnabled(hasPictures);
    if (isThere)
    {
        const auto [least, most] = Look::range(m_views->look()->mode());
        const int value = qRound(1000.0 * (m_views->look()->size() - least) / (most - least));
        // while it's being dragged, it knows better
        if (!m_size->isSliderDown())
        {
            const QSignalBlocker blocker {m_size};
            m_size->setValue(value);
        }
    }
    for (QAction *action : asConst(m_modeActions))
    {
        action->setEnabled(isThere);
        action->setChecked(isThere && (action->data().toInt() == static_cast<int>(mode)));
    }
    m_groupMenu->menuAction()->setEnabled(isThere && (mode == Look::Mode::Icons));
    m_sortMenu->menuAction()->setEnabled(isThere);
    m_optionsAction->setEnabled(isThere);
    emit updated();
}

double ViewBar::sizePart() const
{
    return m_size->value() / 1000.0;
}

void ViewBar::setSizePart(const double part)
{
    m_size->setValue(qRound(part * 1000));
}

bool ViewBar::hasSize() const
{
    return m_size->isEnabled();
}

void ViewBar::showOptions()
{
    if (!m_views)
        return;
    if (!m_options)
    {
        m_options = new ViewOptions(window());
        m_options->setViews(m_views);
        // under its button the first time
        m_options->adjustSize();
        const QPoint corner = isVisible() ? m_more->mapToGlobal(QPoint((m_more->width() - m_options->width()), (m_more->height() + 8)))
            : window()->mapToGlobal(QPoint((window()->width() - m_options->width() - 20), 64));
        m_options->move(corner);
    }
    else if (m_options->isVisible())
    {
        m_options->hide();
        return;
    }
    m_options->setViews(m_views);
    m_options->show();
    m_options->raise();
}

void ViewBar::fillGroupMenu(QMenu *menu, ListViews *views)
{
    menu->clear();
    if (!views)
        return;
    auto *group = new QActionGroup(menu);
    const auto add = [menu, views, group](const QString &name, const QString &id)
    {
        QAction *action = menu->addAction(name);
        action->setCheckable(true);
        action->setActionGroup(group);
        action->setChecked(views->look()->group() == id);
        connect(action, &QAction::triggered, views, [views, id] { views->look()->setGroup(id); });
    };
    add(tr("None"), {});
    menu->addSeparator();
    for (const ListViews::Grouping &grouping : asConst(views->groupings()))
        add(grouping.name, grouping.id);
}

void ViewBar::fillSortMenu(QMenu *menu, ListViews *views)
{
    menu->clear();
    if (!views)
        return;
    QTreeView *list = views->list();
    const int now = list->header()->sortIndicatorSection();
    const Qt::SortOrder order = list->header()->sortIndicatorOrder();
    auto *columns = new QActionGroup(menu);
    for (const int column : asConst(views->sortColumns()))
    {
        QAction *action = menu->addAction(list->model()->headerData(column, Qt::Horizontal).toString());
        action->setCheckable(true);
        action->setActionGroup(columns);
        action->setChecked(column == now);
        connect(action, &QAction::triggered, list, [list, column, order] { list->sortByColumn(column, order); });
    }
    menu->addSeparator();
    auto *orders = new QActionGroup(menu);
    for (const auto &[name, wanted] : {std::pair(tr("Ascending"), Qt::AscendingOrder), std::pair(tr("Descending"), Qt::DescendingOrder)})
    {
        QAction *action = menu->addAction(name);
        action->setCheckable(true);
        action->setActionGroup(orders);
        action->setChecked(order == wanted);
        connect(action, &QAction::triggered, list, [list, now, wanted = wanted] { list->sortByColumn(std::max(0, now), wanted); });
    }
}
