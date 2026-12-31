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

#include "aboutchoice.h"

#include <algorithm>

#include <QAbstractButton>
#include <QApplication>
#include <QClipboard>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QScreen>
#include <QVBoxLayout>

#include "base/global.h"
#include "aboutfacts.h"

#ifdef Q_OS_MACOS
#include "gui/macutilities.h"
#endif

namespace
{
    const int ROW_HEIGHT = 22;

    QFont menuFont(const qreal points, const QFont::Weight weight = QFont::Normal)
    {
        QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
        font.setPointSizeF(points);
        font.setWeight(weight);
        return font;
    }

    // Looks and works like an entry of a menu, but the menu stays open
    class Row final : public QAbstractButton
    {
    public:
        Row(const QString &text, const bool isCheckable, QWidget *parent)
            : QAbstractButton(parent)
        {
            setText(text);
            setCheckable(isCheckable);
            setAttribute(Qt::WA_Hover);
            setFocusPolicy(Qt::StrongFocus);
            setFixedHeight(ROW_HEIGHT);
            setMinimumWidth(QFontMetrics(menuFont(13)).horizontalAdvance(text) + 36);
        }

        QSize sizeHint() const override
        {
            return {minimumWidth(), ROW_HEIGHT};
        }

    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter painter {this};
            painter.setRenderHint(QPainter::Antialiasing);
            QColor ink = palette().color(QPalette::WindowText);
            if (isEnabled() && (underMouse() || hasFocus()))
            {
                painter.setPen(Qt::NoPen);
                painter.setBrush(palette().color(QPalette::Accent));
                painter.drawRoundedRect(rect(), 5, 5);
                ink = Qt::white;
            }
            if (!isEnabled())
                ink.setAlphaF(0.35f);
            if (isChecked())
            {
#ifdef Q_OS_MACOS
                const QPixmap mark = MacUtils::symbol(u"checkmark"_s, 11, 600, ink, devicePixelRatioF());
                const QSizeF size = mark.deviceIndependentSize();
                painter.drawPixmap(QPointF((13 - (size.width() / 2)), ((height() - size.height()) / 2)), mark);
#else
                painter.setPen(QPen(ink, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                painter.drawPolyline(QPolygonF {{8.5, 11.5}, {11.5, 14.5}, {17, 7.5}});
#endif
            }
            painter.setFont(menuFont(13));
            painter.setPen(ink);
            painter.drawText(rect().adjusted(25, 0, -8, 0), (Qt::AlignLeft | Qt::AlignVCenter), text());
        }

        void keyPressEvent(QKeyEvent *event) override
        {
            switch (event->key())
            {
            case Qt::Key_Down:
                focusNextChild();
                break;
            case Qt::Key_Up:
                focusPreviousChild();
                break;
            case Qt::Key_Return:
            case Qt::Key_Enter:
                click();
                break;
            case Qt::Key_Escape:
                window()->close();
                break;
            default:
                QAbstractButton::keyPressEvent(event);
            }
        }
    };

    QWidget *line(QWidget *parent)
    {
        auto *widget = new QWidget(parent);
        widget->setFixedHeight(1);
        QPalette palette = widget->palette();
        QColor color = palette.color(QPalette::WindowText);
        color.setAlphaF(0.12f);
        palette.setColor(QPalette::Window, color);
        widget->setPalette(palette);
        widget->setAutoFillBackground(true);
        return widget;
    }
}

AboutChoice::AboutChoice(const QString &copyLabel, const QString &copyText, QWidget *parent)
    : QFrame(parent, Qt::Popup)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_TranslucentBackground);
    setAccessibleName(tr("What the panel shows"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(6);
    if (!copyText.isEmpty())
    {
        auto *copy = new Row(tr("Copy %1").arg(copyLabel), false, this);
        connect(copy, &QAbstractButton::clicked, this, [this, copyText]
        {
            QApplication::clipboard()->setText(copyText);
            close();
        });
        layout->addWidget(copy, 0, Qt::AlignLeft);
        layout->addWidget(line(this));
    }

    using AboutFacts::Group;
    auto *columns = new QHBoxLayout;
    columns->setSpacing(10);
    layout->addLayout(columns);
    const auto addColumn = [columns]
    {
        auto *column = new QVBoxLayout;
        column->setSpacing(0);
        columns->addLayout(column);
        return column;
    };
    const auto addTitle = [this](QVBoxLayout *column, const QString &text)
    {
        if (column->count() > 0)
            column->addSpacing(10);
        auto *title = new QLabel(text, this);
        title->setFont(menuFont(11, QFont::DemiBold));
        title->setFixedHeight(20);
        title->setContentsMargins(25, 0, 0, 0);
        QPalette palette = title->palette();
        QColor color = palette.color(QPalette::WindowText);
        color.setAlphaF(0.55f);
        palette.setColor(QPalette::WindowText, color);
        title->setPalette(palette);
        column->addWidget(title);
    };
    const auto addRow = [this](QVBoxLayout *column, const AboutFacts::Kind &kind)
    {
        auto *row = new Row(kind.label, true, this);
        row->setObjectName(kind.key);
        connect(row, &QAbstractButton::clicked, this, [this, key = kind.key](const bool isChecked)
        {
            AboutFacts::setShown(key, isChecked);
            updateChecks();
            emit changed();
        });
        column->addWidget(row);
    };

    // the long group takes two columns
    const auto ofGroup = [](const Group group)
    {
        QList<AboutFacts::Kind> list;
        for (const AboutFacts::Kind &kind : AboutFacts::kinds())
        {
            if (kind.group == group)
                list.append(kind);
        }
        return list;
    };
    const QList<AboutFacts::Kind> about = ofGroup(Group::About);
    const qsizetype half = (about.size() + 1) / 2;
    QVBoxLayout *column = addColumn();
    addTitle(column, AboutFacts::groupTitle(Group::About));
    for (qsizetype i = 0; i < half; ++i)
        addRow(column, about[i]);
    column->addStretch();
    column = addColumn();
    addTitle(column, QString());
    for (qsizetype i = half; i < about.size(); ++i)
        addRow(column, about[i]);
    column->addStretch();
    for (const QList<Group> &groups : {QList<Group> {Group::Release, Group::Download}, QList<Group> {Group::Sharing, Group::Technical}})
    {
        column = addColumn();
        for (const Group group : groups)
        {
            addTitle(column, AboutFacts::groupTitle(group));
            for (const AboutFacts::Kind &kind : asConst(ofGroup(group)))
                addRow(column, kind);
        }
        column->addStretch();
    }

    layout->addWidget(line(this));
    auto *usual = new Row(tr("Show the Defaults Again"), false, this);
    usual->setObjectName(u"usual"_s);
    connect(usual, &QAbstractButton::clicked, this, [this]
    {
        AboutFacts::showUsual();
        updateChecks();
        emit changed();
    });
    layout->addWidget(usual, 0, Qt::AlignLeft);
    updateChecks();
}

void AboutChoice::updateChecks()
{
    for (const AboutFacts::Kind &kind : AboutFacts::kinds())
    {
        if (auto *row = findChild<QAbstractButton *>(kind.key))
            row->setChecked(AboutFacts::isShown(kind.key));
    }
    if (auto *usual = findChild<QAbstractButton *>(u"usual"_s))
        usual->setEnabled(!AboutFacts::isUsual());
}

void AboutChoice::popup(const QPoint &globalPos)
{
    adjustSize();
    QPoint pos = globalPos;
    if (const QScreen *screen = QGuiApplication::screenAt(globalPos))
    {
        const QRect area = screen->availableGeometry().adjusted(6, 6, -6, -6);
        // up when there's no room below, like any menu
        if ((pos.y() + height()) > area.bottom())
            pos.setY(std::max(area.top(), std::min((pos.y() - height()), (area.bottom() - height()))));
        pos.setX(std::clamp(pos.x(), area.left(), std::max(area.left(), (area.right() - width()))));
    }
    move(pos);
    show();
}

void AboutChoice::paintEvent(QPaintEvent *)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    const bool isDark = palette().color(QPalette::WindowText).lightnessF() > 0.5f;
    painter.setBrush(isDark ? QColor(44, 44, 48, 250) : QColor(250, 250, 251, 250));
    painter.setPen(QPen((isDark ? QColor(255, 255, 255, 40) : QColor(0, 0, 0, 34)), 1));
    painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 11, 11);
}
