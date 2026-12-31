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

#include <QDialog>

class QCheckBox;
class QLabel;
class QListWidget;
class QPushButton;
class QWidget;

// Dio: Tools > Control From Phone
class PhoneDialog final : public QDialog
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(PhoneDialog)

public:
    explicit PhoneDialog(QWidget *parent = nullptr);
    ~PhoneDialog() override;

private:
    void refresh();

    QCheckBox *m_enabled = nullptr;
    QWidget *m_details = nullptr;
    QLabel *m_picture = nullptr;
    QLabel *m_steps = nullptr;
    QLabel *m_code = nullptr;
    QPushButton *m_showCode = nullptr;
    QLabel *m_reach = nullptr;
    QLabel *m_devicesTitle = nullptr;
    QListWidget *m_devices = nullptr;
    QPushButton *m_remove = nullptr;
};
