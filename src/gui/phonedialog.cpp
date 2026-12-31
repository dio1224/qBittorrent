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
#include "phonedialog.h"

#include <QCheckBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QLocale>
#include <QPixmap>
#include <QPushButton>
#include <QVBoxLayout>

#include "base/global.h"
#include "base/phonecontrol.h"
#ifdef Q_OS_MACOS
#include "macutilities.h"
#endif

namespace
{
    const int PICTURE_SIZE = 170;
}

PhoneDialog::PhoneDialog(QWidget *parent)
    : QDialog(parent)
    , m_enabled {new QCheckBox(tr("Let my phone control qBittorrent"), this)}
    , m_details {new QWidget(this)}
    , m_picture {new QLabel(this)}
    , m_steps {new QLabel(this)}
    , m_code {new QLabel(this)}
    , m_showCode {new QPushButton(tr("Show a Code"), this)}
    , m_reach {new QLabel(this)}
    , m_devicesTitle {new QLabel(tr("Paired phones"), this)}
    , m_devices {new QListWidget(this)}
    , m_remove {new QPushButton(tr("Remove"), this)}
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Control From Phone"));

    auto *about = new QLabel(tr("It opens as a web page on your phone. Only phones you pair can use it, and removing a torrent there never deletes its files."), this);
    for (QLabel *label : {about, m_steps, m_reach})
    {
        label->setWordWrap(true);
        label->setTextInteractionFlags(Qt::TextBrowserInteraction);
        label->setOpenExternalLinks(true);
    }

    QFont big = m_code->font();
    big.setPointSizeF(big.pointSizeF() * 2.2);
    big.setBold(true);
    m_code->setFont(big);
    m_code->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_picture->setFixedSize(PICTURE_SIZE, PICTURE_SIZE);
    m_picture->setAccessibleName(tr("Code to scan with your phone's camera"));
    m_devices->setMaximumHeight(90);

    auto *words = new QVBoxLayout;
    words->addWidget(m_steps);
    words->addWidget(m_code);
    words->addStretch();
    auto *codeRow = new QHBoxLayout;
    codeRow->setSpacing(18);
    codeRow->addWidget(m_picture, 0, Qt::AlignTop);
    codeRow->addLayout(words, 1);

    auto *details = new QVBoxLayout(m_details);
    details->setContentsMargins(0, 8, 0, 0);
    details->setSpacing(12);
    details->addWidget(m_showCode, 0, Qt::AlignLeft);
    details->addLayout(codeRow);
    details->addWidget(m_reach);
    details->addWidget(m_devicesTitle);
    details->addWidget(m_devices);
    details->addWidget(m_remove, 0, Qt::AlignLeft);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(10);
    layout->addWidget(m_enabled);
    layout->addWidget(about);
    layout->addWidget(m_details);
    layout->addStretch();
    layout->addWidget(buttons);
    setMinimumWidth(500);

    auto *phone = PhoneControl::instance();
    connect(phone, &PhoneControl::changed, this, &PhoneDialog::refresh);
    connect(m_enabled, &QCheckBox::toggled, phone, &PhoneControl::setEnabled);
    connect(m_showCode, &QPushButton::clicked, phone, &PhoneControl::newCode);
    connect(m_devices, &QListWidget::currentRowChanged, this, [this](const int row) { m_remove->setEnabled(row >= 0); });
    connect(m_remove, &QPushButton::clicked, this, [this, phone]
    {
        if (const QListWidgetItem *item = m_devices->currentItem())
            phone->forget(item->data(Qt::UserRole).toString());
    });
    refresh();
}

PhoneDialog::~PhoneDialog()
{
    if (auto *phone = PhoneControl::instance())
    {
        phone->disconnect(this);
        phone->endCode();
    }
}

void PhoneDialog::refresh()
{
    const auto *phone = PhoneControl::instance();
    const bool isEnabled = phone->isEnabled();
    m_enabled->setChecked(isEnabled);
    m_details->setVisible(isEnabled);

    const QString code = phone->code();
    const bool hasCode = !code.isEmpty();
    m_showCode->setVisible(!hasCode);
    m_steps->setVisible(hasCode);
    m_code->setVisible(hasCode);
    m_picture->setVisible(hasCode);
    if (hasCode)
    {
        m_code->setText(code.first(3) + u' ' + code.last(3));
        m_steps->setText(tr("Scan this with your phone's camera, or open %1 on your phone and type the code. It is good for five minutes and one phone.")
                .arg(phone->address()));
#ifdef Q_OS_MACOS
        QPixmap picture = MacUtils::qrCode(phone->address() + u"/#"_s + code, (PICTURE_SIZE * devicePixelRatio()));
        picture.setDevicePixelRatio(devicePixelRatio());
        m_picture->setPixmap(picture);
#else
        m_picture->hide();
#endif
    }

    if (!phone->isListening())
        m_reach->setText(tr("Getting ready. Another copy of qBittorrent may still be closing."));
    else if (PhoneControl::hasTailscale())
        m_reach->setText(tr("Works at home and away, because Tailscale is on. Your phone needs Tailscale switched on too."));
    else
        m_reach->setText(tr("Works on your home Wi-Fi. To use it anywhere, install <a href=\"https://tailscale.com/download\">Tailscale</a> on this computer and your phone, sign in to both, then show a new code."));

    const QList<PhoneControl::Device> devices = phone->devices();
    m_devices->clear();
    for (const PhoneControl::Device &device : devices)
    {
        auto *item = new QListWidgetItem(tr("%1, paired %2").arg(device.name
                , QLocale().toString(QDateTime::fromSecsSinceEpoch(device.added).date(), QLocale::ShortFormat)), m_devices);
        item->setData(Qt::UserRole, device.print);
    }
    m_devicesTitle->setVisible(!devices.isEmpty());
    m_devices->setVisible(!devices.isEmpty());
    m_remove->setVisible(!devices.isEmpty());
    m_remove->setEnabled(m_devices->currentRow() >= 0);
    adjustSize();
}
