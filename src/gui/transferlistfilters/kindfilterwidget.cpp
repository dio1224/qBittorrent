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

#include "kindfilterwidget.h"

#include <array>
#include <chrono>

#include <QMenu>
#include <QTimer>

#include "base/bittorrent/session.h"
#include "base/global.h"
#include "gui/transferlistwidget.h"
#include "torrentkinds.h"

using namespace std::chrono_literals;

KindFilterWidget::KindFilterWidget(QWidget *parent, TransferListWidget *transferList)
    : BaseFilterWidget(parent, transferList)
    , m_countTimer {new QTimer(this)}
{
    for (int i = 0; i <= TorrentKinds::COUNT; ++i)
        addItem(QString());
    m_countTimer->setSingleShot(true);
    m_countTimer->setInterval(50ms);
    connect(m_countTimer, &QTimer::timeout, this, &KindFilterWidget::updateCounts);
    connect(TorrentKinds::instance(), &TorrentKinds::changed, m_countTimer, qOverload<>(&QTimer::start));
    connect(BitTorrent::Session::instance(), &BitTorrent::Session::torrentAdded, m_countTimer, qOverload<>(&QTimer::start));
    // one of them may have been renamed
    connect(BitTorrent::Session::instance(), &BitTorrent::Session::torrentsUpdated, this, [this]
    {
        if (!m_countTimer->isActive())
            m_countTimer->start();
    });
    updateCounts();
    setCurrentRow(0, QItemSelectionModel::SelectCurrent);
}

void KindFilterWidget::updateCounts()
{
    std::array<int, TorrentKinds::COUNT> counts {};
    const QList<BitTorrent::Torrent *> torrents = BitTorrent::Session::instance()->torrents();
    for (const BitTorrent::Torrent *torrent : torrents)
        ++counts[TorrentKinds::instance()->of(torrent)];
    item(0)->setText(tr("All (%1)").arg(torrents.size()));
    bool isOther = false;
    for (int i = 0; i < TorrentKinds::COUNT; ++i)
    {
        const QString text = u"%1 (%2)"_s.arg(TorrentKinds::nameOf(static_cast<TorrentKinds::Kind>(i)), QString::number(counts[i]));
        if (text == item(i + 1)->text())
            continue;
        item(i + 1)->setText(text);
        isOther = true;
    }
    // what's shown may belong somewhere else now
    if (isOther && (currentRow() > 0))
        applyFilter(currentRow());
}

void KindFilterWidget::showMenu()
{
    auto *menu = new QMenu(this);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addAction(tr("Resume All of These"), transferList(), &TransferListWidget::startVisibleTorrents);
    menu->addAction(tr("Pause All of These"), transferList(), &TransferListWidget::stopVisibleTorrents);
    menu->addSeparator();
    menu->addAction(tr("Remove All of These\u2026"), transferList(), &TransferListWidget::deleteVisibleTorrents);
    menu->popup(QCursor::pos());
}

void KindFilterWidget::applyFilter(const int row)
{
    transferList()->applyKindFilter(row - 1);
}

void KindFilterWidget::handleTorrentsLoaded([[maybe_unused]] const QList<BitTorrent::Torrent *> &torrents)
{
    m_countTimer->start();
}

void KindFilterWidget::torrentAboutToBeDeleted([[maybe_unused]] BitTorrent::Torrent *torrent)
{
    m_countTimer->start();
}
