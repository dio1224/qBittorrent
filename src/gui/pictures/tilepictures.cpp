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

#include "tilepictures.h"

#include <algorithm>

#include <QCoreApplication>
#include <QImage>
#include <QImageReader>
#include <QThread>
#include <QPainter>

#include "base/global.h"
#include "picturerow.h"

namespace
{
    const int SMALL_SIDE = 480;     // of the small pictures that are kept

    QImage filled(const QImage &picture, const QSize &pixels)
    {
        const QImage large = picture.scaled(pixels, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        // of a tall one the upper part says more than the middle
        const int left = (large.width() - pixels.width()) / 2;
        const int top = (large.height() - pixels.height()) / 3;
        return large.copy(left, top, pixels.width(), pixels.height());
    }

    QImage tileOf(const QImage &picture, const QSize &pixels)
    {
        const double shape = static_cast<double>(picture.width()) / picture.height();
        if (shape > 1.25)
            return filled(picture, pixels).convertToFormat(QImage::Format_RGB32);

        // a small copy made large again is as good as blurred
        QImage tile = filled(filled(picture, QSize(18, 11)), pixels).convertToFormat(QImage::Format_RGB32);
        QPainter painter {&tile};
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.fillRect(tile.rect(), QColor(0, 0, 0, 90));
        const QImage whole = picture.scaled(pixels, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        const int left = (pixels.width() - whole.width()) / 2;
        for (int i = 6; i > 0; --i)
            painter.fillRect(QRect((left - i), 0, (whole.width() + (2 * i)), pixels.height()), QColor(0, 0, 0, 18));
        painter.drawImage(left, ((pixels.height() - whole.height()) / 2), whole);
        return tile;
    }
}

TilePictures *TilePictures::instance()
{
    static TilePictures *one = new TilePictures;
    return one;
}

TilePictures::TilePictures()
    : QObject(qApp)
    , m_made {Pictures::roomForPixmaps()}
{
    m_pool.setMaxThreadCount(std::clamp((QThread::idealThreadCount() / 2), 4, 10));
    connect(Pictures::instance(), &Pictures::pictureReady, this, &TilePictures::ready);
    connect(Pictures::instance(), &Pictures::bigReady, this, &TilePictures::ready);
}

TilePictures::~TilePictures()
{
    m_pool.clear();
    m_pool.waitForDone();
}

QPixmap TilePictures::get(const Picture &picture, const QSize &box, const double ratio)
{
    if (picture.small.isEmpty())
        return {};

    // a few sizes do: the next larger one is drawn smaller
    static const QList<int> widths {100, 150, 220, 320, 420, 500};
    const auto next = std::ranges::lower_bound(widths, box.width());
    const int width = Pictures::instance()->isSettled(box) ? box.width() : (next == widths.cend()) ? widths.last() : *next;
    const QSize pixels = PictureRow::boxOf(qRound(width * ratio));

    // the small one is large enough for most of them
    const bool isLarge = pixels.width() > (SMALL_SIDE * 1.15);
    const auto keyOf = [&pixels, &picture](const bool fromBig) { return u"%1 %2 %3"_s.arg(QString::number(pixels.width()), QString::number(fromBig), picture.small); };
    if (const QPixmap *made = m_made.object(keyOf(isLarge)))
        return *made;

    auto *pictures = Pictures::instance();
    Path file;
    bool isBig = false;
    if (isLarge)
    {
        if (const Path big = pictures->bigFile(picture); !big.isEmpty() && !m_unreadable.contains(big.data()))
        {
            file = big;
            isBig = true;
        }
        else if (!m_bigAsked.contains(picture.small))
        {
            m_bigAsked.insert(picture.small);
            QMetaObject::invokeMethod(this, [picture] { Pictures::instance()->fetchBig(picture); }, Qt::QueuedConnection);
        }
    }
    const QString key = keyOf(isBig);
    if (const QPixmap *made = m_made.object(key))
        return *made;
    if (!isBig)
        file = pictures->smallFile(picture.small);
    if (file.isEmpty())
        pictures->fetch(picture.small);
    else if (!m_making.contains(key) && !m_unreadable.contains(file.data()))
        make(key, picture.small, file, pixels, ratio);

    // the closest there is, the last one made first
    const QStringList others = m_sizes.value(picture.small);
    for (auto iter = others.crbegin(); iter != others.crend(); ++iter)
    {
        if (const QPixmap *made = m_made.object(*iter))
            return *made;
    }
    return {};
}

void TilePictures::make(const QString &key, const QString &small, const Path &file, const QSize &pixels, const double ratio)
{
    m_making.insert(key);
    m_pool.start([this, key, small, file, pixels, ratio]
    {
        QImageReader reader {file.data()};
        reader.setDecideFormatFromContent(true);
        reader.setAutoTransform(true);
        if (const QSize whole = reader.size(); whole.isValid() && (whole.width() > (2 * pixels.width())) && (whole.height() > (2 * pixels.height())))
            reader.setScaledSize(whole.scaled((pixels * 2), Qt::KeepAspectRatioByExpanding));
        const QImage picture = reader.read();
        const QImage tile = (picture.isNull() || (picture.height() < 1)) ? QImage() : tileOf(picture, pixels);
        QMetaObject::invokeMethod(this, [this, key, small, file, tile, ratio]
        {
            m_making.remove(key);
            if (tile.isNull())
            {
                m_unreadable.insert(file.data());
            }
            else
            {
                auto *pixmap = new QPixmap(QPixmap::fromImage(tile));
                pixmap->setDevicePixelRatio(ratio);
                m_made.insert(key, pixmap, std::max<qsizetype>(1, (static_cast<qsizetype>(tile.width()) * tile.height() / 256)));
                QStringList &sizes = m_sizes[small];
                sizes.removeOne(key);
                sizes.append(key);
            }
            emit ready();
        }, Qt::QueuedConnection);
    });
}
