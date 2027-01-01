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

#include "startpage.h"

#include <QAbstractButton>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QVBoxLayout>

#include "base/global.h"
#include "gui/flowlayout.h"
#include "gui/lineedit.h"
#include "gui/shell/controls.h"
#include "gui/shell/shellstyle.h"
#include "searchfilterbuilder.h"

namespace
{
    class Art final : public QWidget
    {
    public:
        explicit Art(QWidget *parent)
            : QWidget(parent)
        {
            setFixedHeight(92);
        }

    protected:
        void paintEvent(QPaintEvent *) override
        {
            QPainter painter {this};
            Shell::paintGlider(&painter, QRectF(((width() / 2.0) - 50), 0, 100, 84));
        }
    };

    QLabel *labelOf(const QString &text, const QFont &font, const double alpha, QWidget *parent)
    {
        auto *label = new QLabel(text, parent);
        label->setFont(font);
        QPalette palette = label->palette();
        palette.setColor(QPalette::WindowText, Shell::faded(Shell::ink(palette), alpha));
        if (alpha < 1)
            label->setForegroundRole(QPalette::PlaceholderText);
        return label;
    }
}

StartPage::StartPage(const Parts &parts, QWidget *parent)
    : QWidget(parent)
    , m_column {new QWidget(this)}
    , m_art {new Art(m_column)}
{
    setObjectName(u"startPage"_s);
    m_column->setMaximumWidth(620);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(28, 20, 28, 16);
    layout->setSpacing(0);
    layout->addStretch(3);
    layout->addWidget(m_column, 0, Qt::AlignHCenter);
    layout->addStretch(4);
    auto *foot = new QHBoxLayout;
    foot->setSpacing(8);
    foot->addStretch();
    for (QWidget *widget : parts.below)
        foot->addWidget(widget);
    foot->addStretch();
    layout->addLayout(foot);

    auto *column = new QVBoxLayout(m_column);
    column->setContentsMargins(0, 0, 0, 0);
    column->setSpacing(0);
    column->addWidget(m_art);
    column->addSpacing(12);
    auto *title = labelOf(tr("Search All Your Sites"), Shell::font(26, QFont::Bold), 1, m_column);
    title->setAlignment(Qt::AlignHCenter);
    column->addWidget(title);
    column->addSpacing(18);

    parts.field->setParent(m_column);
    parts.field->setProperty("capsule", true);
    parts.field->setFixedHeight(42);
    parts.field->setFont(Shell::font(15));
    parts.field->setPlaceholderText(tr("Movies, Shows, Music, Books, Games"));
    auto *line = new QHBoxLayout;
    line->setSpacing(10);
    line->addWidget(parts.field, 1);
    line->addWidget(parts.button);
    column->addLayout(line);
    column->addSpacing(12);

    auto *where = new QHBoxLayout;
    where->setSpacing(8);
    where->addWidget(parts.categories);
    where->addWidget(parts.sites);
    where->addStretch();
    column->addLayout(where);
    column->addSpacing(12);
    column->addWidget(parts.filters);

    m_recent = new QWidget(m_column);
    auto *recent = new QVBoxLayout(m_recent);
    recent->setContentsMargins(0, 26, 0, 0);
    recent->setSpacing(8);
    auto *head = new QHBoxLayout;
    head->addWidget(labelOf(tr("Recent Searches"), Shell::font(12, QFont::DemiBold), 0.55, m_recent));
    head->addStretch();
    recent->addLayout(head);
    m_pills = new QWidget(m_recent);
    m_recentFlow = new FlowLayout(m_pills, 0, 6, 6);
    recent->addWidget(m_pills);
    column->addWidget(m_recent);
    m_recent->hide();
    m_column->setMinimumWidth(620);
}

void StartPage::setRecent(const QStringList &recent)
{
    const QStringList shown = recent.mid(0, 12);
    if (shown == m_shown)
        return;
    m_shown = shown;
    while (QLayoutItem *item = m_recentFlow->takeAt(0))
    {
        // not at once: one of them may have been clicked just now, and is still at it
        if (QWidget *pill = item->widget())
        {
            pill->hide();
            pill->deleteLater();
        }
        delete item;
    }
    for (const QString &pattern : shown)
    {
        auto *pill = new Pill(pattern, u"clock.arrow.circlepath"_s, m_recent);
        connect(pill, &QAbstractButton::clicked, this, [this, pattern] { emit picked(pattern); });
        m_recentFlow->addWidget(pill);
        pill->show();
    }
    // the column stands in the middle, and then nobody asks how tall it gets with more than one line: the second was cut off
    m_pills->setFixedHeight(m_recentFlow->heightForWidth(m_column->maximumWidth()));
    m_recent->setVisible(!shown.isEmpty());
}

void StartPage::paintEvent(QPaintEvent *)
{
    QPainter painter {this};
    painter.fillRect(rect(), Shell::content(palette()));
}

void StartPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    m_column->setFixedWidth(std::clamp((width() - 56), 280, 620));
    // a low window has no room for the picture
    m_art->setVisible(height() > 520);
}
