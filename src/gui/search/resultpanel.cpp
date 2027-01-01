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

#include "resultpanel.h"

#include <algorithm>

#include <QHBoxLayout>
#include <QLabel>
#include <QSplitter>
#include <QSplitterHandle>
#include <QStackedWidget>
#include <QVBoxLayout>

#include "base/global.h"
#include "base/settingvalue.h"
#include "gui/pictures/filetree.h"
#include "gui/properties/aboutpanel.h"
#include "gui/shell/controls.h"

namespace
{
    // all the search tabs have the same one
    SettingValue<bool> &storedOpen()
    {
        static SettingValue<bool> value {u"Dio/ResultPanel/Open"_s};
        return value;
    }

    SettingValue<int> &storedHeight()
    {
        static SettingValue<int> value {u"Dio/ResultPanel/Height"_s};
        return value;
    }

    SettingValue<int> &storedPage()
    {
        static SettingValue<int> value {u"Dio/ResultPanel/Page"_s};
        return value;
    }

    const int LEAST = 160;
}

ResultPanel::ResultPanel(QWidget *parent)
    : QWidget(parent)
    , m_bar {new SegmentedBar({tr("Overview"), tr("Files")}, this)}
    , m_button {new Pill({}, u"chevron.down"_s, this)}
    , m_pages {new QStackedWidget(this)}
    , m_about {new AboutPanel(m_pages)}
    , m_filesPage {new QWidget(m_pages)}
    , m_files {new FileTree(m_filesPage)}
    , m_words {new QLabel(tr("Select a Result to See Its Files"), m_filesPage)}
    , m_isOpen {storedOpen().get(true)}
{
    setObjectName(u"resultPanel"_s);
    m_bar->setAccessibleName(tr("What the panel shows"));
    m_button->setObjectName(u"resultPanelButton"_s);
    m_about->setEmptyText(tr("Select a Result to See What It Is"));
    m_words->setAlignment(Qt::AlignCenter);
    m_words->setForegroundRole(QPalette::PlaceholderText);
    auto *filesLayout = new QVBoxLayout(m_filesPage);
    filesLayout->setContentsMargins(16, 0, 16, 6);
    filesLayout->addWidget(m_files, 1);
    filesLayout->addWidget(m_words, 1);
    setEmpty(true);
    m_pages->addWidget(m_about);
    m_pages->addWidget(m_filesPage);
    m_pages->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Ignored);
    m_pages->setMinimumHeight(0);

    auto *head = new QHBoxLayout;
    head->setContentsMargins(8, 6, 8, 6);
    head->addSpacing(34);
    head->addStretch();
    head->addWidget(m_bar);
    head->addStretch();
    head->addWidget(m_button);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(head);
    layout->addWidget(m_pages, 1);

    connect(m_bar, &SegmentedBar::clicked, this, [this](const int index)
    {
        storedPage() = index;
        showPage(index);
        setOpen(true);
    });
    connect(m_button, &QAbstractButton::clicked, this, [this] { setOpen(!m_isOpen); });
    m_pages->setCurrentIndex(std::clamp(storedPage().get(0), 0, 1));
    applyOpen(false);
}

AboutPanel *ResultPanel::about() const
{
    return m_about;
}

FileTree *ResultPanel::files() const
{
    return m_files;
}

bool ResultPanel::isOpen() const
{
    return m_isOpen;
}

bool ResultPanel::areFilesShown() const
{
    return m_isOpen && (m_pages->currentWidget() == m_filesPage);
}

void ResultPanel::showFiles()
{
    storedPage() = 1;
    showPage(1);
    setOpen(true);
}

void ResultPanel::setEmpty(const bool isEmpty)
{
    m_words->setVisible(isEmpty);
    if (isEmpty)
        m_files->hide();
}

int ResultPanel::barHeight() const
{
    return layout()->itemAt(0)->sizeHint().height();
}

void ResultPanel::showPage(const int index)
{
    m_bar->setCurrent(m_isOpen ? index : -1);
    if (index == m_pages->currentIndex())
        return;
    Motion::crossFade(m_pages, [this, index] { m_pages->setCurrentIndex(index); }, 180);
    emit turnedTo(index == 1);
}

void ResultPanel::setOpen(const bool isOpen)
{
    storedOpen() = isOpen;
    if (isOpen == m_isOpen)
        return;
    m_isOpen = isOpen;
    applyOpen(isVisible());
    emit openChanged(isOpen);
}

void ResultPanel::applyOpen(const bool isSliding)
{
    m_bar->setCurrent(m_isOpen ? m_pages->currentIndex() : -1);
    m_button->setSymbol(m_isOpen ? u"chevron.down"_s : u"chevron.up"_s);
    m_button->setToolTip(m_isOpen ? tr("Hide Details") : tr("Show Details"));
    m_button->setAccessibleName(m_button->toolTip());
    auto *splitter = qobject_cast<QSplitter *>(parentWidget());
    if (!splitter || (splitter->indexOf(this) < 0))
        return;         // it's placed when it's shown

    if (m_handleWidth < 0)
        m_handleWidth = splitter->handleWidth();
    splitter->setHandleWidth(m_isOpen ? m_handleWidth : 0);
    if (QSplitterHandle *handle = splitter->handle(splitter->indexOf(this)))
        handle->setEnabled(m_isOpen);
    const int bar = barHeight();
    const auto reduce = [this, bar]
    {
        m_pages->setVisible(false);
        setMaximumHeight(bar);
    };
    if (m_isOpen)
    {
        m_pages->setVisible(true);
        setMaximumHeight(QWIDGETSIZE_MAX);
    }
    const int height = m_isOpen ? std::clamp(storedHeight().get(300), LEAST, std::max(LEAST, (splitter->height() - 180))) : bar;
    if (isSliding)
        return slide(height, (m_isOpen ? std::function<void ()>() : std::function<void ()>(reduce)));
    if (!m_isOpen)
        reduce();
    splitter->setSizes({std::max(1, (splitter->height() - height)), height});
}

// The panel comes up from below, and goes back there
void ResultPanel::slide(const int height, const std::function<void ()> &done)
{
    auto *splitter = static_cast<QSplitter *>(parentWidget());
    m_slide.onChange([splitter](const double high) { splitter->setSizes({(splitter->height() - qRound(high)), qRound(high)}); });
    m_slide.onDone(done);
    m_slide.set(this->height());
    m_slide.go(height, 340);
}

void ResultPanel::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    // another tab may have changed it
    const bool isOther = (m_isOpen != storedOpen().get(true));
    m_isOpen = storedOpen().get(true);
    if (const int page = std::clamp(storedPage().get(0), 0, 1); page != m_pages->currentIndex())
    {
        m_pages->setCurrentIndex(page);
        emit turnedTo(page == 1);
    }
    if (isOther || !m_isPlaced || (m_isOpen && (height() != storedHeight().get(300))))
    {
        m_isPlaced = true;
        QMetaObject::invokeMethod(this, [this] { applyOpen(false); }, Qt::QueuedConnection);
    }
    if (isOther)
        emit openChanged(m_isOpen);
}

void ResultPanel::rememberHeight()
{
    if (m_isOpen && !m_slide.isMoving())
        storedHeight() = height();
}
