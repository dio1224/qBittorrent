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
#include "picturerow.h"

#include <algorithm>

#include <QApplication>
#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QTextLayout>

#include "base/global.h"
#include "gui/shell/shellstyle.h"

namespace
{
    const int MARGIN = 5;
    const int LEFT = 13;        // the selection begins a little before the picture
    const int GAP = 10;

    QColor withAlpha(QColor color, const double alpha)
    {
        color.setAlphaF(static_cast<float>(color.alphaF() * alpha));
        return color;
    }

    QColor textColor(const QStyleOptionViewItem &option)
    {
        const QPalette::ColorGroup group = !option.state.testFlag(QStyle::State_Enabled) ? QPalette::Disabled
            : option.state.testFlag(QStyle::State_Active) ? QPalette::Active : QPalette::Inactive;
        return option.palette.color(group, (option.state.testFlag(QStyle::State_Selected) ? QPalette::HighlightedText : QPalette::Text));
    }

    // White on the color of a selected row
    QIcon::Mode markMode(const QStyleOptionViewItem &option)
    {
        return (option.state.testFlag(QStyle::State_Selected) && option.state.testFlag(QStyle::State_Active)) ? QIcon::Selected : QIcon::Normal;
    }

    QColor barColor(const QStyleOptionViewItem &option)
    {
        // on the color of a selected row only its own text can be told apart
        return option.state.testFlag(QStyle::State_Selected) ? withAlpha(textColor(option), 0.9) : PictureRow::BAR;
    }

    // Two lines at most. Release names have no spaces, so they break anywhere
    void paintTitle(QPainter *painter, const QRect &rect, const QFont &font, const QString &text, const int lines)
    {
        const QFontMetrics metrics {font};
        QString shown = text;
        // dots and underscores are where a release name can break
        shown.replace(u'.', u".\u200B"_s).replace(u'_', u"_\u200B"_s);
        QTextLayout layout {shown, font};
        QTextOption wrap;
        wrap.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(wrap);
        layout.beginLayout();
        int from = 0;
        QStringList result;
        while (result.size() < lines)
        {
            QTextLine line = layout.createLine();
            if (!line.isValid())
                break;
            line.setLineWidth(rect.width());
            const bool isLast = (result.size() == (lines - 1));
            result.append(isLast ? metrics.elidedText(shown.mid(from).remove(u'\u200B'), Qt::ElideMiddle, rect.width())
                : shown.mid(from, line.textLength()).remove(u'\u200B').trimmed());
            from += line.textLength();
        }
        layout.endLayout();

        painter->setFont(font);
        int y = rect.top() + ((rect.height() - (metrics.height() * static_cast<int>(result.size()))) / 2) + metrics.ascent();
        for (const QString &line : asConst(result))
        {
            painter->drawText(rect.left(), y, line);
            y += metrics.height();
        }
    }
}

QSize PictureRow::boxOf(const int width)
{
    return {width, qRound(width * static_cast<double>(BOX.height()) / BOX.width())};
}

int PictureRow::height(const QSize &box)
{
    return box.height() + (2 * ((box.height() < 34) ? 3 : MARGIN));
}

QRect PictureRow::pictureRect(const QRect &cell, const QSize &box)
{
    return {QPoint((cell.left() + LEFT), (cell.top() + ((cell.height() - box.height()) / 2))), box};
}

void PictureRow::paintKind(QPainter *painter, const QRect &rect, const Kind kind, const QColor &color)
{
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing);
    painter->translate(rect.center().x() + 0.5, rect.center().y() + 0.5);
    QPen pen {color, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin};
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    switch (kind)
    {
    case Kind::Video:
        {
            painter->drawRoundedRect(QRectF(-10, -7.5, 20, 15), 3, 3);
            QPainterPath play;
            play.moveTo(-2.6, -3.6);
            play.lineTo(4, 0);
            play.lineTo(-2.6, 3.6);
            play.closeSubpath();
            painter->fillPath(play, color);
        }
        break;
    case Kind::Music:
        {
            QPainterPath note;
            note.setFillRule(Qt::WindingFill);
            note.addEllipse(QPointF(-6.0, 6.2), 3.0, 2.5);
            note.addEllipse(QPointF(4.0, 4.2), 3.0, 2.5);
            QPainterPath stems;
            stems.addPolygon(QPolygonF {{-4.0, 6.0}, {-4.0, -7.0}, {6.0, -9.0}, {6.0, 4.0}});
            painter->fillPath(note.united(QPainterPathStroker(pen).createStroke(stems)), color);
        }
        break;
    case Kind::Game:
        painter->drawRoundedRect(QRectF(-11, -6, 22, 12), 5.5, 5.5);
        painter->drawLine(QPointF(-7.5, 0), QPointF(-3.5, 0));
        painter->drawLine(QPointF(-5.5, -2), QPointF(-5.5, 2));
        painter->setBrush(color);
        painter->drawEllipse(QPointF(4.2, 1.4), 0.7, 0.7);
        painter->drawEllipse(QPointF(7.2, -1.4), 0.7, 0.7);
        break;
    case Kind::Book:
        painter->drawRoundedRect(QRectF(-7, -9, 14, 18), 2, 2);
        painter->drawLine(QPointF(-3.6, -9), QPointF(-3.6, 9));
        break;
    case Kind::Other:
        {
            QPainterPath page;
            page.moveTo(-7, -9);
            page.lineTo(2.5, -9);
            page.lineTo(7, -4.5);
            page.lineTo(7, 9);
            page.lineTo(-7, 9);
            page.closeSubpath();
            painter->drawPath(page);
            painter->drawPolyline(QPolygonF {{2.5, -9.0}, {2.5, -4.5}, {7.0, -4.5}});
        }
        break;
    }
    painter->restore();
}

void PictureRow::paint(QPainter *painter, const QStyleOptionViewItem &option, const Content &content)
{
    // the row's own background, selection and focus
    QStyleOptionViewItem plain {option};
    plain.text.clear();
    plain.icon = {};
    plain.features &= ~(QStyleOptionViewItem::HasDisplay | QStyleOptionViewItem::HasDecoration);
    const QStyle *style = option.widget ? option.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &plain, painter, option.widget);

    painter->save();
    painter->setClipRect(option.rect);
    painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);

    const QColor ink = textColor(option);
    const QRect box = pictureRect(option.rect, content.box);
    const double round = std::clamp((box.width() / 12.0), 3.0, 10.0);
    if (content.picture.isNull())
    {
        QPainterPath frame;
        frame.addRoundedRect(QRectF(box), round, round);
        painter->fillPath(frame, withAlpha(ink, 0.07));
        paintKind(painter, box, content.kind, withAlpha(ink, 0.38));
    }
    else
    {
        const auto placeOf = [&box](const QPixmap &picture)
        {
            const QSize size = picture.deviceIndependentSize().toSize().scaled(box.size(), Qt::KeepAspectRatio);
            return QRect(QPoint((box.left() + ((box.width() - size.width()) / 2)), (box.top() + ((box.height() - size.height()) / 2))), size);
        };
        const bool isMoving = content.moved > 0;
        const QRect place = isMoving ? box : placeOf(content.picture);
        QPainterPath frame;
        frame.addRoundedRect(QRectF(place), round, round);
        painter->save();
        painter->setClipPath(frame, Qt::IntersectClip);
        if (isMoving)
        {
            painter->fillPath(frame, withAlpha(ink, 0.07));
            const int by = qRound(content.moved * (box.width() + 6));
            painter->drawPixmap(placeOf(content.picture).translated(-by, 0), content.picture);
            if (!content.next.isNull())
                painter->drawPixmap(placeOf(content.next).translated((box.width() + 6 - by), 0), content.next);
        }
        else
        {
            painter->drawPixmap(place, content.picture);
        }
        painter->restore();
        painter->setPen(QPen(QColor(127, 127, 127, 70), 1));
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(frame);

        if ((content.count > 1) && (box.width() >= 56))
        {
            QFont small = option.font;
            small.setPointSizeF(std::max(8.0, (option.font.pointSizeF() - 3.5)));
            small.setWeight(QFont::Medium);
            const QString text = u"%1/%2"_s.arg(QString::number(content.current + 1), QString::number(content.count));
            const QFontMetrics metrics {small};
            const QRectF badge {(place.right() - metrics.horizontalAdvance(text) - 8.0), (place.bottom() - metrics.height() - 1.0), (metrics.horizontalAdvance(text) + 7.0), static_cast<qreal>(metrics.height())};
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(18, 18, 18, 185));
            painter->drawRoundedRect(badge, 3.5, 3.5);
            painter->setPen(QColor(245, 245, 245));
            painter->setFont(small);
            painter->drawText(badge, Qt::AlignCenter, text);
        }
    }

    if (!content.mark.isNull() && content.detail.isEmpty())
    {
        const QRect corner {(box.left() + 2), (box.top() + 2), 17, 17};
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(18, 18, 18, 150));
        painter->drawRoundedRect(corner, 4, 4);
        content.mark.paint(painter, corner.adjusted(2, 2, -2, -2));
    }

    if (!content.flag.isEmpty() && (box.width() >= 40))
    {
        QFont small = option.font;
        small.setPointSizeF(std::max(8.0, (option.font.pointSizeF() - 3)));
        small.setWeight(QFont::DemiBold);
        const QFontMetrics metrics {small};
        const QRectF plate {(box.left() + 3.0), (box.top() + 3.0), (metrics.horizontalAdvance(content.flag) + 9.0), (metrics.height() + 1.0)};
        painter->setPen(Qt::NoPen);
        painter->setBrush(Shell::accentFill(option.palette));
        painter->drawRoundedRect(plate, 4, 4);
        painter->setPen(Qt::white);
        painter->setFont(small);
        painter->drawText(plate, Qt::AlignCenter, content.flag);
    }

    const int left = box.right() + GAP;
    const QRect words {QPoint(left, (option.rect.top() + 2)), QPoint((option.rect.right() - 6), (option.rect.bottom() - 2))};
    if (words.width() < 12)
    {
        painter->restore();
        return;
    }

    QFont titleFont = option.font;
    titleFont.setWeight(QFont::Medium);
    painter->setPen(ink);
    const int fitting = words.height() / QFontMetrics(titleFont).height();
    if (content.detail.isEmpty())
    {
        paintTitle(painter, words, titleFont, content.title, std::clamp(fitting, 1, ((box.height() > 90) ? 3 : 2)));
        painter->restore();
        return;
    }

    QFont detailFont = option.font;
    detailFont.setPointSizeF(std::max(9.0, (option.font.pointSizeF() - 1.5)));
    const QFontMetrics titleMetrics {titleFont};
    const QFontMetrics detailMetrics {detailFont};
    const bool hasBar = (content.progress >= 0) && (content.progress < 1);
    const int below = 2 + detailMetrics.height() + (hasBar ? 7 : 0);
    if ((titleMetrics.height() + below) > (words.height() + 4))
    {
        // room for one line: the name says the most
        QRect line = words;
        if (!content.mark.isNull())
        {
            const int side = std::min((detailMetrics.height() - 2), words.height());
            content.mark.paint(painter, QRect(words.left(), (words.top() + ((words.height() - side) / 2)), side, side), Qt::AlignCenter, markMode(option));
            line.setLeft(words.left() + side + 5);
        }
        paintTitle(painter, line, titleFont, content.title, 1);
        painter->restore();
        return;
    }
    // tall rows have room for a long name
    const int lines = std::clamp(((words.height() - below) / titleMetrics.height()), 1, ((box.height() > 60) ? 2 : 1));
    const int needed = ((lines > 1) && (titleMetrics.horizontalAdvance(content.title) > words.width())) ? 2 : 1;
    const int whole = (titleMetrics.height() * needed) + below;
    int y = words.top() + ((words.height() - whole) / 2);
    paintTitle(painter, QRect(words.left(), y, words.width(), (titleMetrics.height() * needed)), titleFont, content.title, needed);
    y += (titleMetrics.height() * needed) + 2;

    int x = words.left();
    if (!content.mark.isNull())
    {
        const int side = detailMetrics.height() - 2;
        content.mark.paint(painter, QRect(x, (y + 1), side, side), Qt::AlignCenter, markMode(option));
        x += side + 5;
    }
    painter->setFont(detailFont);
    painter->setPen(withAlpha(ink, 0.62));
    painter->drawText(QRect(x, y, (words.right() - x), detailMetrics.height()), (Qt::AlignLeft | Qt::AlignVCenter)
        , detailMetrics.elidedText(content.detail, Qt::ElideRight, (words.right() - x)));
    y += detailMetrics.height() + 4;

    if (hasBar)
    {
        const QRectF track {static_cast<qreal>(words.left()), static_cast<qreal>(y), static_cast<qreal>(words.width()), 3};
        painter->setPen(Qt::NoPen);
        painter->setBrush(withAlpha(ink, 0.13));
        painter->drawRoundedRect(track, 1.5, 1.5);
        painter->setBrush(barColor(option));
        painter->drawRoundedRect(QRectF(track.left(), track.top(), std::max(3.0, (track.width() * content.progress)), track.height()), 1.5, 1.5);
    }
    painter->restore();
}

namespace
{
    // The row behind it, and how dark what's written on it is. One that's paused is quieter, but can still be read
    QColor beginProgress(QPainter *painter, const QStyleOptionViewItem &option)
    {
        QStyleOptionViewItem plain {option};
        plain.text.clear();
        plain.features &= ~QStyleOptionViewItem::HasDisplay;
        const QStyle *style = option.widget ? option.widget->style() : QApplication::style();
        style->drawControl(QStyle::CE_ItemViewItem, &plain, painter, option.widget);
        painter->setClipRect(option.rect);
        painter->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
        QStyleOptionViewItem lively {option};
        lively.state |= QStyle::State_Enabled;
        return textColor(lively);
    }

    void paintTrack(QPainter *painter, const QStyleOptionViewItem &option, const QRectF &track, const double progress, const QColor &ink)
    {
        painter->setPen(Qt::NoPen);
        painter->setBrush(withAlpha(ink, 0.13));
        painter->drawRoundedRect(track, 2.5, 2.5);
        if (progress <= 0)
            return;
        painter->setBrush(option.state.testFlag(QStyle::State_Enabled) ? barColor(option) : withAlpha(ink, 0.45));
        painter->drawRoundedRect(QRectF(track.left(), track.top(), std::max(5.0, (track.width() * std::min(1.0, progress))), track.height()), 2.5, 2.5);
    }

    QColor inkOf(const QStyleOptionViewItem &option, const QColor &ink)
    {
        return option.state.testFlag(QStyle::State_Enabled) ? ink : withAlpha(ink, 0.62);
    }
}

void PictureRow::paintProgress(QPainter *painter, const QStyleOptionViewItem &option, const double progress, const QString &text)
{
    painter->save();
    const QColor ink = beginProgress(painter, option);
    const QFontMetrics metrics {option.font};
    const int whole = metrics.height() + 3 + 5;
    const QRect inner = option.rect.adjusted(6, 0, -6, 0);
    const int y = inner.top() + ((inner.height() - whole) / 2);
    painter->setPen(inkOf(option, ink));
    painter->setFont(option.font);
    painter->drawText(QRect(inner.left(), y, inner.width(), metrics.height()), (Qt::AlignLeft | Qt::AlignVCenter), text);
    paintTrack(painter, option, QRectF(inner.left(), (y + metrics.height() + 3), inner.width(), 5), progress, ink);
    painter->restore();
}

void PictureRow::paintBar(QPainter *painter, const QStyleOptionViewItem &option, const double progress, const QString &text)
{
    painter->save();
    const QColor ink = beginProgress(painter, option);
    const QRect inner = option.rect.adjusted(6, 0, -6, 0);
    const int wide = text.isEmpty() ? 0 : (QFontMetrics(option.font).horizontalAdvance(u"100.0%"_s) + 8);
    painter->setPen(inkOf(option, ink));
    painter->setFont(option.font);
    painter->drawText(inner, (Qt::AlignRight | Qt::AlignVCenter), text);
    if (inner.width() > (wide + 12))
        paintTrack(painter, option, QRectF(inner.left(), (inner.top() + ((inner.height() - 5) / 2.0)), (inner.width() - wide), 5), progress, ink);
    painter->restore();
}

PictureRow::Kind PictureRow::kindOf(const QString &name)
{
    static const QRegularExpression game {u"\\b(fitgirl|dodi|repack|gog|codex|skidrow|empress|nsp|xci|ps[345]|pc game|v\\d+\\.\\d+(\\.\\d+)* )\\b"_s, QRegularExpression::CaseInsensitiveOption};
    static const QRegularExpression video {u"(2160|1440|1080|720|576|480)[pi]|\\b(4k|uhd|bluray|blu-ray|bdrip|remux|web-?dl|web-?rip|hdtv|dvdrip|dvd|x26[45]|h\\.?26[45]|hevc|xvid|s\\d{1,2}e\\d{1,3}|season|mkv|mp4|avi)\\b"_s
        , QRegularExpression::CaseInsensitiveOption};
    static const QRegularExpression music {u"\\b(flac|mp3|aac|alac|320 ?kbps|\\d{3} ?kbps|lossless|discography|vinyl|ost|soundtrack|24bit|dsd)\\b"_s, QRegularExpression::CaseInsensitiveOption};
    static const QRegularExpression book {u"\\b(epub|mobi|azw3?|pdf|cbr|cbz|audiobook|ebook|comic|manga)\\b"_s, QRegularExpression::CaseInsensitiveOption};
    if (video.match(name).hasMatch())
        return Kind::Video;
    if (music.match(name).hasMatch())
        return Kind::Music;
    if (book.match(name).hasMatch())
        return Kind::Book;
    if (game.match(name).hasMatch())
        return Kind::Game;
    return Kind::Other;
}
