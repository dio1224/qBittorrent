/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2025  Vladimir Golovnev <glassez@yandex.ru>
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

#include "transferlistdelegate.h"

#include <cmath>

#include <QModelIndex>
#include <QPainter>

#include "base/preferences.h"
#include "base/types.h"
#include "base/unicodestrings.h"
#include "base/utils/misc.h"
#include "gui/pictures/picturelist.h"
#include "gui/pictures/picturerow.h"
#include "gui/pictures/pictures.h"
#include "transferlistmodel.h"

namespace
{
    bool isResting(const BitTorrent::TorrentState state)
    {
        using BitTorrent::TorrentState;
        switch (state)
        {
        case TorrentState::Downloading:
        case TorrentState::ForcedDownloading:
        case TorrentState::Uploading:
        case TorrentState::ForcedUploading:
        case TorrentState::StalledUploading:
        case TorrentState::CheckingDownloading:
        case TorrentState::CheckingUploading:
        case TorrentState::Moving:
            return false;
        default:
            return true;
        }
    }
}

TransferListDelegate::TransferListDelegate(QObject *parent)
    : QStyledItemDelegate(parent)
{
}

void TransferListDelegate::setPictures(const PictureList *pictures)
{
    m_pictures = pictures;
}

QSize TransferListDelegate::sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    if (m_pictures && Pictures::instance()->isEnabled())
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        if (index.column() == TransferListModel::TR_NAME)
            size.rwidth() += m_pictures->box().width() + 16;
        size.setHeight(PictureRow::height(m_pictures->box()));
        return size;
    }

    // Reimplementing sizeHint() because the 'name' column contains text+icon.
    // When that WHOLE column goes out of view(eg user scrolls horizontally)
    // the rows shrink if the text's height is smaller than the icon's height.
    // This happens because icon from the 'name' column is no longer drawn.

    if (m_nameColHeight == -1)
    {
        const QModelIndex nameColumn = index.sibling(index.row(), TransferListModel::TR_NAME);
        m_nameColHeight = QStyledItemDelegate::sizeHint(option, nameColumn).height();
    }

    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(std::max(m_nameColHeight, size.height()));
    return size;
}

void TransferListDelegate::paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    switch (index.column())
    {
    case TransferListModel::TR_PROGRESS:
        {
            using namespace BitTorrent;

            const auto isEnableState = [](const TorrentState state) -> bool
            {
                switch (state)
                {
                case TorrentState::Error:
                case TorrentState::StoppedDownloading:
                case TorrentState::Unknown:
                    return false;
                default:
                    return true;
                }
            };

            const int progress = static_cast<int>(index.data(TransferListModel::UnderlyingDataRole).toReal());

            const QModelIndex statusIndex = index.siblingAtColumn(TransferListModel::TR_STATUS);
            const auto torrentState = statusIndex.data(TransferListModel::UnderlyingDataRole).value<TorrentState>();

            QStyleOptionViewItem customOption {option};
            customOption.state.setFlag(QStyle::State_Enabled, isEnableState(torrentState));

            if (m_pictures && Pictures::instance()->isEnabled())
            {
                initStyleOption(&customOption, index);
                PictureRow::paintProgress(painter, customOption, (index.data(TransferListModel::UnderlyingDataRole).toReal() / 100), index.data().toString()
                    , isResting(torrentState), index.data(Qt::ForegroundRole).value<QColor>());
                break;
            }

            const QColor color = Preferences::instance()->getProgressBarFollowsTextColor() ? index.data(Qt::ForegroundRole).value<QColor>() : QColor();

            m_progressBarPainter.paint(painter, customOption, index.data().toString(), progress, color);
        }
        break;
    case TransferListModel::TR_NAME:
        if (m_pictures && Pictures::instance()->isEnabled())
        {
            paintName(painter, option, index);
            break;
        }
        [[fallthrough]];
    default:
        QStyledItemDelegate::paint(painter, option, index);
        break;
    }
}

PictureRow::Content TransferListDelegate::contentOf(const QModelIndex &index, QStringList &detail)
{
    using BitTorrent::TorrentState;
    const auto value = [&index](const int column) { return index.siblingAtColumn(column).data(TransferListModel::UnderlyingDataRole); };
    const auto state = value(TransferListModel::TR_STATUS).value<TorrentState>();
    const double progress = value(TransferListModel::TR_PROGRESS).toDouble() / 100;
    const auto size = value(TransferListModel::TR_SIZE).toLongLong();
    const auto speed = value(TransferListModel::TR_DLSPEED).toLongLong();
    const auto eta = value(TransferListModel::TR_ETA).toLongLong();
    const QString stateText = index.siblingAtColumn(TransferListModel::TR_STATUS).data().toString();
    const QString sizeText = Utils::Misc::friendlyUnit(size);

    PictureRow::Content content;
    content.title = index.siblingAtColumn(TransferListModel::TR_NAME).data().toString();
    content.kind = PictureRow::kindOf(content.title);
    content.isResting = isResting(state);
    content.color = index.data(Qt::ForegroundRole).value<QColor>();
    if (progress < 1)
    {
        if (size > 0)
        {
            content.progress = progress;
            // no "100%" while something is still missing
            const double percent = std::floor(progress * 1000) / 10;
            detail.append(tr("%1% of %2", "43% of 8.2 GB").arg(QString::number(percent, 'f', ((percent > 99) ? 1 : 0)), sizeText));
        }
        if ((state == TorrentState::Downloading) || (state == TorrentState::ForcedDownloading))
        {
            detail.append(Utils::Misc::friendlyUnit(speed, true));
            if ((eta > 0) && (eta < MAX_ETA))
                detail.append(tr("%1 left").arg(Utils::Misc::userFriendlyDuration(eta)));
        }
        else
        {
            detail.append(stateText);
        }
    }
    else
    {
        detail = {sizeText, stateText};
    }
    return content;
}

void TransferListDelegate::paintName(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    QStyleOptionViewItem own {option};
    initStyleOption(&own, index);
    QStringList detail;
    PictureRow::Content content = contentOf(index, detail);
    content.mark = own.icon;
    content.detail = detail.join(u" \u00B7 "_s);
    m_pictures->fill(content, index, painter->device()->devicePixelRatioF());
    PictureRow::paint(painter, own, content);
}
