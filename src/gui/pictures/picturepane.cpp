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
#include "picturepane.h"

#include <algorithm>
#include <cmath>

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QImageReader>
#include <QKeyEvent>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSlider>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include "base/global.h"
#include "gui/shell/controls.h"
#include "gui/shell/shellstyle.h"
#include "gui/shell/symbols.h"
#include "gui/uithememanager.h"
#include "picturerow.h"
#include "pictureswipe.h"
#include "sampleview.h"

using namespace std::chrono_literals;

namespace
{
    // "1:04:09", "3:20"
    QString clock(const double seconds)
    {
        const int all = std::max(0, static_cast<int>(seconds));
        const QString rest = u"%1:%2"_s.arg(((all / 60) % 60), ((all >= 3600) ? 2 : 1), 10, u'0').arg((all % 60), 2, 10, u'0');
        return (all >= 3600) ? (QString::number(all / 3600) + u':' + rest) : rest;
    }
}

// A small drawn button that only shows its edge when the mouse is on it
class GlyphButton final : public QAbstractButton
{
public:
    enum class Glyph
    {
        Play,
        Pause,
        Sound
    };

    GlyphButton(const Glyph glyph, QWidget *parent)
        : QAbstractButton(parent)
        , m_glyph {glyph}
    {
        setFixedSize(28, 28);
        setFocusPolicy(Qt::NoFocus);
        setAttribute(Qt::WA_Hover);
    }

    void setGlyph(const Glyph glyph)
    {
        if (glyph == m_glyph)
            return;
        m_glyph = glyph;
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter {this};
        painter.setRenderHint(QPainter::Antialiasing);
        const QColor ink = Shell::ink(palette());
        if (underMouse())
        {
            painter.setPen(Qt::NoPen);
            painter.setBrush(isDown() ? Shell::faded(ink, 0.18) : Shell::fill(palette()));
            painter.drawEllipse(rect().adjusted(1, 1, -1, -1));
        }
        const QString symbol = (m_glyph == Glyph::Play) ? u"play.fill"_s : (m_glyph == Glyph::Pause) ? u"pause.fill"_s
            : isChecked() ? u"speaker.slash.fill"_s : u"speaker.wave.2.fill"_s;
        Symbols::paint(&painter, rect(), symbol, 14, ink, 600);
    }

private:
    Glyph m_glyph;
};

// The large picture, or the sample in its place
class PictureStage final : public QWidget
{
public:
    PictureStage(PicturePane *pane, const bool isDark)
        : QWidget(pane)
        , m_pane {pane}
        , m_isDark {isDark}
        , m_view {SampleView::create(this)}
        , m_swipe {new PictureSwipe(this)}
    {
        m_view->hide();
        connect(m_swipe, &PictureSwipe::moved, this, qOverload<>(&QWidget::update));
        connect(m_swipe, &PictureSwipe::settled, this, [this](const QString &, const int index) { m_pane->setCurrent(index); });
        setMouseTracking(true);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumSize(160, 90);
        connect(Pictures::instance(), &Pictures::bigReady, this, [this](const QString &small)
        {
            if (small == m_picture.small)
                loadBig();
        });
        connect(Pictures::instance(), &Pictures::pictureReady, this, [this](const QString &address)
        {
            if ((address == m_picture.small) || m_swipe->isMoving(KEY))
                update();
        });
    }

    SampleView *view() const { return m_view; }

    QSize sizeHint() const override { return {640, 360}; }

    void setPicture(const QList<Picture> &pictures, const int index, const PictureRow::Kind kind)
    {
        const Picture picture = pictures.value(index);
        m_pictures = pictures;
        m_index = index;
        m_count = static_cast<int>(pictures.size());
        m_kind = kind;
        if (picture == m_picture)
        {
            update();
            return;
        }
        m_picture = picture;
        m_big = {};
        ++m_turn;
        if (!picture.small.isEmpty())
            Pictures::instance()->fetchBig(picture);
        update();
    }

    void setText(const QString &text)
    {
        if (text == m_text)
            return;
        m_text = text;
        setAccessibleName(text);
        update();
    }

    void showView(const bool shown)
    {
        m_view->setVisible(shown);
        if (shown)
            m_view->raise();
    }

protected:
    void resizeEvent(QResizeEvent *) override
    {
        m_view->setGeometry(rect());
        if (!m_big.isNull())
            loadBig();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter {this};
        painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        const QColor ink = m_isDark ? QColor(245, 245, 247) : palette().color(QPalette::WindowText);
        QColor back = m_isDark ? QColor(10, 10, 12) : ink;
        if (!m_isDark)
            back.setAlphaF(0.06f);
        QPainterPath frame;
        frame.addRoundedRect(QRectF(rect()), 9, 9);
        painter.fillPath(frame, back);
        painter.setClipPath(frame);

        const auto pictureAt = [this](const int index)
        {
            if ((index == m_index) && !m_big.isNull())
                return m_big;
            const QString small = m_pictures.value(index).small;
            return small.isEmpty() ? QPixmap() : Pictures::instance()->pixmap(small, size(), devicePixelRatioF());
        };
        const auto paintPicture = [this, &painter](const QPixmap &picture, const int by)
        {
            const QSize fitted = picture.deviceIndependentSize().toSize().scaled(size(), Qt::KeepAspectRatio);
            painter.drawPixmap(QRect(QPoint((((width() - fitted.width()) / 2) + by), ((height() - fitted.height()) / 2)), fitted), picture);
        };
        const bool isMoving = m_swipe->isMoving(KEY) && (m_count > 1);
        const double position = isMoving ? m_swipe->position() : m_index;
        const int first = std::clamp(static_cast<int>(std::floor(position)), 0, std::max(0, (m_count - 1)));
        const QPixmap picture = pictureAt(first);
        if (isMoving)
        {
            const int by = qRound((position - first) * (width() + 12));
            if (!picture.isNull())
                paintPicture(picture, -by);
            if (const QPixmap next = (first < (m_count - 1)) ? pictureAt(first + 1) : QPixmap(); !next.isNull())
                paintPicture(next, (width() + 12 - by));
        }
        else if (!picture.isNull())
        {
            paintPicture(picture, 0);
        }
        else
        {
            QColor faint = ink;
            faint.setAlphaF(0.32f);
            painter.save();
            painter.translate((width() / 2.0), (height() / 2.0) - (m_text.isEmpty() ? 0 : 16));
            painter.scale(1.7, 1.7);
            PictureRow::paintKind(&painter, QRect(-10, -10, 20, 20), m_kind, faint);
            painter.restore();
        }

        if (!m_text.isEmpty())
        {
            const QRect words = rect().adjusted(24, 0, -24, 0);
            const QRect needed = fontMetrics().boundingRect(words, (Qt::AlignCenter | Qt::TextWordWrap), m_text);
            if (picture.isNull())
            {
                painter.setPen(ink);
                painter.drawText(QRect(words.left(), ((height() / 2) + 12), words.width(), (needed.height() + 8)), (Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap), m_text);
            }
            else
            {
                const QRect plate = needed.adjusted(-14, -9, 14, 9);
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(18, 18, 18, 205));
                painter.drawRoundedRect(plate, 8, 8);
                painter.setPen(QColor(245, 245, 245));
                painter.drawText(needed.adjusted(-2, -2, 2, 2), (Qt::AlignCenter | Qt::TextWordWrap), m_text);
            }
        }

        if (m_count > 1)
        {
            for (const int side : {-1, 1})
            {
                const QPointF middle {((side < 0) ? 28.0 : (width() - 28.0)), (height() / 2.0)};
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(18, 18, 18, ((m_hover == side) ? 225 : 150)));
                painter.drawEllipse(middle, 17, 17);
                painter.setPen(QPen(QColor(245, 245, 245), 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
                painter.drawPolyline(QPolygonF {{(middle.x() - (side * 2.5)), (middle.y() - 6)}, {(middle.x() + (side * 3.5)), middle.y()}, {(middle.x() - (side * 2.5)), (middle.y() + 6)}});
            }
            const QString text = PicturePane::tr("%1 of %2").arg(QString::number(m_index + 1), QString::number(m_count));
            const QRect plate {((width() - fontMetrics().horizontalAdvance(text)) / 2) - 9, (height() - fontMetrics().height() - 12), (fontMetrics().horizontalAdvance(text) + 18), (fontMetrics().height() + 4)};
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(18, 18, 18, 175));
            painter.drawRoundedRect(plate, 6, 6);
            painter.setPen(QColor(245, 245, 245));
            painter.drawText(plate, Qt::AlignCenter, text);
        }
    }

    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (event->buttons().testFlag(Qt::LeftButton) && m_swipe->move(event->position()))
            return;
        const double x = event->position().x();
        const int hover = (m_count < 2) ? 0 : (x < 60) ? -1 : (x > (width() - 60)) ? 1 : 0;
        setCursor(((m_count > 1) || m_pane->isSampling()) ? Qt::PointingHandCursor : Qt::ArrowCursor);
        if (hover != m_hover)
        {
            m_hover = hover;
            update();
        }
    }

    void leaveEvent(QEvent *) override
    {
        m_hover = 0;
        update();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton)
            m_swipe->press(event->position(), under());
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if ((event->button() != Qt::LeftButton) || m_swipe->release() || !rect().contains(event->position().toPoint()))
            return;
        if (m_view->isVisible())
            m_pane->togglePlaying();
        else
            m_pane->step((event->position().x() < (width() / 3.0)) ? -1 : 1);
    }

    void wheelEvent(QWheelEvent *event) override
    {
        if (m_swipe->wheel(event, under()))
            event->accept();
        else
            QWidget::wheelEvent(event);
    }

private:
    static inline const QString KEY = u"stage"_s;

    PictureSwipe::On under() const
    {
        // a sample has its own bar to move along
        return m_view->isVisible() ? PictureSwipe::On() : PictureSwipe::On {.key = KEY, .count = m_count, .current = m_index, .width = width()};
    }

    // read at the size it's shown, away from the window's own thread
    void loadBig()
    {
        const Path file = Pictures::instance()->bigFile(m_picture);
        if (file.isEmpty())
            return;
        const int turn = ++m_turn;
        const QSize most = size() * devicePixelRatioF();
        QThreadPool::globalInstance()->start([self = QPointer<PictureStage>(this), file, turn, most, ratio = devicePixelRatioF()]
        {
            QImageReader reader {file.data()};
            reader.setDecideFormatFromContent(true);
            reader.setAutoTransform(true);
            if (const QSize whole = reader.size(); whole.isValid() && ((whole.width() > most.width()) || (whole.height() > most.height())))
                reader.setScaledSize(whole.scaled(most, Qt::KeepAspectRatio));
            QImage image = reader.read();
            image.setDevicePixelRatio(ratio);
            QMetaObject::invokeMethod(qApp, [self, image, turn]
            {
                if (self && (self->m_turn == turn) && !image.isNull())
                {
                    self->m_big = QPixmap::fromImage(image);
                    self->update();
                }
            }, Qt::QueuedConnection);
        });
    }

    PicturePane *m_pane = nullptr;
    SampleView *m_view = nullptr;
    PictureSwipe *m_swipe = nullptr;
    QList<Picture> m_pictures;
    Picture m_picture;
    QPixmap m_big;
    QString m_text;
    PictureRow::Kind m_kind = PictureRow::Kind::Other;
    int m_index = 0;
    int m_count = 0;
    int m_hover = 0;
    int m_turn = 0;
    bool m_isDark = false;          // like a screen in a dark room
};

// All of them, small. The one that's open stays in the middle
class PictureStrip final : public QWidget
{
public:
    explicit PictureStrip(PicturePane *pane)
        : QWidget(pane)
        , m_pane {pane}
    {
        setFixedHeight(HEIGHT + 6);
        setCursor(Qt::PointingHandCursor);
        connect(Pictures::instance(), &Pictures::pictureReady, this, [this](const QString &address)
        {
            if (std::ranges::any_of(asConst(m_pictures), [&address](const Picture &p) { return p.small == address; }))
                update();
        });
    }

    void setPictures(const QList<Picture> &pictures, const int current)
    {
        m_pictures = pictures;
        m_current = current;
        setVisible(pictures.size() > 1);
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter {this};
        painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        QColor back = palette().color(QPalette::WindowText);
        back.setAlphaF(0.08f);
        for (int i = 0; i < m_pictures.size(); ++i)
        {
            const QRect place = placeOf(i);
            if (!place.intersects(rect()))
                continue;
            QPainterPath frame;
            frame.addRoundedRect(QRectF(place), 5, 5);
            painter.save();
            painter.setClipPath(frame);
            painter.fillPath(frame, back);
            if (const QPixmap small = Pictures::instance()->pixmap(m_pictures[i].small, place.size(), devicePixelRatioF(), true); !small.isNull())
                painter.drawPixmap(place, small);
            painter.restore();
            if (i == m_current)
            {
                painter.setPen(QPen(palette().color(QPalette::Active, QPalette::Highlight), 2.5));
                painter.setBrush(Qt::NoBrush);
                painter.drawRoundedRect(QRectF(place).adjusted(-1, -1, 1, 1), 6, 6);
            }
        }
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        for (int i = 0; i < m_pictures.size(); ++i)
        {
            if (placeOf(i).contains(event->position().toPoint()))
                return m_pane->setCurrent(i);
        }
    }

    void wheelEvent(QWheelEvent *event) override
    {
        m_wheel += event->angleDelta().x() + event->angleDelta().y();
        while (std::abs(m_wheel) >= 60)
        {
            m_pane->step((m_wheel > 0) ? -1 : 1);
            m_wheel -= (m_wheel > 0) ? 60 : -60;
        }
        event->accept();
    }

private:
    static const int HEIGHT = 40;
    static const int WIDTH = 64;
    static const int STEP = WIDTH + 6;

    QRect placeOf(const int index) const
    {
        const int all = (static_cast<int>(m_pictures.size()) * STEP) - 6;
        int from = (width() - all) / 2;
        if (all > (width() - 6))
            from = std::clamp(((width() / 2) - (m_current * STEP) - (WIDTH / 2)), (width() - all - 3), 3);
        return {(from + (index * STEP)), 3, WIDTH, HEIGHT};
    }

    PicturePane *m_pane = nullptr;
    QList<Picture> m_pictures;
    int m_current = 0;
    int m_wheel = 0;
};

PicturePane::PicturePane(const Place place, QWidget *parent)
    : QFrame(parent)
    , m_place {place}
    , m_title {new QLabel(this)}
    , m_detail {new QLabel(this)}
    , m_stage {new PictureStage(this, (place == Place::Window))}
    , m_strip {new PictureStrip(this)}
    , m_playBar {new QWidget(this)}
    , m_playButton {new GlyphButton(GlyphButton::Glyph::Play, m_playBar)}
    , m_muteButton {new GlyphButton(GlyphButton::Glyph::Sound, m_playBar)}
    , m_slider {new QSlider(Qt::Horizontal, m_playBar)}
    , m_time {new QLabel(m_playBar)}
    , m_files {new QComboBox(this)}
    , m_sampleButton {new Pill(tr("Play a Sample"), u"play.fill"_s, this)}
    , m_downloadButton {new Pill(tr("Download"), u"arrow.down"_s, this)}
    , m_moreButton {new Pill({}, u"ellipsis"_s, this)}
    , m_timer {new QTimer(this)}
{
    setFocusPolicy(Qt::StrongFocus);
    // in the gallery it's the one that's selected, and has that one's menu
    setContextMenuPolicy((place == Place::Gallery) ? Qt::CustomContextMenu : Qt::PreventContextMenu);

    QFont bold = font();
    bold.setWeight(QFont::DemiBold);
    m_title->setFont(bold);
    m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_title->setVisible(place == Place::Gallery);
    m_detail->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_detail->setForegroundRole(QPalette::PlaceholderText);

    m_muteButton->setCheckable(true);
    m_muteButton->setToolTip(tr("Sound"));
    m_muteButton->setChecked(qEnvironmentVariableIsSet("SHAREWRIGHT_TEST_DIR"));    // tests run at night, too
    m_slider->setToolTip(tr("Pick another spot"));
    m_slider->setPageStep(60);
    auto *bar = new QHBoxLayout(m_playBar);
    bar->setContentsMargins(0, 0, 0, 0);
    bar->addWidget(m_playButton);
    bar->addWidget(m_slider, 1);
    bar->addWidget(m_time);
    bar->addWidget(m_muteButton);
    m_playBar->hide();
    m_files->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_files->setMinimumContentsLength(18);
    m_files->hide();

    m_moreButton->setToolTip(tr("More"));
    auto *menu = new QMenu(m_moreButton);
    m_moreButton->setMenu(menu);
    m_moreButton->setArrow(false);
    connect(menu, &QMenu::aboutToShow, this, [this, menu]
    {
        menu->clear();
        if (m_subject.canMakeStills)
            menu->addAction(tr("Get Stills from the File"), this, &PicturePane::stillsRequested);
        if (m_subject.canLookUp)
            menu->addAction(tr("Look Up Details"), this, &PicturePane::lookUpRequested);
        if (m_subject.canOpenPage)
            menu->addAction(tr("Open Page"), this, &PicturePane::pageRequested);
        if (m_current < m_subject.pictures.size())
        {
            if (const Path file = Pictures::instance()->bigFile(m_subject.pictures[m_current]); !file.isEmpty())
                menu->addAction(tr("Open This Picture"), this, [file] { QDesktopServices::openUrl(QUrl::fromLocalFile(file.data())); });
        }
    });

    auto *words = new QVBoxLayout;
    words->setSpacing(1);
    words->addWidget(m_title);
    words->addWidget(m_detail);
    auto *row = new QHBoxLayout;
    row->setSpacing(8);
    row->addLayout(words, 1);
    row->addWidget(m_files);
    row->addWidget(m_sampleButton);
    row->addWidget(m_downloadButton);
    row->addWidget(m_moreButton);
    auto *all = new QVBoxLayout(this);
    all->setContentsMargins(16, 14, 16, 10);
    all->setSpacing(8);
    all->addWidget(m_stage, 1);
    all->addWidget(m_playBar);
    all->addWidget(m_strip);
    all->addLayout(row);

    connect(m_sampleButton, &QAbstractButton::clicked, this, [this]
    {
        if (m_sample)
            stopSample();
        else
            emit sampleRequested();
    });
    connect(m_downloadButton, &QAbstractButton::clicked, this, &PicturePane::downloadRequested);
    connect(m_playButton, &QAbstractButton::clicked, this, &PicturePane::togglePlaying);
    connect(m_muteButton, &QAbstractButton::toggled, this, [this](const bool on) { m_stage->view()->setMuted(on); });
    connect(m_slider, &QSlider::sliderPressed, this, [this] { m_isSliding = true; });
    connect(m_slider, &QSlider::sliderMoved, this, [this](const int value) { m_time->setText(clock(value) + u" / "_s + clock(m_slider->maximum())); });
    connect(m_slider, &QSlider::sliderReleased, this, [this]
    {
        m_isSliding = false;
        jumpTo(m_slider->value());
    });
    connect(m_slider, &QSlider::actionTriggered, this, [this](const int action)
    {
        if ((action != QAbstractSlider::SliderMove) && (action != QAbstractSlider::SliderNoAction))
            jumpTo(m_slider->sliderPosition());
    });
    connect(m_files, &QComboBox::activated, this, [this](const int index)
    {
        if (!m_sample)
            return;
        m_stage->view()->close();
        m_wasOpened = false;
        m_sample->play(m_files->itemData(index).toInt(), -1);
        updateSample();
    });
    connect(m_timer, &QTimer::timeout, this, &PicturePane::updateSample);
    updateButtons();
}

PicturePane::~PicturePane()
{
    delete m_sample.data();
}

QString PicturePane::key() const
{
    return m_subject.key;
}

int PicturePane::current() const
{
    return m_current;
}

bool PicturePane::isArtwork() const
{
    return m_subject.isArtwork;
}

bool PicturePane::isSampling() const
{
    return !m_sample.isNull();
}

void PicturePane::show(const Subject &subject)
{
    if (subject.key != m_subject.key)
    {
        stopSample();
        m_current = subject.current;
        m_stage->setText({});
    }
    m_subject = subject;
    m_current = std::clamp(m_current, 0, std::max(0, (static_cast<int>(subject.pictures.size()) - 1)));
    m_title->setToolTip(subject.title);
    updateWords();
    updatePicture();
    updateButtons();
    QFrame::show();
}

// On one line each, as far as there's room
void PicturePane::updateWords()
{
    for (const auto &[label, text] : {std::pair(m_title, m_subject.title), std::pair(m_detail, m_subject.detail)})
    {
        label->setText(label->fontMetrics().elidedText(text, Qt::ElideRight, std::max(40, label->width())));
        label->setAccessibleName(text);
    }
    m_detail->setVisible(!m_subject.detail.isEmpty());
}

void PicturePane::resizeEvent(QResizeEvent *event)
{
    QFrame::resizeEvent(event);
    // the labels have their new width when the layout is through
    QMetaObject::invokeMethod(this, &PicturePane::updateWords, Qt::QueuedConnection);
}

void PicturePane::setCurrent(const int index)
{
    if (m_subject.pictures.isEmpty())
        return;
    const int count = static_cast<int>(m_subject.pictures.size());
    m_current = ((index % count) + count) % count;
    // looking at pictures again
    if (m_sample && m_sample->hasVideo())
        stopSample();
    updatePicture();
    emit currentChanged(m_subject.key, m_current);
}

void PicturePane::step(const int by)
{
    if (m_subject.pictures.size() > 1)
        setCurrent(m_current + by);
}

void PicturePane::setBusy(const QString &text)
{
    if (!m_sample)
        m_stage->setText(text);
}

void PicturePane::updatePicture()
{
    const QList<Picture> &pictures = m_subject.pictures;
    const PictureRow::Kind kind = m_subject.isMusic ? PictureRow::Kind::Music : PictureRow::kindOf(m_subject.title);
    m_stage->setPicture(pictures, m_current, kind);
    m_strip->setPictures(pictures, m_current);
    if (!m_sample)
        m_stage->setText(pictures.isEmpty() ? m_subject.note : QString());
    // the next one is ready when it's turned to
    if (pictures.size() > 1)
        Pictures::instance()->fetchBig(pictures[(m_current + 1) % pictures.size()]);
}

void PicturePane::updateButtons()
{
    m_sampleButton->setVisible(m_subject.canSample || m_sample);
    m_sampleButton->setText(m_sample ? tr("Stop") : tr("Play a Sample"));
    m_sampleButton->setSymbol(m_sample ? u"stop.fill"_s : u"play.fill"_s);
    m_downloadButton->setVisible(m_subject.canDownload);
    m_moreButton->setVisible(m_subject.canMakeStills || m_subject.canLookUp || m_subject.canOpenPage || !m_subject.pictures.isEmpty());
}

// ---- Samples

void PicturePane::play(Sample *sample)
{
    stopSample();
    sample->setParent(this);
    m_sample = sample;
    m_stage->setText(sample->message());
    m_wasOpened = false;
    connect(sample, &Sample::changed, this, &PicturePane::updateSample);
    m_timer->start(200ms);
    updateSample();
    updateButtons();
}

void PicturePane::stopSample()
{
    if (!m_sample)
        return;
    m_timer->stop();
    m_stage->view()->close();
    m_stage->showView(false);
    m_stage->setText({});
    m_playBar->hide();
    m_files->hide();
    m_files->clear();
    m_sample->disconnect(this);
    m_sample->deleteLater();
    m_sample = nullptr;
    m_wasOpened = false;
    updatePicture();
    updateButtons();
}

void PicturePane::togglePlaying()
{
    if (!m_sample)
    {
        if (m_subject.canSample)
            emit sampleRequested();
        return;
    }
    SampleView *view = m_stage->view();
    if (!m_wasOpened)
        return;
    if (view->isOver())
        view->seek(0);
    else
        view->setPlaying(!view->isPlaying());
    updateSample();
}

void PicturePane::jumpTo(const double at)
{
    if (!m_sample)
        return;
    SampleView *view = m_stage->view();
    const double from = m_sample->at();
    if (m_wasOpened && (at >= from) && (at < (from + (m_sample->partsReady() * 2) - 1)))
    {
        view->seek(at - from);
        return;
    }
    view->close();
    m_wasOpened = false;
    m_sample->play(m_sample->file(), at);
    updateSample();
}

void PicturePane::updateSample()
{
    if (!m_sample)
        return;

    SampleView *view = m_stage->view();
    const Sample::State state = m_sample->state();
    if ((state == Sample::State::Failed) && (m_sample->files().size() < 2))
    {
        // nothing else to try in it
        const QString why = m_sample->message();
        stopSample();
        m_stage->setText(why);
        return;
    }
    if ((state == Sample::State::Ready) && !m_wasOpened)
    {
        m_wasOpened = true;
        view->setMuted(m_muteButton->isChecked());
        view->open(m_sample->address());
    }

    // in an album or a season: which one
    if ((m_files->count() == 0) && (m_sample->files().size() > 1))
    {
        for (const Sample::File &file : asConst(m_sample->files()))
            m_files->addItem(file.name.section(u'/', -1), file.index);
        m_files->show();
    }
    if (m_files->count() > 0)
    {
        if (const int index = m_files->findData(m_sample->file()); (index >= 0) && (index != m_files->currentIndex()) && !m_files->view()->isVisible())
            m_files->setCurrentIndex(index);
    }

    const bool isMoving = m_wasOpened && view->isPlaying();
    const bool isOver = m_wasOpened && view->isOver();
    const QString problem = m_wasOpened ? view->problem() : QString();
    if (state == Sample::State::Failed)
        m_stage->setText(m_sample->message());
    else if (!problem.isEmpty())
        m_stage->setText(tr("It couldn't be played: %1").arg(problem));
    else if (isOver)
        m_stage->setText(tr("That was the sample. Pick another spot on the bar, or download it."));
    else if (state != Sample::State::Ready)
        m_stage->setText(m_sample->message());
    else if (view->time() <= 0)
        m_stage->setText(tr("Starting\u2026"));
    else
        m_stage->setText({});
    m_stage->showView(m_wasOpened && m_sample->hasVideo() && (view->time() > 0) && !isOver && problem.isEmpty() && (state != Sample::State::Failed));

    const double length = m_sample->length();
    m_playBar->setVisible((length > 0) && (state != Sample::State::Failed));
    if (length > 0)
    {
        const double now = m_sample->at() + (m_wasOpened ? view->time() : 0);
        if (!m_isSliding)
        {
            const QSignalBlocker blocker {m_slider};
            m_slider->setRange(0, static_cast<int>(length));
            m_slider->setValue(static_cast<int>(now));
            m_time->setText(clock(now) + u" / "_s + clock(length));
        }
        m_playButton->setGlyph(isMoving ? GlyphButton::Glyph::Pause : GlyphButton::Glyph::Play);
        m_playButton->setToolTip(isMoving ? tr("Pause") : tr("Play"));
    }
}

// ---- Keys

bool PicturePane::handleKey(const QKeyEvent *event)
{
    if (!isVisible() || (event->modifiers() & ~Qt::KeypadModifier))
        return false;
    switch (event->key())
    {
    case Qt::Key_Left:
        step(-1);
        return true;
    case Qt::Key_Right:
        step(1);
        return true;
    case Qt::Key_Space:
        // a picture that was opened with it goes with it, like in the Finder
        if ((m_place == Place::Window) && !m_sample)
            emit closeRequested();
        else
            togglePlaying();
        return true;
    case Qt::Key_Escape:
        if (m_sample && (m_place == Place::Gallery))
            stopSample();
        else
            emit closeRequested();
        return true;
    default:
        return false;
    }
}

void PicturePane::keyPressEvent(QKeyEvent *event)
{
    if (!handleKey(event))
        QFrame::keyPressEvent(event);
}

void PicturePane::hideEvent(QHideEvent *event)
{
    // another tab, or closed; a minimized window goes on playing
    if (!event->spontaneous())
        stopSample();
    QFrame::hideEvent(event);
}
