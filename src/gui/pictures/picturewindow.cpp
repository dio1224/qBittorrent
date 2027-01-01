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

#include "picturewindow.h"

#include <QCloseEvent>
#include <QGuiApplication>
#include <QScreen>
#include <QVBoxLayout>

#include "base/global.h"
#include "base/settingvalue.h"

namespace
{
    SettingValue<QByteArray> &storedPlace()
    {
        static SettingValue<QByteArray> place {u"Dio/PictureWindow"_s};
        return place;
    }
}

PictureWindow::PictureWindow(QWidget *parent)
    : QWidget(parent, (Qt::Dialog | Qt::WindowTitleHint | Qt::WindowSystemMenuHint | Qt::WindowCloseButtonHint | Qt::WindowMaximizeButtonHint))
    , m_pane {new PicturePane(PicturePane::Place::Window, this)}
{
    setObjectName(u"pictureWindow"_s);
    setMinimumSize(420, 320);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_pane);
    connect(m_pane, &PicturePane::closeRequested, this, &QWidget::close);
}

PicturePane *PictureWindow::pane() const
{
    return m_pane;
}

bool PictureWindow::isOpenFor(const QString &key) const
{
    return isVisible() && (m_pane->key() == key);
}

void PictureWindow::open(const PicturePane::Subject &subject, const int picture)
{
    m_pane->show(subject);
    if (picture >= 0)
        m_pane->setCurrent(picture);
    come(subject.title);
}

void PictureWindow::play(const PicturePane::Subject &subject, Sample *sample)
{
    m_pane->show(subject);
    come(subject.title);
    m_pane->play(sample);
}

void PictureWindow::come(const QString &title)
{
    setWindowTitle(title);
    if (!isVisible())
    {
        if (const QByteArray place = storedPlace().get(); place.isEmpty() || !restoreGeometry(place))
        {
            // in front of its list, wide enough for a film
            const QRect list = parentWidget() ? parentWidget()->window()->geometry() : QGuiApplication::primaryScreen()->availableGeometry();
            const QSize size = QSize(960, 660).boundedTo(list.size() * 0.9);
            setGeometry(QRect((list.center() - QPoint((size.width() / 2), (size.height() / 2))), size));
        }
    }
    QWidget::show();
    raise();
    activateWindow();
    m_pane->setFocus();
}

void PictureWindow::closeEvent(QCloseEvent *event)
{
    storedPlace() = saveGeometry();
    m_pane->stopSample();
    QWidget::closeEvent(event);
}
