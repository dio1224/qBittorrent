/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2024-2026  Vladimir Golovnev <glassez@yandex.ru>
 * Copyright (C) 2006  Christophe Dumez <chris@qbittorrent.org>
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

#include "deletionconfirmationdialog.h"

#include <QCoreApplication>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QPushButton>

#include "base/bittorrent/session.h"
#include "base/preferences.h"
#include "uithememanager.h"
#include "utils.h"

using namespace Qt::Literals::StringLiterals;

DeletionConfirmationDialog::DeletionConfirmationDialog(QWidget *parent, const int torrentsCount, const QString &name, const bool defaultDeleteFiles)
    : QDialog(parent)
    , m_ui {new Ui::DeletionConfirmationDialog}
{
    m_ui->setupUi(this);

    if (torrentsCount == 1)
        m_ui->label->setText(tr("Are you sure you want to remove '%1' from the transfer list?", "Are you sure you want to remove 'ubuntu-linux-iso' from the transfer list?").arg(name.toHtmlEscaped()));
    else
        m_ui->label->setText(tr("Are you sure you want to remove these %1 torrents from the transfer list?", "Are you sure you want to remove these 5 torrents from the transfer list?").arg(QString::number(torrentsCount)));

#ifdef Q_OS_MACOS
    const QString title = (torrentsCount == 1) ? tr("Remove \u201C%1\u201D?").arg(name.toHtmlEscaped()) : tr("Remove These %1 Downloads?").arg(torrentsCount);
    m_ui->label->setText(u"<b>%1</b><p style=\"margin-top:7px\">%2</p>"_s.arg(title, ((torrentsCount == 1) ? tr("It\u2019s taken off the list. The files stay on this Mac unless you delete them, too.")
        : tr("They\u2019re taken off the list. The files stay on this Mac unless you delete them, too."))));
    m_ui->checkRemoveContent->setText(tr("Also delete the files"));
    QFont font = m_ui->checkRemoveContent->font();
    font.setItalic(false);
    m_ui->checkRemoveContent->setFont(font);
    setMinimumWidth(430);
#endif

    const auto nameButton = [this](const bool isWithFiles)
    {
        m_ui->buttonBox->button(QDialogButtonBox::Ok)->setText(isWithFiles ? tr("Remove and Delete Files") : tr("Remove"));
    };

    // Icons
    const QSize iconSize = Utils::Gui::largeIconSize();
    m_ui->labelWarning->setPixmap(UIThemeManager::instance()->getIcon(u"dialog-warning"_s).pixmap(iconSize));
    m_ui->labelWarning->setFixedWidth(iconSize.width());
    m_ui->rememberBtn->setIcon(UIThemeManager::instance()->getIcon(u"object-locked"_s));
    m_ui->rememberBtn->setIconSize(Utils::Gui::mediumIconSize());
#ifdef Q_OS_MACOS
    m_ui->labelWarning->setPixmap(QFileIconProvider().icon(QFileInfo(QCoreApplication::applicationDirPath() + u"/../.."_s)).pixmap(QSize(56, 56), devicePixelRatio()));
    m_ui->labelWarning->setFixedWidth(64);
    m_ui->labelWarning->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    // the choice first, then what makes it the usual one
    m_ui->horizontalLayout_2->removeWidget(m_ui->rememberBtn);
    m_ui->horizontalLayout_2->setContentsMargins(70, 2, 0, 6);
    m_ui->horizontalLayout_2->addStretch();
    m_ui->horizontalLayout_2->addWidget(m_ui->rememberBtn);
    m_ui->rememberBtn->setIcon({});
    m_ui->rememberBtn->setText(tr("Always Do This"));
    m_ui->rememberBtn->setToolButtonStyle(Qt::ToolButtonTextOnly);
#endif
    connect(m_ui->rememberBtn, &QCheckBox::clicked, this, [this]
    {
        Preferences::instance()->setRemoveTorrentContent(m_ui->checkRemoveContent->isChecked());
        m_ui->rememberBtn->setEnabled(false);
    });

    const bool removeTorrentContent = defaultDeleteFiles || Preferences::instance()->removeTorrentContent();
    m_ui->checkRemoveContent->setChecked(removeTorrentContent);
    connect(m_ui->checkRemoveContent, &QCheckBox::clicked, this, [this, nameButton]
    {
        const bool removeTorrentContent = m_ui->checkRemoveContent->isChecked();
        m_ui->rememberBtn->setEnabled(removeTorrentContent != Preferences::instance()->removeTorrentContent());
        nameButton(removeTorrentContent);
    });
    nameButton(removeTorrentContent);
    m_ui->buttonBox->button(QDialogButtonBox::Cancel)->setFocus();

    connect(m_ui->buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_ui->buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

DeletionConfirmationDialog::~DeletionConfirmationDialog()
{
    delete m_ui;
}

bool DeletionConfirmationDialog::isRemoveContentSelected() const
{
    return m_ui->checkRemoveContent->isChecked();
}
