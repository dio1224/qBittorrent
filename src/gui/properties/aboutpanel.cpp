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

#include "aboutpanel.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <utility>

#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDesktopServices>
#include <QFontDatabase>
#include <QFrame>
#include <QGuiApplication>
#include <QHelpEvent>
#include <QImageReader>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QTextLayout>
#include <QThreadPool>
#include <QTimer>
#include <QToolTip>
#include <QUrl>
#include <QVariantAnimation>
#include <QVBoxLayout>

#include "base/bittorrent/session.h"
#include "base/bittorrent/torrent.h"
#include "base/global.h"
#include "gui/pictures/artstage.h"
#include "gui/pictures/pictures.h"
#include "gui/pictures/sample.h"
#include "gui/pictures/titles.h"
#include "gui/shell/motion.h"
#include "gui/tomediawright.h"
#include "aboutchoice.h"

#ifdef Q_OS_MACOS
#include "gui/macutilities.h"
#endif

using namespace std::chrono_literals;

namespace
{
    const int GAP = 22;
    const int COLUMN_GAP = 18;
    const int COLUMN_WIDTH = 168;
    const int LEAST_TEXT = 330;
    const int BUTTON_HEIGHT = 30;
    const int FACT_GAP = 11;
    const int PART_HEIGHT = 26;
    const int FIRST_SCORE = 100;            // places below that are the title and the names
    const int FACE = 26;            // how large somebody is
    const int FACE_ROW = 31;
    const QColor DARK {24, 25, 29};

    QFont fontOf(const qreal points, const QFont::Weight weight = QFont::Normal)
    {
        QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
        font.setPointSizeF(points);
        font.setWeight(weight);
        return font;
    }

    QFont figures(QFont font)
    {
        font.setFeature("tnum", 1);     // all as wide as each other
        return font;
    }

    QColor withAlpha(QColor color, const qreal alpha)
    {
        color.setAlphaF(static_cast<float>(alpha));
        return color;
    }

    QPixmap symbolOf(const QString &name, const qreal points, const QColor &color, const qreal ratio, const int weight = 500)
    {
#ifdef Q_OS_MACOS
        return MacUtils::symbol(name, points, weight, color, ratio);
#else
        Q_UNUSED(name) Q_UNUSED(points) Q_UNUSED(color) Q_UNUSED(ratio) Q_UNUSED(weight)
        return {};
#endif
    }

    bool isMotionReduced()
    {
#ifdef Q_OS_MACOS
        return MacUtils::isMotionReduced();
#else
        return false;
#endif
    }

    // Somebody, in a circle. Until the picture is there, and when there's none, by their initials
    void drawFace(QPainter &painter, const QRectF &circle, const QString &name, const QString &address, const bool isDark)
    {
        painter.save();
        QLinearGradient ground {circle.topLeft(), circle.bottomLeft()};
        ground.setColorAt(0, (isDark ? QColor(150, 154, 166) : QColor(168, 172, 184)));
        ground.setColorAt(1, (isDark ? QColor(112, 116, 128) : QColor(132, 136, 148)));
        painter.setPen(Qt::NoPen);
        painter.setBrush(ground);
        painter.drawEllipse(circle);
        const QPixmap picture = address.isEmpty() ? QPixmap() : Pictures::instance()->pixmap(address, QSize(qRound(circle.width()), (2 * qRound(circle.width()))), painter.device()->devicePixelRatioF());
        if (picture.isNull())
        {
            const QStringList words = name.split(u' ', Qt::SkipEmptyParts);
            const QString initials = words.isEmpty() ? QString() : (words.first().left(1) + ((words.size() > 1) ? words.last().left(1) : QString())).toUpper();
            painter.setFont(fontOf((circle.width() * 0.36), QFont::DemiBold));
            painter.setPen(Qt::white);
            painter.drawText(circle, Qt::AlignCenter, initials);
        }
        else
        {
            QPainterPath path;
            path.addEllipse(circle);
            painter.setClipPath(path);
            // heads are in the upper part
            const QSizeF size = picture.deviceIndependentSize();
            const qreal scale = circle.width() / std::min(size.width(), size.height());
            const QSizeF whole = size * scale;
            painter.drawPixmap(QRectF((circle.x() - ((whole.width() - circle.width()) / 2)), (circle.y() - ((whole.height() - circle.height()) * 0.16)), whole.width(), whole.height())
                , picture, QRectF(QPointF(), (size * picture.devicePixelRatio())));
        }
        painter.restore();
    }

    // Up to so many lines, the last one cut when there's more. Tells how high it is; without a painter that's all it does
    // Marked: a part of it that's underlined. Places: where that part went
    int drawText(QPainter *painter, const QRectF &area, const QString &text, const QFont &font, const QColor &color, const int most, bool *isCut = nullptr
        , const std::pair<int, int> &marked = {-1, 0}, QList<QRectF> *places = nullptr)
    {
        if (isCut)
            *isCut = false;
        if ((most <= 0) || text.isEmpty() || (area.width() < 10))
            return 0;
        const QString plain = QString(text).replace(u'\n', QChar::LineSeparator);
        const QFontMetricsF metrics {font};
        QTextLayout layout {plain, font};
        QTextOption option;
        option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(option);
        layout.setCacheEnabled(true);
        if (painter && (marked.first >= 0))
        {
            QTextLayout::FormatRange range;
            range.start = marked.first;
            range.length = marked.second;
            range.format.setFontUnderline(true);
            layout.setFormats({range});
        }
        if (painter)
            painter->setPen(color);
        qreal y = 0;
        int count = 0;
        layout.beginLayout();
        while (true)
        {
            QTextLine line = layout.createLine();
            if (!line.isValid())
                break;
            line.setLineWidth(area.width());
            line.setPosition({0, y});
            ++count;
            const int end = line.textStart() + line.textLength();
            if (places && (marked.first >= 0))
            {
                const int from = std::max(marked.first, line.textStart());
                const int to = std::min((marked.first + marked.second), end);
                if (from < to)
                    places->append(QRectF((area.x() + line.cursorToX(from)), (area.y() + y), (line.cursorToX(to) - line.cursorToX(from)), line.height()));
            }
            if ((count == most) && (end < plain.size()))
            {
                if (isCut)
                    *isCut = true;
                if (painter)
                {
                    painter->setFont(font);
                    QString rest = plain.sliced(line.textStart());
                    rest.truncate(rest.indexOf(QChar::LineSeparator, line.textLength()) < 0 ? rest.size() : (line.textLength() + 40));
                    rest.replace(QChar::LineSeparator, u' ');
                    painter->drawText(QPointF(area.x(), (area.y() + y + line.ascent())), metrics.elidedText(rest, Qt::ElideRight, area.width()));
                }
                y += line.height();
                break;
            }
            if (painter)
                line.draw(painter, area.topLeft());
            y += line.height();
            if (count == most)
                break;
        }
        layout.endLayout();
        return static_cast<int>(std::ceil(y));
    }

    // A few passes of this look like glass
    void blur(QImage &image, const int radius)
    {
        const int width = image.width();
        const int height = image.height();
        const auto pass = [radius](const int length, const std::function<QRgb (int)> &get, const std::function<void (int, QRgb)> &set)
        {
            QList<QRgb> line(length);
            for (int i = 0; i < length; ++i)
                line[i] = get(i);
            for (int i = 0; i < length; ++i)
            {
                int red = 0;
                int green = 0;
                int blue = 0;
                for (int j = -radius; j <= radius; ++j)
                {
                    const QRgb color = line[std::clamp((i + j), 0, (length - 1))];
                    red += qRed(color);
                    green += qGreen(color);
                    blue += qBlue(color);
                }
                const int n = (2 * radius) + 1;
                set(i, qRgb((red / n), (green / n), (blue / n)));
            }
        };
        for (int round = 0; round < 3; ++round)
        {
            for (int y = 0; y < height; ++y)
                pass(width, [&](const int x) { return image.pixel(x, y); }, [&](const int x, const QRgb color) { image.setPixel(x, y, color); });
            for (int x = 0; x < width; ++x)
                pass(height, [&](const int y) { return image.pixel(x, y); }, [&](const int y, const QRgb color) { image.setPixel(x, y, color); });
        }
    }

    // A lamp or a white shirt right behind the words: whatever is still bright gets softer, everything dark stays as it is
    void calm(QImage &image)
    {
        const int zones = 64;       // from left to right it may be a little brighter, without a visible step
        QList<QList<int>> parts(zones, QList<int>(256));
        for (int zone = 0; zone < zones; ++zone)
        {
            const double there = std::clamp((((zone / (zones - 1.0)) - 0.3) / 0.35), 0.0, 1.0);
            const double fine = 0.13 + (0.05 * there);      // up to here nothing changes
            const double more = 0.09 + (0.02 * there);
            for (int gray = 0; gray < 256; ++gray)
            {
                const double light = std::max(gray, 1) / 255.0;
                parts[zone][gray] = (light <= fine) ? 256 : static_cast<int>(256 * (fine + (more * (1 - std::exp(-(light - fine) / more)))) / light);
            }
        }
        const int width = image.width();
        for (int y = 0; y < image.height(); ++y)
        {
            auto *line = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < width; ++x)
            {
                const QRgb color = line[x];
                const int part = parts[(x * zones) / width][qGray(color)];
                line[x] = qRgb(((qRed(color) * part) >> 8), ((qGreen(color) * part) >> 8), ((qBlue(color) * part) >> 8));
            }
        }
    }

    // The wide picture behind everything, dark enough for the words: most where the title stands, less where there's nothing
    QImage bakePicture(const QImage &source, const QSize &size)
    {
        QImage image = source.scaledToWidth(size.width(), Qt::SmoothTransformation);
        if (image.height() < size.height())
            image = source.scaledToHeight(size.height(), Qt::SmoothTransformation);
        // heads are in the upper part
        image = image.copy(((image.width() - size.width()) / 2), static_cast<int>((image.height() - size.height()) * 0.22), size.width(), size.height())
            .convertToFormat(QImage::Format_RGB32);

        // a night scene needs little of it, a snowy one a lot
        const QImage sample = image.scaled(48, 12, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        const auto lightOf = [&sample](const double from, const double to)
        {
            int sum = 0;
            int count = 0;
            for (int y = 0; y < sample.height(); ++y)
            {
                for (int x = static_cast<int>(sample.width() * from); x < static_cast<int>(sample.width() * to); ++x)
                {
                    sum += qGray(sample.pixel(x, y));
                    ++count;
                }
            }
            return static_cast<double>(sum) / (255.0 * std::max(1, count));
        };
        // how much of it may stay for the words to be easy to read
        const auto shade = [](const double light, const double wanted) { return QColor(8, 9, 12, static_cast<int>(255 * std::clamp((1 - (wanted / std::max(light, 0.02))), 0.18, 0.88))); };
        const double left = lightOf(0, 0.5);
        const double right = lightOf(0.5, 1);
        QPainter painter {&image};
        QLinearGradient across {0, 0, static_cast<qreal>(size.width()), 0};
        across.setColorAt(0, shade(left, 0.055));
        across.setColorAt(0.34, shade(left, 0.075));
        across.setColorAt(0.60, shade(right, 0.17));
        across.setColorAt(0.76, shade(right, 0.13));
        across.setColorAt(1, shade(right, 0.10));
        painter.fillRect(image.rect(), across);
        QLinearGradient down {0, 0, 0, static_cast<qreal>(size.height())};
        down.setColorAt(0, QColor(8, 9, 12, 30));
        down.setColorAt(0.5, QColor(8, 9, 12, 10));
        down.setColorAt(1, QColor(8, 9, 12, 110));
        painter.fillRect(image.rect(), down);
        painter.end();
        calm(image);
        return image;
    }

    // The colors of the cover, out of focus
    QImage bakeBlurred(const QImage &source, const QSize &size)
    {
        QImage small = source.convertToFormat(QImage::Format_RGB32).scaled(72, 72, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        // the middle band, in the shape of the panel
        const int band = std::clamp(((small.width() * size.height()) / std::max(1, size.width())), 14, small.height());
        small = small.copy(0, ((small.height() - band) / 2), small.width(), band);
        blur(small, 6);

        qint64 light = 0;
        for (int y = 0; y < small.height(); ++y)
        {
            for (int x = 0; x < small.width(); ++x)
            {
                QColor color = QColor::fromRgb(small.pixel(x, y));
                float hue = 0;
                float saturation = 0;
                float value = 0;
                color.getHsvF(&hue, &saturation, &value);
                color.setHsvF(std::max(hue, 0.0f), std::min(1.0f, (saturation * 1.25f)), value);
                small.setPixel(x, y, color.rgb());
                light += qGray(color.rgb());
            }
        }
        const double average = static_cast<double>(light) / (small.width() * small.height() * 255.0);
        // in two steps, or the few points it's made of show as stripes
        small = small.scaled(360, std::max(24, ((360 * size.height()) / std::max(1, size.width()))), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        blur(small, 5);
        QImage image = small.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        QPainter painter {&image};
        painter.fillRect(image.rect(), QColor(10, 10, 14, static_cast<int>(255 * std::clamp((1 - (0.27 / std::max(average, 0.01))), 0.30, 0.78))));
        QLinearGradient across {0, 0, static_cast<qreal>(size.width()), 0};
        across.setColorAt(0, QColor(10, 10, 14, 20));
        across.setColorAt(1, QColor(10, 10, 14, 92));
        painter.fillRect(image.rect(), across);
        return image;
    }

    // A title's lettering without its empty edges, and white when it's made for a light page
    QImage prepareLogo(const QImage &source)
    {
        const QImage image = source.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        int left = image.width();
        int right = -1;
        int top = image.height();
        int bottom = -1;
        qint64 light = 0;
        qint64 weight = 0;
        for (int y = 0; y < image.height(); ++y)
        {
            const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
            for (int x = 0; x < image.width(); ++x)
            {
                const int alpha = qAlpha(line[x]);
                if (alpha < 24)
                    continue;
                left = std::min(left, x);
                right = std::max(right, x);
                top = std::min(top, y);
                bottom = std::max(bottom, y);
                light += qGray(line[x]);
                weight += alpha;
            }
        }
        if (right < left)
            return {};
        QImage logo = image.copy(left, top, (right - left + 1), (bottom - top + 1));
        // a picture without any see-through part isn't lettering
        if ((weight / 255.0) > (0.97 * logo.width() * logo.height()))
            return {};
        if ((static_cast<double>(light) / std::max<qint64>(1, weight)) < 0.33)
        {
            QPainter painter {&logo};
            painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
            painter.fillRect(logo.rect(), Qt::white);
        }
        return logo;
    }

    bool canSample(const BitTorrent::Torrent *torrent)
    {
        return Sample::isPossible() && torrent->hasMetadata() && Pictures::hasMedia(torrent);
    }

    QImage readImage(const QString &file)
    {
        QImageReader reader {file};
        reader.setDecideFormatFromContent(true);
        reader.setAutoTransform(true);
        return reader.read();
    }
}

// A pill with a symbol, with words, or with both
class PanelButton final : public QAbstractButton
{
public:
    PanelButton(const QString &symbol, const bool isMain, QWidget *parent)
        : QAbstractButton(parent)
        , m_symbol {symbol}
        , m_isMain {isMain}
    {
        setAttribute(Qt::WA_Hover);
        setCursor(Qt::ArrowCursor);
        setFocusPolicy(Qt::TabFocus);
        setFixedHeight(BUTTON_HEIGHT);
    }

    void setOnPicture(const bool isOnPicture)
    {
        if (isOnPicture == m_isOnPicture)
            return;
        m_isOnPicture = isOnPicture;
        update();
    }

    // only its symbol, where there's no room for the words
    void setWordless(const bool isWordless)
    {
        if (isWordless == m_isWordless)
            return;
        m_isWordless = isWordless;
        update();
    }

    QSize sizeHint() const override
    {
        if (words().isEmpty())
            return {BUTTON_HEIGHT, BUTTON_HEIGHT};
        return {(QFontMetrics(fontOf(13, QFont::DemiBold)).horizontalAdvance(words()) + (m_symbol.isEmpty() ? 0 : 21) + 28), BUTTON_HEIGHT};
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter {this};
        painter.setRenderHint(QPainter::Antialiasing);
        if (!isEnabled())
            painter.setOpacity(0.45);

        QColor back;
        QColor ink;
        const bool isWarm = underMouse() && isEnabled();
        if (m_isOnPicture)
        {
            back = withAlpha(Qt::white, (m_isMain ? (isDown() ? 0.76 : isWarm ? 1.0 : 0.94) : (isDown() ? 0.36 : isWarm ? 0.27 : 0.19)));
            ink = m_isMain ? QColor(18, 18, 20) : QColor(255, 255, 255);
        }
        else if (m_isMain)
        {
            back = palette().color(QPalette::Accent);
            back = isDown() ? back.darker(118) : isWarm ? back.lighter(108) : back;
            ink = Qt::white;
        }
        else
        {
            ink = palette().color(QPalette::WindowText);
            back = withAlpha(ink, (isDown() ? 0.18 : isWarm ? 0.13 : 0.08));
        }

        const QRectF pill = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
        painter.setPen(Qt::NoPen);
        painter.setBrush(back);
        painter.drawRoundedRect(pill, (pill.height() / 2), (pill.height() / 2));

        const QPixmap symbol = m_symbol.isEmpty() ? QPixmap() : symbolOf(m_symbol, (words().isEmpty() ? 13 : 12), ink, devicePixelRatioF(), 600);
        const QSizeF size = symbol.isNull() ? QSizeF() : symbol.deviceIndependentSize();
        if (words().isEmpty())
        {
            painter.drawPixmap(QPointF(((width() - size.width()) / 2), ((height() - size.height()) / 2)), symbol);
        }
        else
        {
            qreal x = 14;
            if (!symbol.isNull())
            {
                painter.drawPixmap(QPointF((x + ((14 - size.width()) / 2)), ((height() - size.height()) / 2)), symbol);
                x += 21;
            }
            painter.setFont(fontOf(13, QFont::DemiBold));
            painter.setPen(ink);
            painter.drawText(QRectF(x, -0.5, (width() - x - 8), height()), (Qt::AlignLeft | Qt::AlignVCenter), words());
        }
        if (hasFocus())
        {
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(withAlpha((m_isOnPicture ? QColor(Qt::white) : palette().color(QPalette::Accent)), 0.75), 2));
            painter.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), (height() / 2.0), (height() / 2.0));
        }
    }

private:
    QString words() const
    {
        return m_isWordless ? QString() : text();
    }

    QString m_symbol;
    bool m_isMain = false;
    bool m_isOnPicture = false;
    bool m_isWordless = false;
};

// A part of the panel that scrolls by itself. What's behind it shows through
class PanelScroller final : public QAbstractScrollArea
{
public:
    using Paint = std::function<void (QPainter &painter, int width)>;

    PanelScroller(const Paint &paint, QWidget *parent)
        : QAbstractScrollArea(parent)
        , m_paint {paint}
    {
        setFrameShape(QFrame::NoFrame);
        // a thin mark of its own while somebody is there. A bar would cut through the picture
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setFocusPolicy(Qt::NoFocus);
        setAutoFillBackground(false);
        viewport()->setAutoFillBackground(false);
        viewport()->setMouseTracking(true);
        verticalScrollBar()->setSingleStep(12);
    }

    void setContentHeight(const int height)
    {
        m_height = height;
        updateBar();
        viewport()->update();
    }

    QPoint toContent(const QPoint &pos) const
    {
        return {pos.x(), (pos.y() + verticalScrollBar()->value())};
    }

    void setMark(const QColor &color)
    {
        m_mark = color;
    }

    void show(const int from, const int height)
    {
        verticalScrollBar()->setValue(from - ((viewport()->height() - height) / 2));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter {viewport()};
        painter.setRenderHint(QPainter::Antialiasing);
        painter.save();
        painter.translate(0, -verticalScrollBar()->value());
        m_paint(painter, viewport()->width());
        painter.restore();

        const int most = verticalScrollBar()->maximum();
        if ((most <= 0) || !m_isWarm)
            return;
        const qreal whole = viewport()->height() - 4;
        const qreal length = std::max(28.0, ((whole * viewport()->height()) / m_height));
        const qreal from = 2 + (((whole - length) * verticalScrollBar()->value()) / most);
        painter.setPen(Qt::NoPen);
        painter.setBrush(m_mark);
        painter.drawRoundedRect(QRectF((viewport()->width() - 6), from, 4, length), 2, 2);
    }

    bool viewportEvent(QEvent *event) override
    {
        if ((event->type() == QEvent::Enter) || (event->type() == QEvent::Leave))
        {
            m_isWarm = (event->type() == QEvent::Enter);
            viewport()->update();
        }
        return QAbstractScrollArea::viewportEvent(event);
    }

    void resizeEvent(QResizeEvent *event) override
    {
        QAbstractScrollArea::resizeEvent(event);
        updateBar();
    }

    void wheelEvent(QWheelEvent *event) override
    {
        // nothing to scroll: it's for whoever is behind it
        if (verticalScrollBar()->maximum() == 0)
            return event->ignore();
        QAbstractScrollArea::wheelEvent(event);
    }

private:
    void updateBar()
    {
        verticalScrollBar()->setPageStep(viewport()->height());
        verticalScrollBar()->setRange(0, std::max(0, (m_height - viewport()->height())));
    }

    Paint m_paint;
    int m_height = 0;
    QColor m_mark;
    bool m_isWarm = false;
};

AboutPanel::AboutPanel(QWidget *parent)
    : QWidget(parent)
    , m_fade {new QVariantAnimation(this)}
    , m_groundTimer {new QTimer(this)}
    , m_factsView {new PanelScroller([this](QPainter &painter, const int width) { paintFacts(painter, width); }, this)}
    , m_partsView {new PanelScroller([this](QPainter &painter, const int width) { paintParts(painter, width); }, this)}
    , m_stage {new ArtStage(this)}
    , m_playButton {new PanelButton(u"play.fill"_s, true, this)}
    , m_downloadButton {new PanelButton(u"arrow.down"_s, true, this)}
    , m_sampleButton {new PanelButton(u"play.rectangle"_s, false, this)}
    , m_sendButton {new PanelButton(u"externaldrive.badge.plus"_s, false, this)}
    , m_folderButton {new PanelButton(u"folder"_s, false, this)}
    , m_moreButton {new PanelButton(u"ellipsis"_s, false, this)}
{
    setMouseTracking(true);
    setMinimumHeight(120);
    m_emptyText = tr("Select a Download to See What It Is");
    m_stage->hide();
    // a still is wide where a poster is high: everything beside it moves over
    m_stage->setReshape([this](const std::function<void ()> &change)
    {
        Motion::crossFade(this, [this, change]
        {
            change();
            arrange();
        }, 220);
    });
    connect(m_stage, &ArtStage::reshaped, this, &AboutPanel::arrange);
    connect(m_stage, &ArtStage::turned, this, [this] { emit pictureTurned(picture()); });
    connect(m_stage, &ArtStage::pressed, this, [this] { emit pictureRequested(picture()); });
    m_factsView->viewport()->installEventFilter(this);
    m_partsView->viewport()->installEventFilter(this);

    m_playButton->setText(tr("Play"));
    m_folderButton->setToolTip(tr("Show in Finder"));
    m_folderButton->setAccessibleName(tr("Show in Finder"));
    connect(m_playButton, &QAbstractButton::clicked, this, [this] { emit playRequested(m_id); });
    connect(m_folderButton, &QAbstractButton::clicked, this, [this] { emit folderRequested(m_id); });
    m_downloadButton->setText(tr("Download"));
    m_sampleButton->setText(tr("Play a Sample"));
    m_moreButton->setToolTip(tr("More"));
    m_moreButton->setAccessibleName(tr("More"));
    connect(m_downloadButton, &QAbstractButton::clicked, this, &AboutPanel::downloadRequested);
    connect(m_sampleButton, &QAbstractButton::clicked, this, &AboutPanel::sampleRequested);
    connect(m_moreButton, &QAbstractButton::clicked, this, [this]
    {
        auto *menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        fillMore(menu);
        menu->popup(m_moreButton->mapToGlobal(QPoint(0, (m_moreButton->height() + 5))));
    });
    m_sendButton->setText(tr("Send to Mediawright"));
    m_sendButton->setToolTip(tr("Send to Mediawright"));
    if (ToMediawright *moves = ToMediawright::instance())
    {
        connect(m_sendButton, &QAbstractButton::clicked, moves, [this, moves] { moves->send({m_id}, window()); });
        connect(moves, &ToMediawright::changed, this, [this](const BitTorrent::TorrentID &id)
        {
            if (id == m_id)
                readContent();
        });
    }

    m_fade->setStartValue(0.0);
    m_fade->setEndValue(1.0);
    m_fade->setEasingCurve(QEasingCurve::InOutQuad);
    connect(m_fade, &QVariantAnimation::valueChanged, this, [this] { update(); });
    connect(m_fade, &QVariantAnimation::finished, this, [this]
    {
        m_oldGroundPixmap = {};
        m_oldGround = m_ground;
        update();
    });

    m_groundTimer->setSingleShot(true);
    connect(m_groundTimer, &QTimer::timeout, this, &AboutPanel::makeGround);

    if (Titles *titles = Titles::instance())
    {
        connect(titles, &Titles::changed, this, [this](const BitTorrent::TorrentID &id)
        {
            if (id == m_id)
            {
                readContent();
                readPictures();
            }
        });
        connect(titles, &Titles::artReady, this, [this](const BitTorrent::TorrentID &id)
        {
            if (id == artID())
                readPictures();
        });
    }
    connect(Pictures::instance(), &Pictures::torrentChanged, this, [this](const BitTorrent::TorrentID &id)
    {
        if (id == m_id)
        {
            readContent();
            readPictures();
        }
    });
    connect(Pictures::instance(), &Pictures::pictureReady, this, [this](const QString &address)
    {
        if (std::ranges::any_of(m_facts, [&address](const AboutFacts::Fact &fact) { return fact.faces.contains(address); }))
            m_factsView->viewport()->update();
        // behind a result there's its first picture
        if (!m_result.key.isEmpty() && !m_result.pictures.isEmpty() && (m_result.pictures.first().small == address))
            makeGround();
    });
    arrange();
}

AboutPanel::~AboutPanel() = default;

BitTorrent::Torrent *AboutPanel::torrent() const
{
    return m_id.isValid() ? BitTorrent::Session::instance()->getTorrent(m_id) : nullptr;
}

// A result has the artwork of the film it's a version of
BitTorrent::TorrentID AboutPanel::artID() const
{
    return m_id.isValid() ? m_id : m_result.title;
}

bool AboutPanel::isThere() const
{
    return m_id.isValid() || !m_result.key.isEmpty();
}

QString AboutPanel::key() const
{
    return m_id.isValid() ? m_id.toString() : m_result.key;
}

QList<Picture> AboutPanel::pictures() const
{
    return !m_id.isValid() ? m_result.pictures : Pictures::instance()->isEnabled() ? Pictures::instance()->ofTorrent(m_id) : QList<Picture>();
}

int AboutPanel::picture() const
{
    const int picture = m_stage->picture();
    return (picture < 0) ? -1 : (picture + m_firstPicture);
}

void AboutPanel::showPicture(const int picture)
{
    m_stage->setPicture(picture - m_firstPicture);
}

void AboutPanel::stepPicture(const int by)
{
    m_stage->step(by);
}

void AboutPanel::setEmptyText(const QString &text)
{
    m_emptyText = text;
    update();
}

void AboutPanel::setResult(const Result &result)
{
    const bool isNew = (result.key != m_result.key);
    m_result = result;
    if (isNew)
        startOver();
    readContent();
    readPictures();
}

void AboutPanel::setTorrent(BitTorrent::Torrent *torrent)
{
    const BitTorrent::TorrentID id = torrent ? torrent->id() : BitTorrent::TorrentID();
    if (id != m_id)
    {
        m_id = id;
        startOver();
        if (torrent && Titles::instance())
            Titles::instance()->want(torrent, true);
    }
    readContent();
    readPictures();
}

void AboutPanel::startOver()
{
    m_hovered = -1;
    m_hoveredSpot = -1;
    m_hoveredPart = -1;
    m_hoveredPlace = -1;
    m_poster = {};
    m_logo = {};
    m_logoKey = 0;
    m_factsView->verticalScrollBar()->setValue(0);
    m_partsView->verticalScrollBar()->setValue(0);
}

void AboutPanel::refresh()
{
    if (!m_id.isValid())
        return;
    readContent();
}

void AboutPanel::readContent()
{
    const BitTorrent::Torrent *torrent = this->torrent();
    if (!torrent)
    {
        const bool arePartsNew = (m_result.head.parts.size() != m_head.parts.size());
        m_release = m_result.release;
        m_head = m_result.head;
        m_facts = m_result.facts;
        updateButtons();
        arrange();
        say();
        if (arePartsNew)
            m_partsView->verticalScrollBar()->setValue(0);
        return;
    }

    const QJsonObject about = Titles::instance() ? Titles::instance()->of(m_id) : QJsonObject();
    m_release = parseRelease(torrent->name());
    AboutFacts::Head head = AboutFacts::headOf(torrent, about, m_release);
    const bool arePartsNew = (head.parts.size() != m_head.parts.size()) || (head.partsTitle != m_head.partsTitle);
    m_head = std::move(head);
    m_facts = AboutFacts::factsOf(torrent, about, m_release);
    updateButtons();
    arrange();
    say();
    if (arePartsNew)
    {
        const auto main = std::ranges::find_if(asConst(m_head.parts), &AboutFacts::Part::isMain);
        if (main != m_head.parts.cend())
            m_partsView->show((static_cast<int>(std::distance(m_head.parts.cbegin(), main)) * PART_HEIGHT), PART_HEIGHT);
    }
}

// For those who listen instead of looking
void AboutPanel::say()
{
    QStringList text {m_head.second, m_head.facts.join(u", "_s)};
    for (const AboutFacts::Score &score : asConst(m_head.scores))
        text.append(score.by.isEmpty() ? tr("Rated %1").arg(score.value) : score.text());
    text.append(m_head.badges.join(u", "_s));
    text.append(m_head.story);
    for (const AboutFacts::Fact &fact : asConst(m_facts))
        text.append(fact.label + u": "_s + fact.text);
    text.removeAll(QString());
    setAccessibleName(m_head.title);
    setAccessibleDescription(text.join(u". "_s));
}

void AboutPanel::updateButtons()
{
    const BitTorrent::Torrent *torrent = this->torrent();
    const bool isResult = !m_result.key.isEmpty();
    m_downloadButton->setVisible(isResult);
    m_downloadButton->setText(m_result.isHere ? tr("Downloaded") : tr("Download"));
    m_downloadButton->setEnabled(!m_result.isHere);
    if (isResult)
    {
        m_playButton->hide();
        m_folderButton->hide();
        m_sendButton->hide();
        m_sampleButton->setVisible(m_result.canSample);
        m_moreButton->setVisible(m_result.canMakeStills || m_result.canLookUp || m_result.canOpenPage || (picture() >= 0));
        m_note = m_result.note;
        return;
    }
    const bool areShown = torrent && AboutFacts::isShown(u"buttons"_s);
    using Media = ReleaseInfo::Kind;
    const bool isMedia = (m_release.names.kind == Media::Video) || (m_release.names.kind == Media::Music) || (m_release.names.kind == Media::Audiobook)
        || (m_release.names.kind == Media::Other);
    m_playButton->setVisible(areShown && torrent->isFinished() && isMedia && Pictures::hasMedia(torrent));
    m_folderButton->setVisible(areShown && torrent->hasMetadata());
    const ToMediawright *moves = ToMediawright::instance();
    const bool isFit = torrent && moves && moves->isThere() && ToMediawright::isFit(torrent);
    m_sendButton->setVisible(areShown && isFit);
    m_sendButton->setEnabled(isFit && moves->isPossible(torrent));
    // what's all here is simply played
    m_sampleButton->setVisible(areShown && !torrent->isFinished() && canSample(torrent));
    m_moreButton->setVisible(areShown);
    m_note = (torrent && moves) ? moves->line(m_id) : QString();
    if (m_note.isEmpty() && torrent)
        m_note = Pictures::instance()->doing(m_id);
}

QList<PanelButton *> AboutPanel::buttons() const
{
    return {m_playButton, m_downloadButton, m_sampleButton, m_sendButton, m_folderButton, m_moreButton};
}

// What's only wanted now and then
void AboutPanel::fillMore(QMenu *menu)
{
    const BitTorrent::Torrent *torrent = this->torrent();
    const auto *all = Pictures::instance();
    const bool isResult = !m_result.key.isEmpty();
    if (torrent && torrent->isFinished() && canSample(torrent))
        menu->addAction(tr("Play a Sample"), this, &AboutPanel::sampleRequested);
    if (isResult ? m_result.canMakeStills : (torrent && all->isEnabled() && Pictures::canMakeStills(torrent)))
        menu->addAction(tr("Get Stills From the File"), this, &AboutPanel::stillsRequested)->setEnabled(isResult || !all->isMakingStills(m_id));
    if (isResult ? m_result.canLookUp : (torrent && all->isEnabled()))
        menu->addAction(tr("Look Up Details"), this, &AboutPanel::lookUpRequested)->setEnabled(isResult || !all->isLookingUp(m_id));
    if (isResult ? m_result.canOpenPage : (torrent && !all->pageOf(m_id).isEmpty()))
        menu->addAction(tr("Open Its Page"), this, &AboutPanel::pageRequested);
    // the one that's there right now
    Path file;
    if (const int picture = this->picture(); picture >= 0)
    {
        const Picture one = pictures().value(picture);
        file = all->bigFile(one);
        if (file.isEmpty())
            file = all->smallFile(one.small);
    }
    else if (Titles *titles = Titles::instance(); titles && artID().isValid() && !m_poster.isNull())
    {
        file = titles->artFile(artID(), Titles::Art::Poster);
    }
    if (!file.isEmpty())
    {
        if (!menu->isEmpty())
            menu->addSeparator();
        menu->addAction(tr("Open This Picture"), this, [file] { QDesktopServices::openUrl(QUrl::fromLocalFile(file.data())); });
    }
}

bool AboutPanel::isOnPicture() const
{
    return m_ground != Ground::Plain;
}

AboutPanel::Ink AboutPanel::ink() const
{
    if (isOnPicture())
    {
        return {.strong = QColor(255, 255, 255, 245), .soft = QColor(255, 255, 255, 190), .faint = QColor(255, 255, 255, 140)
            , .line = QColor(255, 255, 255, 120), .accent = QColor(160, 190, 255)};
    }
    const QColor text = palette().color(QPalette::WindowText);
    return {.strong = withAlpha(text, 0.92), .soft = withAlpha(text, 0.68), .faint = withAlpha(text, 0.52), .line = withAlpha(text, 0.35)
        , .accent = ((text.lightnessF() > 0.5f) ? QColor(127, 166, 255) : QColor(36, 83, 212))};
}

// ---- Pictures

void AboutPanel::readPictures()
{
    const BitTorrent::TorrentID id = artID();
    auto *titles = Titles::instance();
    const auto showStage = [this](QList<Picture> pictures, const bool hasCover)
    {
        // a cover that came with it isn't there twice
        m_firstPicture = (!m_poster.isNull() && !m_own.isNull() && (m_poster.cacheKey() == m_own.cacheKey())) ? 1 : 0;
        if (m_firstPicture > 0)
            pictures.removeFirst();
        m_stage->show({.key = key(), .cover = m_poster, .hasCover = hasCover, .isSquare = m_head.isSquare, .symbol = m_head.symbol, .pictures = pictures});
        updateButtons();
    };
    if (!isThere() || !titles)
    {
        m_poster = {};
        showStage(pictures(), false);
        makeGround();
        arrange();
        return;
    }

    // an album's own cover comes before the one that was found for it
    const QList<Picture> own = pictures();
    QImage poster;
    if (AboutFacts::isShown(u"poster"_s))
    {
        const bool isOwnBetter = m_head.isSquare || (m_release.names.kind == ReleaseInfo::Kind::Book);
        if (isOwnBetter && !own.isEmpty() && own.first().small.startsWith(u"file:"))
        {
            if (const QString file = QUrl(own.first().small).toLocalFile(); file != m_ownFile)
            {
                m_ownFile = file;
                m_own = readImage(file);
            }
            poster = m_own;
        }
        if (poster.isNull())
            poster = titles->art(id, Titles::Art::Poster);
    }
    m_poster = poster;
    const QImage logo = AboutFacts::isShown(u"logo"_s) ? titles->art(id, Titles::Art::Logo) : QImage();
    if (logo.cacheKey() != m_logoKey)
    {
        m_logoKey = logo.cacheKey();
        m_logo = logo.isNull() ? QImage() : prepareLogo(logo);
    }
    showStage(own, (!m_poster.isNull() || (AboutFacts::isShown(u"poster"_s) && titles->hasArt(id, Titles::Art::Poster))));
    makeGround();
    arrange();
}

void AboutPanel::makeGround()
{
    const BitTorrent::Torrent *torrent = this->torrent();
    auto *titles = Titles::instance();
    const bool isResult = !m_result.key.isEmpty();
    const BitTorrent::TorrentID id = artID();
    if (!titles || !(isResult || torrent) || !AboutFacts::isShown(u"backdrop"_s) || size().isEmpty())
    {
        m_groundKey.clear();
        return showGround({}, Ground::Plain);
    }

    // the film's own wide picture, else one from the video itself, else the cover out of focus
    QImage source;
    QString file;
    QString what;
    Ground kind = Ground::Plain;
    bool isComing = false;
    if (titles->hasArt(id, Titles::Art::Backdrop))
    {
        source = titles->art(id, Titles::Art::Backdrop);
        kind = Ground::Picture;
        what = u"backdrop"_s;
        isComing = source.isNull();
    }
    else if (isResult)
    {
        // pictures of a page are small, and some have writing on them: out of focus that's no matter
        if (!m_result.pictures.isEmpty())
        {
            what = m_result.pictures.first().small;
            if (const Path small = Pictures::instance()->smallFile(what); !small.isEmpty())
            {
                file = small.data();
                kind = Ground::Blurred;
            }
            else
            {
                Pictures::instance()->fetch(what);
                isComing = true;
            }
        }
    }
    else if (!m_head.isSquare && (m_release.names.kind != ReleaseInfo::Kind::Book) && !titles->isLooking(m_id))
    {
        const QList<Picture> own = Pictures::instance()->ofTorrent(m_id);
        // the second one: the first is often still the opening
        const auto isStill = [](const Picture &picture) { return picture.small.startsWith(u"file:") && picture.small.contains(u"-still"); };
        QStringList stills;
        for (const Picture &picture : own)
        {
            if (isStill(picture))
                stills.append(QUrl(picture.small).toLocalFile());
        }
        if (!stills.isEmpty())
        {
            file = stills.value(1, stills.first());
            kind = Ground::Picture;
            what = file;
        }
    }
    if ((kind == Ground::Plain) && !isComing)
    {
        if (!m_poster.isNull())
        {
            source = m_poster;
            kind = Ground::Blurred;
            what = u"poster"_s + QString::number(m_poster.cacheKey());
        }
        else
        {
            isComing = AboutFacts::isShown(u"poster"_s) && titles->hasArt(id, Titles::Art::Poster);
        }
    }

    if (isComing)
    {
        // the one before stays for a moment. After that it would be the wrong one
        if (m_ground == Ground::Plain)
            showGround({}, Ground::Dark);
        else if (!m_groundKey.startsWith(key()) && (m_ground != Ground::Dark))
            QTimer::singleShot(350ms, this, [this, id = key()] { if ((id == key()) && !m_groundKey.startsWith(id)) showGround({}, Ground::Dark); });
        return;
    }
    if (kind == Ground::Plain)
    {
        m_groundKey = key();
        return showGround({}, Ground::Plain);
    }

    const qreal ratio = devicePixelRatioF();
    const QSize pixels = size() * ratio;
    const QString key = u"%1 %2 %3x%4"_s.arg(this->key(), what, QString::number(pixels.width()), QString::number(pixels.height()));
    if (key == m_groundKey)
        return;
    m_groundKey = key;
    QThreadPool::globalInstance()->start([guard = QPointer<AboutPanel>(this), source, file, kind, pixels, ratio, key]
    {
        const QImage image = file.isEmpty() ? source : readImage(file);
        QImage baked;
        if (!image.isNull())
            baked = (kind == Ground::Picture) ? bakePicture(image, pixels) : bakeBlurred(image, pixels);
        QMetaObject::invokeMethod(qApp, [guard, baked, kind, ratio, key]
        {
            if (!guard || (guard->m_groundKey != key))
                return;
            QPixmap pixmap = QPixmap::fromImage(baked);
            pixmap.setDevicePixelRatio(ratio);
            guard->showGround(pixmap, (baked.isNull() ? Ground::Plain : kind));
        }, Qt::QueuedConnection);
    });
}

void AboutPanel::showGround(const QPixmap &pixmap, const Ground kind)
{
    if ((kind == m_ground) && pixmap.isNull() && m_groundPixmap.isNull())
        return;
    // the same picture for another size needn't fade
    const QString subject = m_groundKey.section(u' ', 0, 0);
    const bool isSame = (kind == m_ground) && !pixmap.isNull() && !m_groundPixmap.isNull() && (property("shown").toString() == subject);
    setProperty("shown", subject);
    m_fade->stop();
    m_oldGround = m_ground;
    m_oldGroundPixmap = isSame ? QPixmap() : m_groundPixmap;
    const bool isInkNew = (m_ground == Ground::Plain) != (kind == Ground::Plain);
    m_ground = kind;
    m_groundPixmap = pixmap;
    for (PanelButton *button : buttons())
        button->setOnPicture(isOnPicture());
    m_stage->setOnPicture(isOnPicture());
    if (isInkNew)
        arrange();      // the lettering of a title is only for dark places
    if (!isSame && isVisible() && !isMotionReduced())
    {
        m_fade->setDuration(260);
        m_fade->start();
    }
    else
    {
        m_oldGroundPixmap = {};
        m_oldGround = m_ground;
    }
    update();
}

// ---- Where everything goes

void AboutPanel::arrange()
{
    m_factsView->setMark(ink().faint);
    m_partsView->setMark(ink().faint);
    const int margin = (height() >= 220) ? 20 : 12;
    const int high = std::clamp((height() - (2 * margin)), 60, 330);
    // without any picture there's still its sign, unless there's something behind everything
    const bool hasArt = isThere() && AboutFacts::isShown(u"poster"_s) && (width() >= 560) && ((m_stage->count() > 0) || (m_ground == Ground::Plain));
    // the wider it is, the less it leaves for the rest
    const double ratio = m_stage->ratio();
    const int widest = (ratio > 1.15) ? std::min(static_cast<int>(width() * 0.42), (width() - (2 * margin) - GAP - 280)) : (ratio > 0.9) ? std::max(120, static_cast<int>(width() * 0.25)) : width();
    const int wide = std::min(widest, qRound(high * ratio));
    m_artRect = hasArt ? QRect(margin, margin, wide, std::min(high, qRound(wide / ratio))) : QRect();
    if (hasArt)
        m_stage->setGeometry(m_artRect);
    m_stage->setVisible(hasArt);

    const int left = hasArt ? (m_artRect.right() + 1 + GAP) : margin;
    int right = width() - margin;

    const int leastText = m_head.story.isEmpty() ? 210 : LEAST_TEXT;
    const bool hasParts = !m_head.parts.isEmpty() && ((right - left) >= (leastText + GAP + 236 + (m_facts.isEmpty() ? 0 : (COLUMN_WIDTH + GAP + 8))));
    m_partsView->setVisible(hasParts);
    m_partsTitleRect = {};
    if (hasParts)
    {
        const int partsWidth = std::clamp(static_cast<int>((right - left) * 0.28), 236, 380);
        m_partsTitleRect = QRect((right - partsWidth), margin, partsWidth, 20);
        m_partsView->setGeometry((right - partsWidth - 8), (margin + 24), (partsWidth + 8 + std::min(8, margin)), (high - 24));
        m_partsView->setContentHeight(static_cast<int>(m_head.parts.size()) * PART_HEIGHT);
        right -= partsWidth + GAP + 8;
    }

    // the figures take as few columns as they need, and the words get the rest
    const int room = right - left;
    m_columns.clear();
    int factsWidth = 0;
    if (!m_facts.isEmpty())
    {
        int most = std::clamp(((room - leastText - GAP + COLUMN_GAP) / (COLUMN_WIDTH + COLUMN_GAP)), 0, 4);
        // in a small window a narrower story is better than no figures
        if ((most == 0) && (room >= (240 + GAP + COLUMN_WIDTH)))
            most = 1;
        const auto spread = [this](const int columns, const int limit)
        {
            QList<Column> list {Column {}};
            for (int i = 0; i < m_facts.size(); ++i)
            {
                const int one = factHeight(m_facts[i], m_columnWidth);
                Column *column = &list.last();
                if ((column->height > 0) && ((column->height + FACT_GAP + one) > limit) && (list.size() < columns))
                {
                    list.append(Column {});
                    column = &list.last();
                }
                column->height += ((column->height > 0) ? FACT_GAP : 0) + one;
                column->facts.append(i);
            }
            return list;
        };
        const auto highest = [](const QList<Column> &list) { return std::ranges::max_element(list, {}, &Column::height)->height; };
        m_columnWidth = COLUMN_WIDTH;
        for (int columns = 1; columns <= most; ++columns)
        {
            m_columns = spread(columns, high);
            if (highest(m_columns) <= high)
                break;
        }
        if (!m_columns.isEmpty())
        {
            // wider ones when there's room
            const int count = static_cast<int>(m_columns.size());
            const int spare = room - std::min(room, (m_head.story.isEmpty() ? 400 : 560)) - GAP - ((count - 1) * COLUMN_GAP);
            m_columnWidth = std::clamp((spare / count), COLUMN_WIDTH, 236);
            m_columns = spread(count, high);
            // more than there's room for scrolls, all columns alike
            for (int limit = high; (highest(m_columns) > high) && (limit < 6000); limit += 24)
            {
                m_columns = spread(count, limit);
                if (highest(m_columns) <= limit)
                    break;
            }
            factsWidth = (static_cast<int>(m_columns.size()) * (m_columnWidth + COLUMN_GAP)) - COLUMN_GAP;
            m_factsView->setGeometry((right - factsWidth), margin, (factsWidth + ((hasParts || (margin < 12)) ? 6 : 10)), high);
            m_factsView->setContentHeight(highest(m_columns));
        }
    }
    m_factsView->setVisible(!m_columns.isEmpty());

    const int textWidth = std::min(620, (room - ((factsWidth > 0) ? (factsWidth + GAP) : 0)));
    // beside a cover the words end where it ends
    m_textRect = QRect(left, margin, textWidth, ((hasArt && (ratio > 0.9) && (ratio < 1.15) && (m_artRect.height() >= 150)) ? m_artRect.height() : high));

    // where there's no room for all the words, the ones that matter less go first
    for (PanelButton *button : {m_sendButton, m_sampleButton})
        button->setWordless(false);
    for (PanelButton *button : {m_sendButton, m_sampleButton})
    {
        int wanted = -8;
        for (const PanelButton *other : buttons())
        {
            if (!other->isHidden())
                wanted += other->sizeHint().width() + 8;
        }
        if (wanted <= textWidth)
            break;
        button->setWordless(true);
    }
    int x = left;
    for (PanelButton *button : buttons())
    {
        if (button->isHidden())
            continue;
        const int wide = button->sizeHint().width();
        button->setGeometry(x, (m_textRect.bottom() + 1 - BUTTON_HEIGHT), wide, BUTTON_HEIGHT);
        x += wide + 8;
    }
    update();
}

void AboutPanel::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    arrange();
    m_groundTimer->start(m_groundPixmap.isNull() ? 0ms : 90ms);
}

void AboutPanel::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if ((event->type() == QEvent::PaletteChange) || (event->type() == QEvent::FontChange))
        arrange();
}

// ---- Painting

void AboutPanel::paintEvent(QPaintEvent *)
{
    QPainter painter {this};
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    paintGround(painter);
    if (!isThere())
    {
        painter.setFont(fontOf(13));
        painter.setPen(ink().faint);
        painter.drawText(rect(), Qt::AlignCenter, m_emptyText);
        return;
    }
    paintArt(painter);
    paintHead(painter);
    if (!m_partsTitleRect.isEmpty())
    {
        painter.setFont(fontOf(12, QFont::DemiBold));
        painter.setPen(ink().soft);
        QFont font = painter.font();
        font.setUnderline(m_hoveredPlace == 1);
        painter.setFont(font);
        painter.drawText(m_partsTitleRect, (Qt::AlignLeft | Qt::AlignTop), QFontMetrics(painter.font()).elidedText(m_head.partsTitle, Qt::ElideRight, m_partsTitleRect.width()));
    }
}

void AboutPanel::paintGround(QPainter &painter) const
{
    const auto draw = [this, &painter](const Ground kind, const QPixmap &pixmap, const qreal opacity)
    {
        if ((kind == Ground::Plain) || (opacity <= 0))
            return;
        painter.setOpacity(opacity);
        if (pixmap.isNull())
            painter.fillRect(rect(), DARK);
        else if (pixmap.deviceIndependentSize().toSize() == size())
            painter.drawPixmap(0, 0, pixmap);
        else
        {
            // for as long as the window is being resized
            const QSizeF whole = pixmap.deviceIndependentSize();
            const QSizeF part = QSizeF(size()).scaled(whole, Qt::KeepAspectRatio);
            const qreal ratio = pixmap.devicePixelRatio();
            painter.drawPixmap(QRectF(rect()), pixmap, QRectF(0, (((whole.height() - part.height()) / 2) * ratio), (part.width() * ratio), (part.height() * ratio)));
        }
        painter.setOpacity(1);
    };
    const bool isFading = m_fade->state() == QAbstractAnimation::Running;
    const qreal progress = isFading ? m_fade->currentValue().toReal() : 1;
    // one of the two is always whole, so that nothing shines through in between
    if (isFading)
        draw(m_oldGround, m_oldGroundPixmap, ((m_ground == Ground::Plain) ? (1 - progress) : 1));
    draw(m_ground, m_groundPixmap, progress);
}

// Its shadow. The picture itself is a part of its own
void AboutPanel::paintArt(QPainter &painter) const
{
    if (m_artRect.isEmpty() || !isOnPicture())
        return;
    const QRectF art = m_artRect;
    painter.setBrush(Qt::NoBrush);
    for (int i = 1; i <= 12; ++i)
    {
        painter.setPen(QPen(QColor(0, 0, 0, (26 - (i * 2))), 2));
        painter.drawRoundedRect(art.adjusted(-i, (-i + 5), i, (i + 5)), (7 + i), (7 + i));
    }
}

// The title's own lettering when there is one, else plain words
int AboutPanel::paintTitle(QPainter *painter, const QRect &area, QRect *place) const
{
    if (!m_logo.isNull() && isOnPicture())
    {
        const QSizeF size = QSizeF(m_logo.size()).scaled(QSizeF(std::min(area.width(), 330), ((area.height() >= 230) ? 70 : 46)), Qt::KeepAspectRatio);
        if (painter)
            painter->drawImage(QRectF(QPointF(area.topLeft()), size), m_logo);
        if (place)
            *place = QRectF(QPointF(area.topLeft()), size).toAlignedRect();
        return static_cast<int>(size.height()) + 9;
    }
    qreal points = (area.height() >= 180) ? 26 : 21;
    while ((points > 19) && (QFontMetricsF(fontOf(points, QFont::Bold)).horizontalAdvance(m_head.title) > (area.width() * 1.9)))
        points -= 1;
    const QFont font = fontOf(points, QFont::Bold);
    const std::pair<int, int> marked = (m_hoveredPlace == 0) ? std::pair(0, static_cast<int>(m_head.title.size())) : std::pair(-1, 0);
    const int high = drawText(painter, area.adjusted(0, -5, 0, 0), m_head.title, font, ink().strong, 2, nullptr, marked) - 1;
    if (place)
        *place = QRect(area.x(), area.y(), std::min(area.width(), QFontMetrics(font).horizontalAdvance(m_head.title)), std::max(0, (high - 5)));
    return high;
}

void AboutPanel::paintHead(QPainter &painter) const
{
    const Ink ink = this->ink();
    const QRect area = m_textRect;
    m_storyRect = {};
    m_isStoryCut = false;
    if (area.width() < 40)
        return;

    m_titleRect = {};
    int y = area.top() + paintTitle(&painter, area, (m_head.titleLook.isEmpty() ? nullptr : &m_titleRect));
    const bool hasButtons = std::ranges::any_of(buttons(), [](const PanelButton *button) { return !button->isHidden(); });
    const int bottom = area.bottom() + 1 - (hasButtons ? (BUTTON_HEIGHT + 12) : 0);
    const auto line = [&](const QString &text, const QFont &font, const QColor &color, const int gap)
    {
        if (text.isEmpty() || ((y + QFontMetrics(font).height()) > bottom))
            return;
        y += drawText(&painter, QRectF(area.x(), y, area.width(), 100), text, font, color, 1) + gap;
    };

    // whoever made it stands out. A click on a name looks for more
    m_secondRects.clear();
    const QFont second = fontOf((m_head.isByName ? 16 : 14), (m_head.isByName ? QFont::Medium : QFont::DemiBold));
    if (const QFontMetricsF metrics {second}; !m_head.second.isEmpty() && ((y + metrics.height()) <= bottom))
    {
        const int spot = m_hoveredPlace - 2;
        const std::pair<int, int> marked = ((spot >= 0) && (spot < m_head.secondSpots.size())) ? std::pair(m_head.secondSpots[spot].from, m_head.secondSpots[spot].length) : std::pair(-1, 0);
        const int high = drawText(&painter, QRectF(area.x(), y, area.width(), 100), m_head.second, second, (m_head.isByName ? ink.accent : ink.strong), 1, nullptr, marked);
        for (const AboutFacts::Spot &one : asConst(m_head.secondSpots))
        {
            const qreal from = metrics.horizontalAdvance(m_head.second.left(one.from));
            const qreal to = metrics.horizontalAdvance(m_head.second.left(one.from + one.length));
            m_secondRects.append(QRectF((area.x() + from), y, (to - from), (high + 3)).toAlignedRect().intersected(area));
        }
        y += high + 3;
    }

    // What others thought of it stands behind that, or on a line of its own when there's no room. A click on one of them opens its page
    m_scoreRects.clear();
    const QString dot = u" \u00B7 "_s;
    const QFont small = fontOf(12.5);
    const QFontMetricsF smallMetrics {small};
    QString facts = m_head.facts.join(dot);
    QStringList scores;
    for (const AboutFacts::Score &score : asConst(m_head.scores))
        scores.append(score.text());
    if (!facts.isEmpty() && !scores.isEmpty() && (smallMetrics.horizontalAdvance(facts + dot + scores.join(dot)) > area.width()))
    {
        line(facts, small, ink.soft, 3);
        facts.clear();
    }
    QList<std::pair<int, int>> places;
    for (const QString &score : asConst(scores))
    {
        if (!facts.isEmpty())
            facts += dot;
        places.append({static_cast<int>(facts.size()), static_cast<int>(score.size())});
        facts += score;
    }
    if (!facts.isEmpty() && ((y + smallMetrics.height()) <= bottom))
    {
        const int score = m_hoveredPlace - FIRST_SCORE;
        const int high = drawText(&painter, QRectF(area.x(), y, area.width(), 100), facts, small, ink.soft, 1, nullptr
            , (((score >= 0) && (score < places.size())) ? places[score] : std::pair(-1, 0)));
        for (const auto &[from, length] : asConst(places))
        {
            const qreal left = smallMetrics.horizontalAdvance(facts.left(from));
            const qreal wide = smallMetrics.horizontalAdvance(facts.mid(from, length));
            m_scoreRects.append(QRectF((area.x() + left), y, wide, (high + 3)).toAlignedRect().intersected(area));
        }
        y += high + 7;
    }

    if (!m_head.badges.isEmpty() && ((y + 18) <= bottom))
    {
        const QFont font = fontOf(9.5, QFont::DemiBold);
        const QFontMetricsF metrics {font};
        qreal x = area.x() + 0.5;
        painter.setFont(font);
        for (const QString &badge : m_head.badges)
        {
            const qreal wide = metrics.horizontalAdvance(badge) + 11;
            if ((x + wide) > area.right())
                break;
            const QRectF box {x, (y + 0.5), wide, 16};
            painter.setBrush(Qt::NoBrush);
            painter.setPen(QPen(ink.line, 1));
            painter.drawRoundedRect(box, 3.5, 3.5);
            painter.setPen(ink.soft);
            painter.drawText(box, Qt::AlignCenter, badge);
            x += wide + 6;
        }
        y += 17 + 10;
    }

    if (!m_head.story.isEmpty())
    {
        const QFont font = fontOf(12.5);
        const int most = std::min(6, static_cast<int>((bottom - y) / QFontMetricsF(font).height()));
        const int wide = std::min(area.width(), 560);
        if (most > 0)
        {
            const int high = drawText(&painter, QRectF(area.x(), y, wide, 400), m_head.story, font, withAlpha(ink.strong, (isOnPicture() ? 0.84 : 0.80)), most, &m_isStoryCut);
            m_storyRect = QRect(area.x(), y, wide, high);
        }
    }

    if (!m_note.isEmpty() && hasButtons)
    {
        int x = area.x();
        for (const PanelButton *button : buttons())
        {
            if (!button->isHidden())
                x = std::max(x, (button->geometry().right() + 12));
        }
        // in two small lines when it doesn't fit in one
        const QRectF box {qreal(x), qreal(area.bottom() + 1 - BUTTON_HEIGHT), qreal(area.right() - x), BUTTON_HEIGHT};
        const bool isLong = QFontMetricsF(fontOf(12)).horizontalAdvance(m_note) > box.width();
        const QFont font = fontOf(isLong ? 11 : 12);
        const int high = drawText(nullptr, box, m_note, font, {}, (isLong ? 2 : 1));
        drawText(&painter, QRectF(box.x(), (box.center().y() - (high / 2.0)), box.width(), 100), m_note, font, ink.soft, (isLong ? 2 : 1));
    }
}

int AboutPanel::factHeight(const AboutFacts::Fact &fact, const int width) const
{
    const int label = drawText(nullptr, QRectF(0, 0, width, 100), fact.label, fontOf(10.5, QFont::Medium), {}, 1) + 1;
    return label + (fact.faces.isEmpty() ? drawText(nullptr, QRectF(0, 0, width, 1000), fact.text, figures(fontOf(12.5)), {}, fact.lines)
        : ((static_cast<int>(fact.faces.size()) * FACE_ROW) + 1));
}

void AboutPanel::paintFacts(QPainter &painter, const int) const
{
    const Ink ink = this->ink();
    int x = 0;
    for (const Column &column : m_columns)
    {
        int y = 0;
        for (const int i : column.facts)
        {
            if (i >= m_facts.size())
                return;
            const AboutFacts::Fact &fact = m_facts[i];
            y += drawText(&painter, QRectF(x, y, m_columnWidth, 100), fact.label, fontOf(10.5, QFont::Medium), ink.faint, 1) + 1;
            if (!fact.faces.isEmpty())
            {
                y += 3;
                for (int j = 0; j < std::min(fact.faces.size(), fact.spots.size()); ++j)
                {
                    const QString name = fact.text.mid(fact.spots[j].from, fact.spots[j].length);
                    drawFace(painter, QRectF(x, y, FACE, FACE), name, fact.faces[j], (ink.strong.lightness() > 128));
                    QFont font = fontOf(12.5);
                    font.setUnderline((i == m_hovered) && (j == m_hoveredSpot));
                    painter.setFont(font);
                    painter.setPen(ink.strong);
                    const QRect box {(x + FACE + 9), y, (m_columnWidth - FACE - 9), FACE};
                    painter.drawText(box, (Qt::AlignLeft | Qt::AlignVCenter), QFontMetrics(font).elidedText(name, Qt::ElideRight, box.width()));
                    y += FACE_ROW;
                }
                y += FACT_GAP - 2;
                continue;
            }
            QFont font = figures(fontOf(12.5));
            font.setUnderline(!fact.link.isEmpty() && (i == m_hovered));
            const bool isMarked = (i == m_hovered) && (m_hoveredSpot >= 0) && (m_hoveredSpot < fact.spots.size());
            const std::pair<int, int> marked = isMarked ? std::pair(fact.spots[m_hoveredSpot].from, fact.spots[m_hoveredSpot].length) : std::pair(-1, 0);
            y += drawText(&painter, QRectF(x, y, m_columnWidth, 1000), fact.text, font, ink.strong, fact.lines, nullptr, marked) + FACT_GAP;
        }
        x += m_columnWidth + COLUMN_GAP;
    }
}

void AboutPanel::paintParts(QPainter &painter, const int width) const
{
    const Ink ink = this->ink();
    const int right = width - 12;
    int y = 0;
    int index = -1;
    for (const AboutFacts::Part &part : m_head.parts)
    {
        const QRectF row {0, static_cast<qreal>(y), static_cast<qreal>(width - 4), PART_HEIGHT};
        y += PART_HEIGHT;
        ++index;
        if ((index == m_hoveredPart) && !part.look.isEmpty() && !part.isMain)
        {
            painter.setPen(Qt::NoPen);
            painter.setBrush(isOnPicture() ? QColor(255, 255, 255, 26) : withAlpha(palette().color(QPalette::WindowText), 0.06));
            painter.drawRoundedRect(row.adjusted(0, 1, 0, -1), 6, 6);
        }
        if (part.isHeading)
        {
            painter.setFont(fontOf(11.5, QFont::DemiBold));
            painter.setPen(ink.soft);
            painter.drawText(row.adjusted(8, 0, 0, 0), (Qt::AlignLeft | Qt::AlignVCenter), part.name);
            continue;
        }
        if (part.isMain)
        {
            painter.setPen(Qt::NoPen);
            painter.setBrush(isOnPicture() ? QColor(255, 255, 255, 40) : withAlpha(palette().color(QPalette::WindowText), 0.09));
            painter.drawRoundedRect(row.adjusted(0, 1, 0, -1), 6, 6);
        }
        const QFont small = figures(fontOf(11.5));
        painter.setFont(small);
        painter.setPen(ink.faint);
        painter.drawText(QRectF(8, row.y(), 24, PART_HEIGHT), (Qt::AlignRight | Qt::AlignVCenter), part.number);
        const int wide = part.detail.isEmpty() ? 0 : (QFontMetrics(small).horizontalAdvance(part.detail) + 12);
        painter.drawText(QRectF((right - wide), row.y(), wide, PART_HEIGHT), (Qt::AlignRight | Qt::AlignVCenter), part.detail);
        const QFont font = fontOf(12.5, (part.isMain ? QFont::DemiBold : QFont::Normal));
        painter.setFont(font);
        painter.setPen(ink.strong);
        const QFontMetricsF metrics {font};
        const QRectF name {42, row.y(), static_cast<qreal>(right - wide - 42), PART_HEIGHT};
        painter.drawText(name, (Qt::AlignLeft | Qt::AlignVCenter), metrics.elidedText(part.name, Qt::ElideRight, name.width()));
        if (const qreal used = metrics.horizontalAdvance(part.name) + 8; !part.more.isEmpty() && (used < (name.width() - 40)))
        {
            painter.setPen(ink.faint);
            painter.drawText(name.adjusted(used, 0, 0, 0), (Qt::AlignLeft | Qt::AlignVCenter), metrics.elidedText(part.more, Qt::ElideRight, (name.width() - used)));
        }
    }
}

// ---- The mouse

int AboutPanel::partAt(const QPoint &pos) const
{
    const int index = (pos.y() >= 0) ? (pos.y() / PART_HEIGHT) : -1;
    return ((index >= 0) && (index < m_head.parts.size())) ? index : -1;
}

LookFor AboutPanel::lookAt(const QPoint &pos, int *place) const
{
    if (place)
        *place = -1;
    const auto found = [place](const int index, const LookFor &look)
    {
        if (place && !look.isEmpty())
            *place = index;
        return look;
    };
    if (m_titleRect.contains(pos))
        return found(0, m_head.titleLook);
    if (m_partsTitleRect.contains(pos) && (pos.x() <= (m_partsTitleRect.left() + QFontMetrics(fontOf(12, QFont::DemiBold)).horizontalAdvance(m_head.partsTitle))))
        return found(1, m_head.partsLook);
    for (qsizetype i = 0; i < std::min(m_secondRects.size(), m_head.secondSpots.size()); ++i)
    {
        if (m_secondRects[i].contains(pos))
            return found((2 + static_cast<int>(i)), m_head.secondSpots[i].look);
    }
    return {};
}

int AboutPanel::scoreAt(const QPoint &pos) const
{
    for (qsizetype i = 0; i < std::min(m_scoreRects.size(), m_head.scores.size()); ++i)
    {
        if (m_scoreRects[i].contains(pos) && !m_head.scores[i].link.isEmpty())
            return static_cast<int>(i);
    }
    return -1;
}

int AboutPanel::factAt(const QPoint &pos, int *spot) const
{
    if (spot)
        *spot = -1;
    int x = 0;
    for (const Column &column : m_columns)
    {
        int y = 0;
        for (const int i : column.facts)
        {
            if (i >= m_facts.size())
                return -1;
            const int high = factHeight(m_facts[i], m_columnWidth);
            if (QRect(x, y, m_columnWidth, high).contains(pos))
            {
                const AboutFacts::Fact &fact = m_facts[i];
                const int top = y + drawText(nullptr, QRectF(0, 0, m_columnWidth, 100), fact.label, fontOf(10.5, QFont::Medium), {}, 1) + 1;
                if (!fact.faces.isEmpty())
                {
                    const int j = (pos.y() - top - 1) / FACE_ROW;
                    if (spot && (pos.y() > top) && (j < std::min(fact.faces.size(), fact.spots.size())))
                        *spot = j;
                    return i;
                }
                for (int j = 0; spot && (j < fact.spots.size()); ++j)
                {
                    QList<QRectF> places;
                    drawText(nullptr, QRectF(x, top, m_columnWidth, 1000), fact.text, figures(fontOf(12.5)), {}, fact.lines, nullptr, {fact.spots[j].from, fact.spots[j].length}, &places);
                    if (std::ranges::any_of(places, [&pos](const QRectF &place) { return place.contains(pos); }))
                        *spot = j;
                }
                return i;
            }
            y += high + FACT_GAP;
        }
        x += m_columnWidth + COLUMN_GAP;
    }
    return -1;
}

bool AboutPanel::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_partsView->viewport())
    {
        const auto lookOf = [this](const int part) { return (part >= 0) ? m_head.parts[part].look : LookFor(); };
        if ((event->type() == QEvent::MouseMove) || (event->type() == QEvent::Leave))
        {
            const int part = (event->type() == QEvent::Leave) ? -1 : partAt(m_partsView->toContent(static_cast<QMouseEvent *>(event)->position().toPoint()));
            if (part != m_hoveredPart)
            {
                m_hoveredPart = part;
                m_partsView->viewport()->setCursor(lookOf(part).isEmpty() ? Qt::ArrowCursor : Qt::PointingHandCursor);
                m_partsView->viewport()->update();
            }
        }
        else if (event->type() == QEvent::MouseButtonRelease)
        {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            if (const LookFor look = lookOf(partAt(m_partsView->toContent(mouse->position().toPoint()))); (mouse->button() == Qt::LeftButton) && !look.isEmpty())
            {
                emit lookRequested(look);
                return true;
            }
        }
        else if (event->type() == QEvent::ToolTip)
        {
            const auto *help = static_cast<QHelpEvent *>(event);
            const LookFor look = lookOf(partAt(m_partsView->toContent(help->pos())));
            QToolTip::showText(help->globalPos(), (look.isEmpty() ? QString() : look.tip()), this);
            return true;
        }
        return QWidget::eventFilter(watched, event);
    }
    if (watched != m_factsView->viewport())
        return QWidget::eventFilter(watched, event);

    if (event->type() == QEvent::MouseMove)
    {
        int spot = -1;
        const int fact = factAt(m_factsView->toContent(static_cast<QMouseEvent *>(event)->position().toPoint()), &spot);
        if ((fact != m_hovered) || (spot != m_hoveredSpot))
        {
            m_hovered = fact;
            m_hoveredSpot = spot;
            m_factsView->viewport()->setCursor(((fact >= 0) && (!m_facts[fact].link.isEmpty() || (spot >= 0))) ? Qt::PointingHandCursor : Qt::ArrowCursor);
            m_factsView->viewport()->update();
        }
    }
    else if (event->type() == QEvent::Leave)
    {
        m_hovered = -1;
        m_hoveredSpot = -1;
        m_factsView->viewport()->update();
    }
    else if (event->type() == QEvent::MouseButtonRelease)
    {
        const auto *mouse = static_cast<QMouseEvent *>(event);
        int spot = -1;
        const int fact = factAt(m_factsView->toContent(mouse->position().toPoint()), &spot);
        if ((mouse->button() == Qt::LeftButton) && (spot >= 0))
        {
            emit lookRequested(m_facts[fact].spots[spot].look);
            return true;
        }
        if ((mouse->button() == Qt::LeftButton) && (fact >= 0) && !m_facts[fact].link.isEmpty())
        {
            openLink(m_facts[fact], mouse->globalPosition().toPoint());
            return true;
        }
    }
    else if (event->type() == QEvent::ToolTip)
    {
        // what didn't fit
        const auto *help = static_cast<QHelpEvent *>(event);
        int spot = -1;
        const int fact = factAt(m_factsView->toContent(help->pos()), &spot);
        bool isCut = false;
        if ((fact >= 0) && m_facts[fact].faces.isEmpty())
            drawText(nullptr, QRectF(0, 0, m_columnWidth, 1000), m_facts[fact].text, figures(fontOf(12.5)), {}, m_facts[fact].lines, &isCut);
        QToolTip::showText(help->globalPos(), (isCut ? m_facts[fact].text : (spot >= 0) ? m_facts[fact].spots[spot].look.tip() : QString()), this);
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

void AboutPanel::openLink(const AboutFacts::Fact &fact, const QPoint &globalPos)
{
    if (fact.link == u"folder:")
    {
        emit folderRequested(m_id);
    }
    else if (fact.link == u"user:")
    {
        // not one that ends with this function: the system's own menu only says what was chosen after that, and nobody was left to hear it (Dio, Jan 1)
        auto *menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        MoreFrom::fillMenu(menu, m_release.names, (m_id.isValid() ? Pictures::instance()->uploadersOf(m_id) : m_result.uploaders), [this](const MoreFrom &more) { emit moreRequested(more); });
        if (menu->isEmpty())
            menu->deleteLater();
        else
            menu->popup(globalPos);
    }
    else
    {
        QDesktopServices::openUrl(QUrl(fact.link));
    }
}

bool AboutPanel::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip)
    {
        const auto *help = static_cast<QHelpEvent *>(event);
        const bool isTitle = QRect(m_textRect.topLeft(), QSize(m_textRect.width(), 60)).contains(help->pos());
        const BitTorrent::Torrent *torrent = this->torrent();
        const LookFor look = lookAt(help->pos());
        QStringList lines;
        if (!look.isEmpty())
            lines.append(look.tip());
        if (const int score = scoreAt(help->pos()); score >= 0)
            lines.append(m_head.scores[score].link.contains(u"imdb.com") ? tr("Open its page on IMDb") : tr("Open its page on Rotten Tomatoes"));
        if (isTitle && (torrent || !m_result.name.isEmpty()))
            lines.append(torrent ? torrent->name() : m_result.name);
        QToolTip::showText(help->globalPos(), lines.join(u'\n'), this);
        return true;
    }
    return QWidget::event(event);
}

void AboutPanel::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint pos = event->position().toPoint();
    int place = -1;
    lookAt(pos, &place);
    if (const int score = scoreAt(pos); (place < 0) && (score >= 0))
        place = FIRST_SCORE + score;
    setCursor(((place >= 0) || (m_isStoryCut && m_storyRect.contains(pos))) ? Qt::PointingHandCursor : Qt::ArrowCursor);
    if (place != m_hoveredPlace)
    {
        m_hoveredPlace = place;
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void AboutPanel::leaveEvent(QEvent *event)
{
    unsetCursor();
    if (std::exchange(m_hoveredPlace, -1) >= 0)
        update();
    QWidget::leaveEvent(event);
}

void AboutPanel::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
    {
        const QPoint pos = event->position().toPoint();
        if (m_isStoryCut && m_storyRect.contains(pos))
            return showStory(event->globalPosition().toPoint());
        if (const int score = scoreAt(pos); score >= 0)
        {
            QDesktopServices::openUrl(QUrl(m_head.scores[score].link));
            return;
        }
        if (const LookFor look = lookAt(pos); !look.isEmpty())
        {
            emit lookRequested(look);
            return;
        }
    }
    QWidget::mouseReleaseEvent(event);
}

// All of it, for as long as nobody clicks elsewhere
void AboutPanel::showStory(const QPoint &globalPos)
{
    auto *popup = new QFrame(this, Qt::Popup);
    popup->setAttribute(Qt::WA_DeleteOnClose);
    auto *layout = new QVBoxLayout(popup);
    layout->setContentsMargins(16, 14, 16, 14);
    auto *label = new QLabel(m_head.story, popup);
    label->setFont(fontOf(13));
    label->setWordWrap(true);
    label->setFixedWidth(430);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(label);
    popup->adjustSize();
    popup->move(globalPos.x() - 40, (mapToGlobal(m_storyRect.topLeft()).y() - popup->height() - 6));
    popup->show();
}

void AboutPanel::contextMenuEvent(QContextMenuEvent *event)
{
    if (!isThere())
        return;
    QString label;
    QString text;
    if (const QPoint pos = m_factsView->viewport()->mapFromGlobal(event->globalPos()); m_factsView->isVisible() && m_factsView->viewport()->rect().contains(pos))
    {
        if (const int fact = factAt(m_factsView->toContent(pos)); fact >= 0)
        {
            label = m_facts[fact].label;
            text = (m_facts[fact].link.startsWith(u"http") ? m_facts[fact].link : m_facts[fact].text);
        }
    }
    else if (m_storyRect.contains(event->pos()))
    {
        label = tr("Description");
        text = m_head.story;
    }
    else if (m_textRect.contains(event->pos()))
    {
        label = tr("Title");
        text = m_head.title;
    }
    if (!m_id.isValid())
    {
        auto *menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        if (!text.isEmpty())
            menu->addAction(tr("Copy %1").arg(label), this, [text] { QGuiApplication::clipboard()->setText(text); });
        menu->addAction(tr("Copy Name"), this, [name = m_result.name] { QGuiApplication::clipboard()->setText(name); });
        menu->popup(event->globalPos());
        return;
    }
    auto *choice = new AboutChoice(label, text, this);
    connect(choice, &AboutChoice::changed, this, [this]
    {
        readContent();
        readPictures();
    });
    choice->popup(event->globalPos());
}
