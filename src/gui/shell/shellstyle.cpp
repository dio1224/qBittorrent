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

#include "shellstyle.h"

#include <algorithm>

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFontDatabase>
#include <QGroupBox>
#include <QHeaderView>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QStyleFactory>
#include <QStyleOption>
#include <QTabBar>
#include <QTabWidget>
#include <QTextEdit>
#include <QToolButton>
#include <QTreeView>

#include "base/global.h"
#include "symbols.h"
#include "wording.h"

#ifdef Q_OS_MACOS
#include "gui/macutilities.h"
#endif

QColor Shell::faded(QColor color, const double alpha)
{
    color.setAlphaF(static_cast<float>(alpha));
    return color;
}

bool Shell::isDark(const QPalette &palette)
{
    return palette.color(QPalette::Window).lightness() < 128;
}

void Shell::paintPanel(QPainter *painter, const QRectF &rect, const QPalette &palette)
{
    const bool isNight = isDark(palette);
    const QRectF paper = rect.adjusted(0.5, 0.5, -0.5, -0.5);
    painter->setPen(Qt::NoPen);
    for (int i = 6; i >= 1; --i)
    {
        painter->setBrush(QColor(0, 0, 0, (isNight ? 12 : 4)));
        painter->drawRoundedRect(paper.adjusted((-0.6 * i), ((-0.4 * i) + 1), (0.6 * i), ((0.7 * i) + 1)), (18 + (0.6 * i)), (18 + (0.6 * i)));
    }
    painter->setBrush(sidebar(palette));
    painter->setPen(QPen((isNight ? QColor(255, 255, 255, 24) : QColor(0, 0, 0, 18)), 1));
    painter->drawRoundedRect(paper, 18, 18);
}

QColor Shell::ink(const QPalette &palette)
{
    return palette.color(QPalette::Active, QPalette::WindowText);
}

QColor Shell::quiet(const QPalette &palette)
{
    return faded(ink(palette), (isDark(palette) ? 0.58 : 0.54));
}

QColor Shell::faint(const QPalette &palette)
{
    return faded(ink(palette), (isDark(palette) ? 0.34 : 0.32));
}

QColor Shell::line(const QPalette &palette)
{
    return faded(ink(palette), (isDark(palette) ? 0.11 : 0.09));
}

QColor Shell::fill(const QPalette &palette)
{
    return faded(ink(palette), (isDark(palette) ? 0.09 : 0.055));
}

QColor Shell::accent(const QPalette &palette)
{
    return isDark(palette) ? QColor(0x7F, 0xA6, 0xFF) : QColor(0x24, 0x53, 0xD4);
}

QColor Shell::accentFill(const QPalette &palette)
{
    return isDark(palette) ? QColor(0x2F, 0x62, 0xE8) : QColor(0x24, 0x53, 0xD4);
}

QColor Shell::sidebar(const QPalette &palette)
{
    return isDark(palette) ? QColor(43, 43, 46) : QColor(247, 247, 249);
}

QColor Shell::box(const QPalette &palette)
{
    return isDark(palette) ? QColor(255, 255, 255, 11) : QColor(0, 0, 0, 7);
}

QColor Shell::content(const QPalette &palette)
{
    return isDark(palette) ? QColor(28, 28, 30) : QColor(255, 255, 255);
}

QFont Shell::font(const double points, const int weight)
{
    QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    font.setPointSizeF(points);
    font.setWeight(static_cast<QFont::Weight>(weight));
    return font;
}

QFont Shell::figures(QFont font)
{
    font.setFeature("tnum", 1);
    return font;
}

using namespace Shell;

namespace
{
    bool isActive(const QStyleOption *option)
    {
        return option->state.testFlag(QStyle::State_Active);
    }

    // Corners that are only round where nothing follows
    QPainterPath shapeOf(const QRectF &rect, const double radius, const bool topLeft, const bool topRight, const bool bottomRight, const bool bottomLeft)
    {
        const double r = std::min({radius, (rect.width() / 2), (rect.height() / 2)});
        const auto of = [r](const bool isRound) { return isRound ? r : 0.0; };
        QPainterPath path;
        path.moveTo((rect.left() + of(topLeft)), rect.top());
        path.lineTo((rect.right() - of(topRight)), rect.top());
        if (topRight)
            path.arcTo(QRectF((rect.right() - (2 * r)), rect.top(), (2 * r), (2 * r)), 90, -90);
        path.lineTo(rect.right(), (rect.bottom() - of(bottomRight)));
        if (bottomRight)
            path.arcTo(QRectF((rect.right() - (2 * r)), (rect.bottom() - (2 * r)), (2 * r), (2 * r)), 0, -90);
        path.lineTo((rect.left() + of(bottomLeft)), rect.bottom());
        if (bottomLeft)
            path.arcTo(QRectF(rect.left(), (rect.bottom() - (2 * r)), (2 * r), (2 * r)), 270, -90);
        path.lineTo(rect.left(), (rect.top() + of(topLeft)));
        if (topLeft)
            path.arcTo(QRectF(rect.left(), rect.top(), (2 * r), (2 * r)), 180, -90);
        path.closeSubpath();
        return path;
    }

    // A list on a page of the window has the page to itself, one in a dialog stands in a box
    bool isInPage(const QWidget *widget)
    {
        for (const QWidget *w = widget; w; w = w->parentWidget())
        {
            if (w->isWindow())
                return !qobject_cast<const QDialog *>(w);
        }
        return true;
    }

    const int INSET = 6;

    bool isInBox(const QWidget *widget)
    {
        for (const QWidget *w = widget ? widget->parentWidget() : nullptr; w && !w->isWindow(); w = w->parentWidget())
        {
            if (qobject_cast<const QGroupBox *>(w))
                return true;
        }
        return false;
    }

    // Text and lists in a dialog lie in a frame with round corners, so what's in them keeps away from the edge
    bool isFramed(const QWidget *widget)
    {
        const auto *area = qobject_cast<const QAbstractScrollArea *>(widget);
        return area && !qobject_cast<const QScrollArea *>(area) && (area->frameShape() == QFrame::StyledPanel) && (!isInPage(area) || area->property("framed").toBool());
    }

    // A check box that is a switch, with its words elsewhere
    const int SWITCH_WIDTH = 38;
    const int SWITCH_HEIGHT = 20;

    bool isSwitch(const QWidget *widget)
    {
        return widget && widget->property("asSwitch").toBool();
    }

    // A group whose title and frame are drawn by the form it's in
    bool isForm(const QWidget *widget)
    {
        return widget && widget->property("asForm").toBool();
    }

    void drawSwitch(const QStyleOption &option, QPainter *painter, const QWidget *widget)
    {
        const QVariant glide = widget->property("switchPlace");
        const double place = glide.isValid() ? glide.toDouble() : (option.state.testFlag(QStyle::State_On) ? 1.0 : 0.0);
        const bool isNight = isDark(option.palette);
        const QRectF rect {option.rect};
        const QRectF track {(rect.right() - SWITCH_WIDTH - 0.5), (rect.center().y() - (SWITCH_HEIGHT / 2.0)), SWITCH_WIDTH, SWITCH_HEIGHT};
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        if (!option.state.testFlag(QStyle::State_Enabled))
            painter->setOpacity(0.42);
        painter->setPen(Qt::NoPen);
        painter->setBrush(faded(ink(option.palette), (isNight ? 0.21 : 0.13)));
        painter->drawRoundedRect(track, (SWITCH_HEIGHT / 2.0), (SWITCH_HEIGHT / 2.0));
        if (place > 0)
        {
            painter->setBrush(faded(accentFill(option.palette), place));
            painter->drawRoundedRect(track, (SWITCH_HEIGHT / 2.0), (SWITCH_HEIGHT / 2.0));
        }
        // wider while it's held
        const double high = SWITCH_HEIGHT - 4;
        const double wide = option.state.testFlag(QStyle::State_Sunken) ? 26 : 23;
        const QRectF knob {(track.left() + 2 + (place * (SWITCH_WIDTH - 4 - wide))), (track.top() + 2), wide, high};
        for (int i = 1; i <= 3; ++i)
        {
            painter->setBrush(QColor(0, 0, 0, 11));
            painter->drawRoundedRect(knob.adjusted((-0.3 * i), (0.2 * i), (0.3 * i), (0.5 * i)), ((high / 2) + (0.3 * i)), ((high / 2) + (0.3 * i)));
        }
        painter->setBrush(Qt::white);
        painter->drawRoundedRect(knob, (high / 2), (high / 2));
        if (option.state.testFlag(QStyle::State_HasFocus) && option.state.testFlag(QStyle::State_Active))
        {
            painter->setBrush(Qt::NoBrush);
            painter->setPen(QPen(faded(accent(option.palette), 0.65), 2.5));
            painter->drawRoundedRect(track.adjusted(-1, -1, 1, 1), ((SWITCH_HEIGHT / 2.0) + 1), ((SWITCH_HEIGHT / 2.0) + 1));
        }
        painter->restore();
    }

    // Scroll bars that come and go fade away by hiding themselves. When macOS then learns of a mouse, they're there all the time, and Qt forgets about the ones that are hidden
    class BarKeeper final : public QObject
    {
    public:
        explicit BarKeeper(QScrollBar *bar)
            : QObject(bar)
            , m_bar {bar}
        {
            setObjectName(NAME);
            bar->installEventFilter(this);
        }

        static void keep(QScrollBar *bar)
        {
            if (!bar->findChild<QObject *>(NAME, Qt::FindDirectChildrenOnly))
                new BarKeeper(bar);
        }

    private:
        inline static const QString NAME = u"barkeeper"_s;

        bool eventFilter(QObject *watched, QEvent *event) override
        {
            if ((watched == m_bar) && ((event->type() == QEvent::HideToParent) || (event->type() == QEvent::StyleChange)))
                QMetaObject::invokeMethod(this, [this] { showAgain(); }, Qt::QueuedConnection);
            return QObject::eventFilter(watched, event);
        }

        void showAgain()
        {
            if (m_bar->isHidden() && !m_bar->style()->styleHint(QStyle::SH_ScrollBar_Transient, nullptr, m_bar))
                m_bar->show();
        }

        QScrollBar *m_bar = nullptr;
    };
}

ShellStyle::ShellStyle()
    : QProxyStyle(QStyleFactory::create(u"macos"_s))
{
    setObjectName(u"shell"_s);
}

void ShellStyle::install()
{
    QApplication::setStyle(new ShellStyle);
}

void ShellStyle::polish(QPalette &palette)
{
    QProxyStyle::polish(palette);
    palette.setColor(QPalette::Active, QPalette::Highlight, accentFill(palette));
    palette.setColor(QPalette::Active, QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::All, QPalette::Accent, accentFill(palette));
    palette.setColor(QPalette::All, QPalette::Link, accent(palette));
    palette.setColor(QPalette::All, QPalette::Base, content(palette));
    palette.setColor(QPalette::All, QPalette::AlternateBase, isDark(palette) ? QColor(33, 33, 36) : QColor(248, 248, 250));
}

QPalette ShellStyle::standardPalette() const
{
    QPalette palette = QProxyStyle::standardPalette();
    const_cast<ShellStyle *>(this)->polish(palette);
    return palette;
}

void ShellStyle::polish(QWidget *widget)
{
    QProxyStyle::polish(widget);
    // the ring is drawn as a part of the field
    if (qobject_cast<QLineEdit *>(widget) || qobject_cast<QAbstractSpinBox *>(widget) || qobject_cast<QTextEdit *>(widget) || qobject_cast<QPlainTextEdit *>(widget) || qobject_cast<QAbstractItemView *>(widget))
        widget->setAttribute(Qt::WA_MacShowFocusRect, false);
    if (qobject_cast<QToolButton *>(widget) || qobject_cast<QTabBar *>(widget) || qobject_cast<QScrollBar *>(widget) || qobject_cast<QSplitterHandle *>(widget))
        widget->setAttribute(Qt::WA_Hover);
    if (auto *view = qobject_cast<QAbstractItemView *>(widget); view && isInPage(view) && !view->property("framed").toBool())
        view->setFrameShape(QFrame::NoFrame);
    if (isFramed(widget))
    {
        // the frame has the background already, up into its corners
        QWidget *inside = static_cast<QAbstractScrollArea *>(widget)->viewport();
        inside->setAutoFillBackground(false);
        QPalette palette = inside->palette();
        palette.setColor(QPalette::Base, Qt::transparent);
        inside->setPalette(palette);
    }
    // the page of a dialog is the dialog itself
    if (auto *page = qobject_cast<QScrollArea *>(widget); page && !page->property("framed").toBool())
    {
        page->setFrameShape(QFrame::NoFrame);
        page->viewport()->setAutoFillBackground(false);
        if (page->widget())
            page->widget()->setAutoFillBackground(false);
    }
    if (isSwitch(widget))
        widget->setAttribute(Qt::WA_MacShowFocusRect, false);
    if (auto *buttons = qobject_cast<QDialogButtonBox *>(widget))
        buttons->setCenterButtons(false);
    if (auto *bar = qobject_cast<QScrollBar *>(widget))
        BarKeeper::keep(bar);
}

void ShellStyle::unpolish(QWidget *widget)
{
    QProxyStyle::unpolish(widget);
}

int ShellStyle::pixelMetric(const PixelMetric metric, const QStyleOption *option, const QWidget *widget) const
{
    switch (metric)
    {
    case PM_SplitterWidth:
        return 1;
    case PM_DefaultFrameWidth:
        if (isFramed(widget))
            return 5;
        break;
    case PM_ScrollBarExtent:
        if (!styleHint(SH_ScrollBar_Transient, option, widget))
            return 12;
        break;
    case PM_TabBarTabHSpace:
        return 28;
    case PM_TabBarTabOverlap:
    case PM_TabBarBaseOverlap:
        return 0;
    case PM_HeaderMargin:
        return 8;
    case PM_FocusFrameVMargin:
    case PM_FocusFrameHMargin:
        break;
    default:
        break;
    }
    return QProxyStyle::pixelMetric(metric, option, widget);
}

int ShellStyle::styleHint(const StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *returned) const
{
    switch (hint)
    {
    case SH_ItemView_ShowDecorationSelected:
        return 1;
    case SH_TabBar_Alignment:
        return Qt::AlignCenter;
    default:
        return QProxyStyle::styleHint(hint, option, widget, returned);
    }
}

QSize ShellStyle::sizeFromContents(const ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget) const
{
    if ((type == CT_CheckBox) && isSwitch(widget))
        return {(SWITCH_WIDTH + 2), (SWITCH_HEIGHT + 4)};
    if ((type == CT_GroupBox) && isForm(widget))
        return {};
    QSize result = QProxyStyle::sizeFromContents(type, option, size, widget);
    switch (type)
    {
    case CT_HeaderSection:
        result.setHeight(28);
        break;
    case CT_TabBarTab:
        result.setHeight(28);
        break;
    case CT_ItemViewItem:
        // a comfortable row, unless somebody drew it with a height of its own
        result.setHeight(std::max(result.height(), 24));
        break;
    case CT_LineEdit:
        result.setHeight(std::max(result.height(), 26));
        break;
    case CT_SpinBox:
        result.setWidth(result.width() + 10);
        break;
    default:
        break;
    }
    return result;
}

QRect ShellStyle::subElementRect(const SubElement element, const QStyleOption *option, const QWidget *widget) const
{
    switch (element)
    {
    case SE_LineEditContents:
        if (widget && qobject_cast<const QAbstractSpinBox *>(widget->parentWidget()))
            return option->rect.adjusted(4, 1, -2, -1);
        return option->rect.adjusted(((widget && widget->property("capsule").toBool()) ? 10 : 6), 1, -6, -1);
    case SE_HeaderLabel:
        {
            // the first one stands where the rows begin
            const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option);
            const bool isFirst = header && ((header->position == QStyleOptionHeader::Beginning) || (header->position == QStyleOptionHeader::OnlyOneSection));
            return option->rect.adjusted((isFirst ? 14 : 8), 0, -8, 0);
        }
    case SE_CheckBoxIndicator:
    case SE_CheckBoxClickRect:
    case SE_CheckBoxFocusRect:
        if (isSwitch(widget))
            return {(option->rect.right() - SWITCH_WIDTH - 3), option->rect.top(), (SWITCH_WIDTH + 4), option->rect.height()};
        break;
    case SE_CheckBoxLayoutItem:
        if (isSwitch(widget))
            return option->rect;
        break;
    case SE_ComboBoxLayoutItem:
        // one that can be typed in is drawn as a field, which has no room around it
        if (const auto *combo = qobject_cast<const QComboBox *>(widget); combo && combo->isEditable())
            return option->rect;
        break;
    case SE_GroupBoxLayoutItem:
        if (isForm(widget))
            return option->rect;
        break;
    case SE_HeaderArrow:
        return {(option->rect.right() - 19), option->rect.top(), 12, option->rect.height()};
    case SE_TabWidgetTabPane:
    case SE_TabWidgetTabContents:
        if (const auto *tabs = qstyleoption_cast<const QStyleOptionTabWidgetFrame *>(option))
        {
            // the page right under its tabs, without a frame around it
            const int high = tabs->tabBarSize.isEmpty() ? 0 : (tabs->tabBarSize.height() + 10);
            return option->rect.adjusted(0, high, 0, 0);
        }
        break;
    default:
        break;
    }
    return QProxyStyle::subElementRect(element, option, widget);
}

QRect ShellStyle::subControlRect(const ComplexControl control, const QStyleOptionComplex *option, const SubControl part, const QWidget *widget) const
{
    if (control == CC_ComboBox)
    {
        if (const auto *combo = qstyleoption_cast<const QStyleOptionComboBox *>(option); combo && combo->editable)
        {
            switch (part)
            {
            case SC_ComboBoxFrame:
                return combo->rect;
            case SC_ComboBoxEditField:
                return combo->rect.adjusted(4, 2, -26, -2);
            case SC_ComboBoxArrow:
                return {(combo->rect.right() - 25), combo->rect.top(), 26, combo->rect.height()};
            default:
                break;
            }
        }
    }
    if (control == CC_GroupBox)
    {
        if (isForm(widget))
            return ((part == SC_GroupBoxFrame) || (part == SC_GroupBoxContents)) ? option->rect : QRect();
        if (const auto *box = qstyleoption_cast<const QStyleOptionGroupBox *>(option))
        {
            const bool hasTitle = !box->text.isEmpty() || box->subControls.testFlag(SC_GroupBoxCheckBox);
            const bool isIn = isInBox(widget);
            const int top = hasTitle ? (isIn ? 22 : 24) : 0;
            const QFontMetrics metrics {Shell::font(13, QFont::DemiBold)};
            const int indicator = box->subControls.testFlag(SC_GroupBoxCheckBox) ? 20 : 0;
            switch (part)
            {
            case SC_GroupBoxFrame:
                return option->rect.adjusted(0, top, 0, 0);
            case SC_GroupBoxContents:
                if (isIn)
                    return option->rect.adjusted((indicator ? 14 : 0), (top - 4), 0, 0);
                return option->rect.adjusted(4, (top + 4), -4, -4);
            case SC_GroupBoxCheckBox:
                return {(option->rect.left() + 2), (option->rect.top() + 3), 16, 16};
            case SC_GroupBoxLabel:
                return {(option->rect.left() + 4 + indicator), option->rect.top(), metrics.horizontalAdvance(box->text), 22};
            default:
                break;
            }
        }
    }
    if ((control == CC_ScrollBar) && !styleHint(SH_ScrollBar_Transient, option, widget))
    {
        if (const auto *bar = qstyleoption_cast<const QStyleOptionSlider *>(option))
        {
            const bool isAcross = bar->orientation == Qt::Horizontal;
            const int whole = isAcross ? bar->rect.width() : bar->rect.height();
            const int range = bar->maximum - bar->minimum;
            const int length = (range > 0) ? std::max(30, static_cast<int>((static_cast<qint64>(bar->pageStep) * whole) / (range + bar->pageStep))) : whole;
            const int at = sliderPositionFromValue(bar->minimum, bar->maximum, bar->sliderPosition, (whole - length), bar->upsideDown);
            const auto piece = [&](const int from, const int size)
            {
                return isAcross ? QRect((bar->rect.left() + from), bar->rect.top(), size, bar->rect.height()) : QRect(bar->rect.left(), (bar->rect.top() + from), bar->rect.width(), size);
            };
            switch (part)
            {
            case SC_ScrollBarSlider:
                return piece(at, length);
            case SC_ScrollBarSubPage:
                return piece(0, at);
            case SC_ScrollBarAddPage:
                return piece((at + length), (whole - at - length));
            case SC_ScrollBarGroove:
                return bar->rect;
            default:
                return {};
            }
        }
    }
    return QProxyStyle::subControlRect(control, option, part, widget);
}

void ShellStyle::drawRow(const QStyleOptionViewItem &option, QPainter *painter, const QWidget *widget) const
{
    if (option.backgroundBrush.style() != Qt::NoBrush)
        painter->fillRect(option.rect, option.backgroundBrush);
    if (!option.state.testFlag(State_Selected))
        return;

    // rows next to each other that are both selected belong together
    const auto *view = qobject_cast<const QAbstractItemView *>(widget);
    bool isAbove = false;
    bool isBelow = false;
    if (view && option.index.isValid() && view->selectionModel())
    {
        const auto isSelected = [view, column = option.index.column()](const QModelIndex &index)
        {
            return index.isValid() && view->selectionModel()->isSelected(index.siblingAtColumn(column));
        };
        if (const auto *tree = qobject_cast<const QTreeView *>(view))
        {
            isAbove = isSelected(tree->indexAbove(option.index));
            isBelow = isSelected(tree->indexBelow(option.index));
        }
        else if (const auto *list = qobject_cast<const QListView *>(view); !list || ((list->viewMode() == QListView::ListMode) && (list->flow() == QListView::TopToBottom)))
        {
            isAbove = isSelected(option.index.siblingAtRow(option.index.row() - 1));
            isBelow = isSelected(option.index.siblingAtRow(option.index.row() + 1));
        }
    }

    const bool isOnlyOne = (option.viewItemPosition == QStyleOptionViewItem::OnlyOne) || (option.viewItemPosition == QStyleOptionViewItem::Invalid);
    const bool isFirst = isOnlyOne || (option.viewItemPosition == QStyleOptionViewItem::Beginning);
    const bool isLast = isOnlyOne || (option.viewItemPosition == QStyleOptionViewItem::End);
    QRectF rect = option.rect;
    if (isFirst)
        rect.setLeft(rect.left() + ((isOnlyOne && (rect.left() > 12)) ? 0 : INSET));
    if (isLast)
        rect.setRight(rect.right() - INSET);
    if (!isAbove)
        rect.setTop(rect.top() + 0.5);
    if (!isBelow)
        rect.setBottom(rect.bottom() - 0.5);
    const QPalette::ColorGroup group = isActive(&option) ? QPalette::Active : QPalette::Inactive;
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->fillPath(shapeOf(rect, ROW_RADIUS, (isFirst && !isAbove), (isLast && !isAbove), (isLast && !isBelow), (isFirst && !isBelow)), option.palette.color(group, QPalette::Highlight));
    painter->restore();
}

void ShellStyle::drawTab(const QStyleOptionTab &option, QPainter *painter, const QWidget *widget) const
{
    const QRectF rect = QRectF(option.rect);
    const bool isOn = option.state.testFlag(State_Selected);
    const bool isFirst = (option.position == QStyleOptionTab::Beginning) || (option.position == QStyleOptionTab::OnlyOneTab);
    const bool isLast = (option.position == QStyleOptionTab::End) || (option.position == QStyleOptionTab::OnlyOneTab);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->fillPath(shapeOf(rect, (rect.height() / 2), isFirst, isLast, isLast, isFirst), fill(option.palette));
    if (isOn)
    {
        const QRectF knob = rect.adjusted(2, 2, -2, -2);
        if (!isDark(option.palette))
        {
            for (int i = 1; i <= 3; ++i)
            {
                painter->setPen(Qt::NoPen);
                painter->setBrush(QColor(0, 0, 0, 9));
                painter->drawRoundedRect(knob.adjusted(-0.5, (0.5 * i), 0.5, (0.6 * i)), (knob.height() / 2), (knob.height() / 2));
            }
        }
        painter->setPen(Qt::NoPen);
        painter->setBrush(isDark(option.palette) ? QColor(255, 255, 255, 46) : QColor(255, 255, 255));
        painter->drawRoundedRect(knob, (knob.height() / 2), (knob.height() / 2));
    }
    painter->restore();
    Q_UNUSED(widget)
}

void ShellStyle::drawPrimitive(const PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    switch (element)
    {
    case PE_PanelItemViewItem:
        if (const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option))
            return drawRow(*item, painter, widget);
        break;
    case PE_PanelItemViewRow:
        if (const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option))
        {
            if (item->features.testFlag(QStyleOptionViewItem::Alternate))
                painter->fillRect(item->rect, faded(ink(item->palette), 0.03));
            // a hairline between rows that are far apart
            if (widget && widget->parentWidget() && widget->property("rowLines").toBool())
                painter->fillRect(QRectF(item->rect.left(), (item->rect.bottom() + 0.5), item->rect.width(), 0.5), line(item->palette));
        }
        return;
    case PE_FrameFocusRect:
    case PE_FrameTabWidget:
    case PE_FrameTabBarBase:
    case PE_FrameStatusBarItem:
        return;
    case PE_PanelLineEdit:
    case PE_FrameLineEdit:
        {
            if (qobject_cast<const QComboBox *>(widget ? widget->parentWidget() : nullptr) || (widget && widget->property("plain").toBool()))
                return;
            if (const auto *edit = qobject_cast<const QLineEdit *>(widget); edit && !edit->hasFrame())
                return;
            const bool hasFocus = option->state.testFlag(State_HasFocus) || (widget && widget->hasFocus());
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            const QRectF rect = QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5);
            const bool isCapsule = widget && widget->property("capsule").toBool();
            const double radius = isCapsule ? (rect.height() / 2) : std::min(8.0, (rect.height() / 2));
            painter->setBrush(isDark(option->palette) ? QColor(255, 255, 255, 14) : QColor(255, 255, 255));
            painter->setPen(QPen(faded(ink(option->palette), (isDark(option->palette) ? 0.14 : 0.15)), 1));
            painter->drawRoundedRect(rect, radius, radius);
            if (hasFocus && isActive(option))
            {
                painter->setBrush(Qt::NoBrush);
                painter->setPen(QPen(faded(accent(option->palette), 0.65), 2.5));
                painter->drawRoundedRect(rect.adjusted(0.75, 0.75, -0.75, -0.75), (radius - 0.5), (radius - 0.5));
            }
            painter->restore();
        }
        return;
    case PE_Frame:
        if (qobject_cast<const QAbstractScrollArea *>(widget))
        {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            if (qobject_cast<const QAbstractItemView *>(widget))
                painter->setBrush(isDark(option->palette) ? QColor(0, 0, 0, 40) : QColor(255, 255, 255));
            else
                painter->setBrush(isDark(option->palette) ? QColor(255, 255, 255, 14) : QColor(255, 255, 255));
            painter->setPen(QPen(faded(ink(option->palette), 0.14), 1));
            painter->drawRoundedRect(QRectF(option->rect).adjusted(0.5, 0.5, -0.5, -0.5), 8, 8);
            if (widget->hasFocus() && isActive(option) && !qobject_cast<const QAbstractItemView *>(widget))
            {
                painter->setBrush(Qt::NoBrush);
                painter->setPen(QPen(faded(accent(option->palette), 0.65), 2.5));
                painter->drawRoundedRect(QRectF(option->rect).adjusted(1.25, 1.25, -1.25, -1.25), 7.5, 7.5);
            }
            painter->restore();
            return;
        }
        break;
    case PE_PanelScrollAreaCorner:
        return;
    case PE_IndicatorHeaderArrow:
        if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option))
        {
            if (header->sortIndicator != QStyleOptionHeader::None)
                Symbols::paint(painter, header->rect, ((header->sortIndicator == QStyleOptionHeader::SortUp) ? u"chevron.down"_s : u"chevron.up"_s), 9, quiet(header->palette), 700);
        }
        return;
    case PE_IndicatorBranch:
        if (option->state.testFlag(State_Children))
        {
            const bool isSelected = option->state.testFlag(State_Selected);
            Symbols::paint(painter, option->rect, (option->state.testFlag(State_Open) ? u"chevron.down"_s : u"chevron.right"_s), 9
                , (isSelected ? option->palette.color(QPalette::HighlightedText) : quiet(option->palette)), 700);
        }
        return;
    default:
        break;
    }
    QProxyStyle::drawPrimitive(element, option, painter, widget);
}

void ShellStyle::drawControl(const ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const
{
    switch (element)
    {
    case CE_CheckBox:
        if (isSwitch(widget))
            return drawSwitch(*option, painter, widget);
        break;
    case CE_Header:
        // left to the system's style, the words and the arrow go where that one puts them, not where subElementRect() says:
        // the arrow stood too high, and a narrow column that's sorted had no room left for its name
        if (const auto *header = qstyleoption_cast<const QStyleOptionHeaderV2 *>(option))
        {
            painter->save();
            painter->setClipRect(option->rect, Qt::IntersectClip);
            drawControl(CE_HeaderSection, header, painter, widget);
            QStyleOptionHeaderV2 part = *header;
            part.rect = subElementRect(SE_HeaderLabel, header, widget);
            if (part.rect.isValid())
                drawControl(CE_HeaderLabel, &part, painter, widget);
            if (header->sortIndicator != QStyleOptionHeader::None)
            {
                part.rect = subElementRect(SE_HeaderArrow, header, widget);
                drawPrimitive(PE_IndicatorHeaderArrow, &part, painter, widget);
            }
            painter->restore();
            return;
        }
        break;
    case CE_HeaderSection:
        if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option))
        {
            painter->fillRect(option->rect, option->palette.color(QPalette::Base));
            if (header->state.testFlag(State_Sunken))
                painter->fillRect(option->rect, fill(option->palette));
            const QColor color = line(option->palette);
            painter->fillRect(QRectF(option->rect.left(), (option->rect.bottom() + 0.5), option->rect.width(), 0.5), color);
            if (header->position != QStyleOptionHeader::End)
                painter->fillRect(QRectF((option->rect.right() + 0.5), (option->rect.top() + 7), 0.5, (option->rect.height() - 14)), faded(ink(option->palette), 0.16));
            return;
        }
        break;
    case CE_HeaderEmptyArea:
        painter->fillRect(option->rect, option->palette.color(QPalette::Base));
        painter->fillRect(QRectF(option->rect.left(), (option->rect.bottom() + 0.5), option->rect.width(), 0.5), line(option->palette));
        return;
    case CE_HeaderLabel:
        if (const auto *header = qstyleoption_cast<const QStyleOptionHeader *>(option))
        {
            const bool isSorted = header->sortIndicator != QStyleOptionHeader::None;
            const QFont font = Shell::font(11.5, (isSorted ? QFont::DemiBold : QFont::Medium));
            painter->save();
            painter->setFont(font);
            painter->setPen(isSorted ? ink(header->palette) : quiet(header->palette));
            QRect rect = header->rect;
            if (isSorted)
                rect.setRight(rect.right() - 14);
            // a narrow one gives up the air around it before it gives up its name
            const QString text = Wording::titleOfOurs(header->text);
            const QFontMetrics metrics {font};
            if (metrics.horizontalAdvance(text) > rect.width())
                rect.adjust(-5, 0, 4, 0);
            painter->drawText(rect, (header->textAlignment | Qt::AlignVCenter), metrics.elidedText(text, Qt::ElideRight, rect.width()));
            painter->restore();
            return;
        }
        break;
    case CE_TabBarTabShape:
        if (const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option))
            return drawTab(*tab, painter, widget);
        break;
    case CE_ItemViewItem:
        // numbers stand at the same height as the words next to them
        if (const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option); item && !(item->displayAlignment & Qt::AlignVertical_Mask))
        {
            QStyleOptionViewItem centered = *item;
            centered.displayAlignment |= Qt::AlignVCenter;
            return QProxyStyle::drawControl(element, &centered, painter, widget);
        }
        break;
    case CE_TabBarTabLabel:
        if (const auto *tab = qstyleoption_cast<const QStyleOptionTab *>(option))
        {
            painter->save();
            const bool isOn = tab->state.testFlag(State_Selected);
            painter->setFont(Shell::font(13, (isOn ? QFont::Medium : QFont::Normal)));
            painter->setPen(tab->state.testFlag(State_Enabled) ? faded(ink(tab->palette), (isOn ? 1.0 : 0.78)) : faint(tab->palette));
            QString text = Wording::titleOfOurs(tab->text);
            text.replace(u"&&"_s, u"\u0001"_s).remove(u'&').replace(u'\u0001', u'&');
            painter->drawText(tab->rect.adjusted(8, 0, -8, 0), Qt::AlignCenter, painter->fontMetrics().elidedText(text, Qt::ElideRight, (tab->rect.width() - 16)));
            painter->restore();
            return;
        }
        break;
    case CE_Splitter:
        painter->fillRect(option->rect, line(option->palette));
        return;
    case CE_ShapedFrame:
        // a line between two parts of a page
        if (const auto *frame = qstyleoption_cast<const QStyleOptionFrame *>(option))
        {
            if (frame->frameShape == QFrame::HLine)
                return painter->fillRect(QRectF(option->rect.left(), option->rect.center().y(), option->rect.width(), 1), line(option->palette));
            if (frame->frameShape == QFrame::VLine)
                return painter->fillRect(QRectF(option->rect.center().x(), option->rect.top(), 1, option->rect.height()), line(option->palette));
        }
        break;
    case CE_ProgressBar:
        if (const auto *bar = qstyleoption_cast<const QStyleOptionProgressBar *>(option); bar && (bar->maximum > bar->minimum))
        {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            const bool hasText = bar->textVisible && !bar->text.isEmpty();
            const int wide = hasText ? (QFontMetrics(Shell::figures(Shell::font(11))).horizontalAdvance(u"100.0%"_s) + 8) : 0;
            const QRectF track {static_cast<qreal>(bar->rect.left()), (bar->rect.center().y() - 1.5), static_cast<qreal>(bar->rect.width() - wide), 5};
            painter->setBrush(faded(ink(bar->palette), 0.12));
            painter->drawRoundedRect(track, 2.5, 2.5);
            const double part = static_cast<double>(bar->progress - bar->minimum) / (bar->maximum - bar->minimum);
            if (part > 0)
            {
                painter->setBrush(accentFill(bar->palette));
                painter->drawRoundedRect(QRectF(track.left(), track.top(), std::max(5.0, (track.width() * std::min(1.0, part))), track.height()), 2.5, 2.5);
            }
            if (hasText)
            {
                painter->setFont(Shell::figures(Shell::font(11)));
                painter->setPen(quiet(bar->palette));
                painter->drawText(QRectF(track.right(), bar->rect.top(), wide, bar->rect.height()), (Qt::AlignRight | Qt::AlignVCenter), bar->text);
            }
            painter->restore();
            return;
        }
        break;
    default:
        break;
    }
    QProxyStyle::drawControl(element, option, painter, widget);
}

void ShellStyle::drawComplexControl(const ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget) const
{
    if ((control == CC_ScrollBar) && !styleHint(SH_ScrollBar_Transient, option, widget))
    {
        if (const auto *bar = qstyleoption_cast<const QStyleOptionSlider *>(option))
        {
            if (bar->maximum <= bar->minimum)
                return;
            const bool isWarm = bar->state.testFlag(State_MouseOver) || bar->state.testFlag(State_Sunken);
            const QRectF knob = QRectF(subControlRect(CC_ScrollBar, option, SC_ScrollBarSlider, widget));
            const double thick = isWarm ? 8 : 6;
            const QRectF pill = (bar->orientation == Qt::Horizontal)
                ? QRectF((knob.left() + 3), (knob.center().y() - (thick / 2)), (knob.width() - 6), thick) : QRectF((knob.center().x() - (thick / 2)), (knob.top() + 3), thick, (knob.height() - 6));
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(Qt::NoPen);
            painter->setBrush(faded(ink(bar->palette), (isWarm ? 0.42 : 0.24)));
            painter->drawRoundedRect(pill, (thick / 2), (thick / 2));
            painter->restore();
            return;
        }
    }
    if (control == CC_GroupBox)
    {
        if (isForm(widget))
            return;
        if (const auto *box = qstyleoption_cast<const QStyleOptionGroupBox *>(option))
        {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            if (!box->features.testFlag(QStyleOptionFrame::Flat) && !isInBox(widget))
            {
                painter->setPen(QPen(line(box->palette), 1));
                painter->setBrush(Shell::box(box->palette));
                painter->drawRoundedRect(QRectF(subControlRect(CC_GroupBox, option, SC_GroupBoxFrame, widget)).adjusted(0.5, 0.5, -0.5, -0.5), BOX_RADIUS, BOX_RADIUS);
            }
            painter->restore();
            if (box->subControls.testFlag(SC_GroupBoxCheckBox))
            {
                QStyleOptionButton check;
                check.QStyleOption::operator=(*box);
                check.rect = subControlRect(CC_GroupBox, option, SC_GroupBoxCheckBox, widget);
                proxy()->drawPrimitive(PE_IndicatorCheckBox, &check, painter, widget);
            }
            if (!box->text.isEmpty())
            {
                painter->save();
                painter->setFont(Shell::font(13, ((isInBox(widget) && box->subControls.testFlag(SC_GroupBoxCheckBox)) ? QFont::Normal : QFont::DemiBold)));
                painter->setPen(box->state.testFlag(State_Enabled) ? ink(box->palette) : faint(box->palette));
                QString text = box->text;
                text.remove(u'&');
                painter->drawText(subControlRect(CC_GroupBox, option, SC_GroupBoxLabel, widget), (Qt::AlignLeft | Qt::AlignVCenter), text);
                painter->restore();
            }
            return;
        }
    }
    if (control == CC_ComboBox)
    {
        // one that can be typed in: a field with an arrow at its end
        if (const auto *combo = qstyleoption_cast<const QStyleOptionComboBox *>(option); combo && combo->editable && !combo->rect.isEmpty())
        {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            const QRectF rect = QRectF(combo->rect).adjusted(0.5, 0.5, -0.5, -0.5);
            painter->setBrush(isDark(combo->palette) ? QColor(255, 255, 255, 14) : QColor(255, 255, 255));
            painter->setPen(QPen(faded(ink(combo->palette), 0.14), 1));
            painter->drawRoundedRect(rect, 8, 8);
            if (combo->state.testFlag(State_HasFocus) && isActive(combo))
            {
                painter->setBrush(Qt::NoBrush);
                painter->setPen(QPen(faded(accent(combo->palette), 0.65), 2.5));
                painter->drawRoundedRect(rect.adjusted(0.75, 0.75, -0.75, -0.75), 7.5, 7.5);
            }
            painter->restore();
            Symbols::paint(painter, QRectF((rect.right() - 24), rect.top(), 20, rect.height()), u"chevron.down"_s, 10.5
                , (combo->state.testFlag(State_Enabled) ? quiet(combo->palette) : faint(combo->palette)), 700);
            return;
        }
    }
    if (control == CC_ToolButton)
    {
        if (const auto *button = qstyleoption_cast<const QStyleOptionToolButton *>(option); button && widget && !widget->property("native").toBool())
        {
            const bool isDown = button->state.testFlag(State_Sunken) || button->state.testFlag(State_On);
            const bool isWarm = button->state.testFlag(State_MouseOver) && button->state.testFlag(State_Enabled);
            const QRectF rect = QRectF(button->rect).adjusted(0.5, 0.5, -0.5, -0.5);
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing);
            if (isDown || isWarm || !button->state.testFlag(State_AutoRaise))
            {
                painter->setPen(Qt::NoPen);
                painter->setBrush(faded(ink(button->palette), (isDown ? 0.17 : isWarm ? 0.11 : 0.07)));
                painter->drawRoundedRect(rect, std::min(7.0, (rect.height() / 2)), std::min(7.0, (rect.height() / 2)));
            }
            painter->restore();
            QStyleOptionToolButton label {*button};
            label.state &= ~State_Sunken;
            const bool hasMenu = button->features.testFlag(QStyleOptionToolButton::HasMenu) || button->features.testFlag(QStyleOptionToolButton::MenuButtonPopup);
            if (hasMenu)
            {
                label.rect.setRight(label.rect.right() - 13);
                Symbols::paint(painter, QRectF((button->rect.right() - 17), button->rect.top(), 12, button->rect.height()), u"chevron.down"_s, 8.5, quiet(button->palette), 700);
            }
            label.features &= ~(QStyleOptionToolButton::HasMenu | QStyleOptionToolButton::MenuButtonPopup | QStyleOptionToolButton::Arrow);
            proxy()->drawControl(CE_ToolButtonLabel, &label, painter, widget);
            return;
        }
    }
    QProxyStyle::drawComplexControl(control, option, painter, widget);
}
