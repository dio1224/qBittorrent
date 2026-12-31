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

#include "storage.h"

#include <chrono>
#include <sys/mount.h>

#import <Foundation/Foundation.h>

#include <QHelpEvent>
#include <QJsonObject>
#include <QPainter>
#include <QThreadPool>
#include <QTimer>
#include <QToolTip>

#include "base/bittorrent/session.h"
#include "base/global.h"
#include "base/phonecontrol.h"
#include "base/utils/misc.h"
#include "gui/search/naslibrary.h"
#include "shellstyle.h"

using namespace std::chrono_literals;

namespace
{
    const int ROW = 36;

    Storage::Disk measure(const QString &which, const QString &path)
    {
        Storage::Disk disk {.id = which};
        if (which == u"mac")
        {
            // like the Finder, with what macOS clears away by itself when it's needed
            @autoreleasepool
            {
                NSURL *url = [NSURL fileURLWithPath:path.toNSString()];
                NSDictionary<NSURLResourceKey, id> *values = [url resourceValuesForKeys:@[NSURLVolumeAvailableCapacityForImportantUsageKey, NSURLVolumeAvailableCapacityKey, NSURLVolumeTotalCapacityKey] error:nil];
                disk.now = [values[NSURLVolumeAvailableCapacityKey] longLongValue];
                disk.free = std::max<qint64>([values[NSURLVolumeAvailableCapacityForImportantUsageKey] longLongValue], disk.now);
                disk.total = [values[NSURLVolumeTotalCapacityKey] longLongValue];
            }
        }
        else
        {
            struct statfs info {};
            if (::statfs(path.toUtf8().constData(), &info) == 0)
            {
                disk.free = static_cast<qint64>(info.f_bavail) * info.f_bsize;
                disk.total = static_cast<qint64>(info.f_blocks) * info.f_bsize;
                disk.now = disk.free;
            }
        }
        // a hundred MB more or less changes nothing one sees
        const qint64 step = 100'000'000;
        disk.free = disk.free / step * step;
        disk.now = disk.now / step * step;
        return disk;
    }

    // "740 GB", "8.4 TB"
    QString brief(const qint64 bytes)
    {
        return Utils::Misc::friendlyUnit(bytes, false, ((bytes >= 1'000'000'000'000) ? 1 : 0));
    }
}

QString Storage::Disk::name() const
{
    return (id == u"mac") ? tr("Mac") : tr("NAS");
}

double Storage::Disk::used() const
{
    return (total > 0) ? std::clamp((1 - (static_cast<double>(free) / static_cast<double>(total))), 0.0, 1.0) : 0;
}

bool Storage::Disk::isLow() const
{
    return (free < 100'000'000'000) || (static_cast<double>(free) < (0.05 * static_cast<double>(total)));
}

QString Storage::Disk::rest() const
{
    return ((free - now) > 20'000'000'000) ? tr("%1 of it is empty now. macOS clears the rest when it's needed.").arg(brief(now)) : QString();
}

Storage *Storage::instance()
{
    static Storage *storage = new Storage;
    return storage;
}

Storage::Storage()
    : QObject(BitTorrent::Session::instance())
{
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &Storage::look);
    timer->start(15s);
    look();
    PhoneControl::setRoomHandler([this] { return toJson(); });
}

QList<Storage::Disk> Storage::disks() const
{
    return m_disks;
}

QJsonArray Storage::toJson() const
{
    QJsonArray list;
    for (const Disk &disk : m_disks)
        list.append(QJsonObject {{u"k"_s, disk.id}, {u"free"_s, disk.free}, {u"total"_s, disk.total}, {u"low"_s, disk.isLow()}, {u"rest"_s, disk.rest()}});
    return list;
}

void Storage::look()
{
    ask(u"mac"_s, BitTorrent::Session::instance()->savePath().data());
    const QStringList folders = NasLibrary::instance()->folders();
    if (!folders.isEmpty())
        ask(u"nas"_s, folders.first());
    else
        take(u"nas"_s, {});
}

void Storage::ask(const QString &id, const QString &path)
{
    if (m_waiting.contains(id))
        return;
    m_waiting.insert(id);
    QThreadPool::globalInstance()->start([this, id, path]
    {
        const Disk disk = measure(id, path);
        QMetaObject::invokeMethod(this, [this, id, disk]
        {
            m_waiting.remove(id);
            take(id, disk);
        }, Qt::QueuedConnection);
    });
}

void Storage::take(const QString &id, const Disk &disk)
{
    QList<Disk> disks = m_disks;
    disks.removeIf([&id](const Disk &one) { return one.id == id; });
    if (disk.total > 0)
        disks.append(disk);
    std::ranges::sort(disks, {}, &Disk::id);
    if (disks == m_disks)
        return;
    m_disks = disks;
    emit changed();
}

// ---- The bars

StorageBars::StorageBars(QWidget *parent)
    : QWidget(parent)
{
    connect(Storage::instance(), &Storage::changed, this, [this]
    {
        const int count = static_cast<int>(Storage::instance()->disks().size());
        if (count != m_count)
        {
            m_count = count;
            emit heightChanged();
        }
        update();
    });
    m_count = static_cast<int>(Storage::instance()->disks().size());
}

int StorageBars::neededHeight() const
{
    return (m_count > 0) ? ((m_count * ROW) + 10) : 0;
}

bool StorageBars::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip)
    {
        const auto *help = static_cast<QHelpEvent *>(event);
        const QList<Storage::Disk> disks = Storage::instance()->disks();
        const int at = (help->pos().y() - 8) / ROW;
        QString text;
        if ((at >= 0) && (at < disks.size()))
        {
            const Storage::Disk &disk = disks[at];
            text = ((disk.id == u"mac") ? tr("%1 of %2 free on this Mac.") : tr("%1 of %2 free on the NAS.")).arg(brief(disk.free), brief(disk.total));
            if (!disk.rest().isEmpty())
                text += u' ' + disk.rest();
        }
        QToolTip::showText(help->globalPos(), text, this);
        return true;
    }
    return QWidget::event(event);
}

void StorageBars::paintEvent(QPaintEvent *)
{
    QPainter painter {this};
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(QRectF(16, 0, (width() - 32), 0.5), Shell::line(palette()));
    double y = 8;
    for (const Storage::Disk &disk : Storage::instance()->disks())
    {
        const QRectF row {16, y, (width() - 32.0), 17};
        painter.setFont(Shell::font(11.5, QFont::Medium));
        painter.setPen(Shell::ink(palette()));
        painter.drawText(row, (Qt::AlignLeft | Qt::AlignVCenter), disk.name());
        painter.setFont(Shell::figures(Shell::font(11)));
        const QColor low = Shell::isDark(palette()) ? QColor(0xFF, 0xA6, 0x3D) : QColor(0xB4, 0x5A, 0x00);
        painter.setPen(disk.isLow() ? low : Shell::quiet(palette()));
        painter.drawText(row, (Qt::AlignRight | Qt::AlignVCenter), tr("%1 free").arg(brief(disk.free)));
        const QRectF track {16, (y + 20), (width() - 32.0), 4};
        painter.setPen(Qt::NoPen);
        painter.setBrush(Shell::faded(Shell::ink(palette()), 0.13));
        painter.drawRoundedRect(track, 2, 2);
        painter.setBrush(disk.isLow() ? low : Shell::accent(palette()));
        painter.drawRoundedRect(QRectF(track.left(), track.top(), std::max(4.0, (track.width() * disk.used())), track.height()), 2, 2);
        y += ROW;
    }
}
