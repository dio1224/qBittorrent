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

#include <QColor>
#include <QFont>
#include <QProxyStyle>

class QPalette;
class QStyleOptionTab;
class QStyleOptionViewItem;

// The colors and measures that everything drawn here shares. They come from the system, so light, dark and more contrast follow
namespace Shell
{
    const int BAR_HEIGHT = 52;          // of the toolbar
    const int ROW_RADIUS = 8;
    const int BOX_RADIUS = 12;

    QColor faded(QColor color, double alpha);
    bool isDark(const QPalette &palette);

    // The sheet a sidebar lies on, over the window
    void paintPanel(QPainter *painter, const QRectF &rect, const QPalette &palette);
    QColor ink(const QPalette &palette);
    QColor quiet(const QPalette &palette);      // what's less important
    QColor faint(const QPalette &palette);
    QColor line(const QPalette &palette);
    QColor fill(const QPalette &palette);       // a button at rest, the ground of a field
    QColor accent(const QPalette &palette);     // Sugarclick's blue: symbols, words that lead somewhere
    QColor accentFill(const QPalette &palette); // and under white words: what's chosen, the main button
    QColor sidebar(const QPalette &palette);
    QColor box(const QPalette &palette);        // a group in a form
    QColor content(const QPalette &palette);    // under lists and pictures

    QFont font(double points, int weight = QFont::Normal);
    QFont figures(QFont font);                  // all as wide as each other
}

// Qt's own controls the way the system draws them today: rounded selections, quiet headers, no frames around lists
class ShellStyle final : public QProxyStyle
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ShellStyle)

public:
    ShellStyle();

    static void install();

    using QProxyStyle::polish;
    void polish(QPalette &palette) override;
    QPalette standardPalette() const override;

    void polish(QWidget *widget) override;
    void unpolish(QWidget *widget) override;
    int pixelMetric(PixelMetric metric, const QStyleOption *option = nullptr, const QWidget *widget = nullptr) const override;
    int styleHint(StyleHint hint, const QStyleOption *option = nullptr, const QWidget *widget = nullptr, QStyleHintReturn *returned = nullptr) const override;
    QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size, const QWidget *widget = nullptr) const override;
    QRect subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget = nullptr) const override;
    QRect subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl part, const QWidget *widget = nullptr) const override;
    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget = nullptr) const override;
    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget = nullptr) const override;
    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option, QPainter *painter, const QWidget *widget = nullptr) const override;

private:
    void drawRow(const QStyleOptionViewItem &option, QPainter *painter, const QWidget *widget) const;
    void drawTab(const QStyleOptionTab &option, QPainter *painter, const QWidget *widget) const;
};
