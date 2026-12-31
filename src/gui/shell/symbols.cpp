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

#include "symbols.h"

#include <algorithm>

#include <QGuiApplication>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPalette>
#include <QPixmap>

#include "base/global.h"

#include "shellstyle.h"

#ifdef Q_OS_MACOS
#include "gui/macutilities.h"
#endif

namespace
{
    QPixmap pixmapOf(const QString &name, const qreal points, const int weight, const QColor &color, const qreal ratio)
    {
#ifdef Q_OS_MACOS
        return MacUtils::symbol(name, points, weight, color, ratio);
#else
        Q_UNUSED(name)
        Q_UNUSED(points)
        Q_UNUSED(weight)
        Q_UNUSED(color)
        Q_UNUSED(ratio)
        return {};
#endif
    }

    class SymbolEngine final : public QIconEngine
    {
    public:
        SymbolEngine(const QString &name, const Symbols::Tint tint, const int weight)
            : m_name {name}
            , m_tint {tint}
            , m_weight {weight}
        {
        }

        void paint(QPainter *painter, const QRect &rect, const QIcon::Mode mode, const QIcon::State state) override
        {
            Q_UNUSED(state)
            const QPalette palette = QGuiApplication::palette();
            QColor color = (mode == QIcon::Selected) ? QColor(Qt::white) : Symbols::color(m_tint, palette);
            if (mode == QIcon::Disabled)
                color.setAlphaF(color.alphaF() * 0.35F);
            // a letter of 13 points goes with a picture of 16
            Symbols::paint(painter, rect, m_name, (std::min(rect.width(), rect.height()) * 0.82), color, m_weight);
        }

        QPixmap pixmap(const QSize &size, const QIcon::Mode mode, const QIcon::State state) override
        {
            return scaledPixmap(size, mode, state, 1);
        }

        QPixmap scaledPixmap(const QSize &size, const QIcon::Mode mode, const QIcon::State state, const qreal scale) override
        {
            QPixmap pixmap {size};
            pixmap.setDevicePixelRatio(scale);
            pixmap.fill(Qt::transparent);
            QPainter painter {&pixmap};
            paint(&painter, QRect(QPoint(0, 0), (QSizeF(size) / scale).toSize()), mode, state);
            return pixmap;
        }

        QIconEngine *clone() const override
        {
            return new SymbolEngine(m_name, m_tint, m_weight);
        }

        QString key() const override { return u"symbol"_s; }
        QString iconName() override { return m_name; }
        bool isNull() override { return false; }

    private:
        QString m_name;
        Symbols::Tint m_tint;
        int m_weight = 500;
    };

    struct Entry
    {
        QString name;
        Symbols::Tint tint = Symbols::Tint::Label;
    };

    const QHash<QString, Entry> &themeSymbols()
    {
        using enum Symbols::Tint;
        static const QHash<QString, Entry> symbols {
            {u"application-exit"_s, {u"power"_s}},
            {u"application-rss"_s, {u"dot.radiowaves.up.forward"_s}},
            {u"application-url"_s, {u"globe"_s}},
            {u"browser-cookies"_s, {u"key.horizontal"_s}},
            {u"chart-line"_s, {u"chart.xyaxis.line"_s}},
            {u"checked-completed"_s, {u"checkmark.circle.fill"_s, Green}},
            {u"configure"_s, {u"gearshape"_s}},
            {u"connected"_s, {u"network"_s, Green}},
            {u"dialog-warning"_s, {u"exclamationmark.triangle.fill"_s, Yellow}},
            {u"directory"_s, {u"folder"_s}},
            {u"disconnected"_s, {u"network.slash"_s, Red}},
            {u"download"_s, {u"arrow.down"_s}},
            {u"downloading"_s, {u"arrow.down.circle.fill"_s, Accent}},
            {u"edit-clear"_s, {u"trash"_s}},
            {u"edit-copy"_s, {u"document.on.document"_s}},
            {u"edit-find"_s, {u"magnifyingglass"_s}},
            {u"edit-rename"_s, {u"pencil"_s}},
            {u"error"_s, {u"exclamationmark.circle.fill"_s, Red}},
            {u"fileicon"_s, {u"document"_s}},
            {u"filter-active"_s, {u"bolt.circle.fill"_s, Accent}},
            {u"filter-all"_s, {u"tray.full"_s, Accent}},
            {u"filter-inactive"_s, {u"moon.zzz"_s, Gray}},
            {u"filter-stalled"_s, {u"hourglass"_s, Orange}},
            {u"firewalled"_s, {u"network"_s, Orange}},
            {u"folder-documents"_s, {u"folder"_s}},
            {u"folder-new"_s, {u"folder.badge.plus"_s}},
            {u"folder-remote"_s, {u"tray.full"_s}},
            {u"force-recheck"_s, {u"arrow.trianglehead.2.clockwise"_s}},
            {u"go-bottom"_s, {u"arrow.down.to.line"_s}},
            {u"go-down"_s, {u"arrow.down"_s}},
            {u"go-top"_s, {u"arrow.up.to.line"_s}},
            {u"go-up"_s, {u"arrow.up"_s}},
            {u"hash"_s, {u"number"_s}},
            {u"help-about"_s, {u"info.circle"_s}},
            {u"help-contents"_s, {u"questionmark.circle"_s}},
            {u"insert-link"_s, {u"link.badge.plus"_s}},
            {u"ip-blocked"_s, {u"nosign"_s}},
            {u"list-add"_s, {u"plus"_s}},
            {u"list-remove"_s, {u"trash"_s}},
            {u"loading"_s, {u"ellipsis"_s}},
            {u"mail-inbox"_s, {u"envelope.open"_s}},
            {u"name"_s, {u"textformat"_s}},
            {u"network-connect"_s, {u"network"_s}},
            {u"network-server"_s, {u"server.rack"_s}},
            {u"object-locked"_s, {u"lock"_s}},
            {u"pause-session"_s, {u"pause"_s}},
            {u"paused"_s, {u"pause.circle.fill"_s, Gray}},
            {u"peers"_s, {u"person.2"_s}},
            {u"peers-add"_s, {u"person.badge.plus"_s}},
            {u"peers-remove"_s, {u"person.badge.minus"_s}},
            {u"plugins"_s, {u"puzzlepiece.extension"_s}},
            {u"preferences-advanced"_s, {u"wrench.and.screwdriver"_s}},
            {u"preferences-bittorrent"_s, {u"point.3.connected.trianglepath.dotted"_s}},
            {u"preferences-desktop"_s, {u"macwindow"_s}},
            {u"preferences-webui"_s, {u"safari"_s}},
            {u"queued"_s, {u"clock.fill"_s, Gray}},
            {u"ratio"_s, {u"percent"_s}},
            {u"reannounce"_s, {u"megaphone"_s}},
            {u"rss_read_article"_s, {u"circle"_s, Gray}},
            {u"rss_unread_article"_s, {u"circle.fill"_s, Accent}},
            {u"security-high"_s, {u"lock.shield"_s}},
            {u"security-low"_s, {u"lock.open"_s}},
            {u"set-location"_s, {u"folder.badge.gearshape"_s}},
            {u"slow"_s, {u"tortoise.fill"_s, Accent}},
            {u"slow_off"_s, {u"tortoise"_s}},
            {u"speedometer"_s, {u"gauge.with.dots.needle.67percent"_s}},
            {u"stalledDL"_s, {u"arrow.down.circle"_s, Orange}},
            {u"stalledUP"_s, {u"arrow.up.circle"_s, Orange}},
            {u"stopped"_s, {u"pause.circle.fill"_s, Gray}},
            {u"system-log-out"_s, {u"rectangle.portrait.and.arrow.right"_s}},
            {u"tags"_s, {u"tag"_s}},
            {u"task-complete"_s, {u"checkmark.circle"_s}},
            {u"task-reject"_s, {u"xmark.circle"_s}},
            {u"torrent-creator"_s, {u"document.badge.plus"_s}},
            {u"torrent-magnet"_s, {u"link"_s}},
            {u"torrent-start"_s, {u"play"_s}},
            {u"torrent-start-forced"_s, {u"forward"_s}},
            {u"torrent-stop"_s, {u"pause"_s}},
            {u"tracker-error"_s, {u"exclamationmark.icloud"_s, Red}},
            {u"tracker-warning"_s, {u"exclamationmark.icloud"_s, Orange}},
            {u"trackerless"_s, {u"icloud.slash"_s}},
            {u"trackers"_s, {u"antenna.radiowaves.left.and.right"_s}},
            {u"upload"_s, {u"arrow.up.circle.fill"_s, Green}}, {u"send-to-mediawright"_s, {u"arrow.up.forward.app"_s, Label}},
            {u"view-categories"_s, {u"square.grid.2x2"_s}},
            {u"view-preview"_s, {u"eye"_s}},
            {u"view-refresh"_s, {u"arrow.clockwise"_s}},
            {u"view-statistics"_s, {u"chart.bar"_s}},
            {u"wallet-open"_s, {u"heart"_s}}
        };
        return symbols;
    }
}

bool Symbols::areThere()
{
#ifdef Q_OS_MACOS
    return true;
#else
    return false;
#endif
}

QColor Symbols::color(const Tint tint, const QPalette &palette)
{
    QColor color = palette.color(QPalette::Active, QPalette::WindowText);
#ifdef Q_OS_MACOS
    const auto system = [](const char *name) { return MacUtils::systemColor(QString::fromLatin1(name)); };
    switch (tint)
    {
    case Tint::Label:
        break;
    case Tint::Secondary:
        color.setAlphaF(0.55F);
        break;
    case Tint::Accent:
        return Shell::accent(palette);
    case Tint::Red:
        return system("systemRedColor");
    case Tint::Orange:
        return system("systemOrangeColor");
    case Tint::Yellow:
        return system("systemYellowColor");
    case Tint::Green:
        return system("systemGreenColor");
    case Tint::Blue:
        return system("systemBlueColor");
    case Tint::Purple:
        return system("systemPurpleColor");
    case Tint::Gray:
        return system("systemGrayColor");
    case Tint::White:
        return Qt::white;
    }
#else
    Q_UNUSED(tint)
#endif
    return color;
}

QIcon Symbols::icon(const QString &name, const Tint tint, const int weight)
{
    QIcon icon {new SymbolEngine(name, tint, weight)};
    // native menus color it themselves then
    icon.setIsMask(tint == Tint::Label);
    return icon;
}

QIcon Symbols::ofTheme(const QString &iconId)
{
    const auto iter = themeSymbols().constFind(iconId);
    return (iter == themeSymbols().cend()) ? QIcon() : icon(iter->name, iter->tint);
}

void Symbols::paint(QPainter *painter, const QRectF &rect, const QString &name, const qreal points, const QColor &color, const int weight)
{
    const qreal ratio = painter->device() ? painter->device()->devicePixelRatio() : 2;
    const QPixmap pixmap = pixmapOf(name, points, weight, color, std::max(ratio, 1.0));
    if (pixmap.isNull())
        return;
    const QSizeF size = pixmap.deviceIndependentSize();
    // on whole pixels, or it gets soft
    const auto whole = [ratio](const qreal value) { return std::round(value * ratio) / ratio; };
    painter->drawPixmap(QPointF(whole(rect.center().x() - (size.width() / 2)), whole(rect.center().y() - (size.height() / 2))), pixmap);
}
