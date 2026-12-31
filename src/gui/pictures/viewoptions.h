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

#pragma once

#include <QList>
#include <QPointer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QFrame;
class QLabel;
class QPushButton;
class QRadioButton;
class QSlider;

class ListViews;

// Dio: everything about how the list that's open is shown, in a small window like the Finder's
class ViewOptions final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ViewOptions)

public:
    explicit ViewOptions(QWidget *parent);

    void setViews(ListViews *views);

private:
    void update();

    QPointer<ListViews> m_views;
    QWidget *m_order = nullptr;
    QLabel *m_groupLabel = nullptr;
    QComboBox *m_group = nullptr;
    QComboBox *m_sort = nullptr;
    QComboBox *m_direction = nullptr;
    QLabel *m_sizeLabel = nullptr;
    QSlider *m_size = nullptr;
    QLabel *m_spacingLabel = nullptr;
    QSlider *m_spacing = nullptr;
    QFrame *m_line = nullptr;
    QWidget *m_words = nullptr;
    QComboBox *m_textSize = nullptr;
    QWidget *m_place = nullptr;
    QRadioButton *m_below = nullptr;
    QRadioButton *m_beside = nullptr;
    QCheckBox *m_info = nullptr;
    QCheckBox *m_pictures = nullptr;
    QCheckBox *m_stills = nullptr;
    QPushButton *m_everywhere = nullptr;
    bool m_isUpdating = false;
};
