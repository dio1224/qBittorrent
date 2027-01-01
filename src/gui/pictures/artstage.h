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

#include <functional>

#include <QHash>
#include <QImage>
#include <QList>
#include <QPixmap>
#include <QString>
#include <QWidget>

#include "pictures.h"

class QTimer;

class ArrowButton;
class PictureSwipe;

// Dio: the picture beside the words. The artwork comes first, then everything else there is to see of it, one after another: with the
// arrows, two fingers or a drag. A click opens the one that's there large
class ArtStage final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ArtStage)

public:
    struct Show
    {
        QString key;                // the same one again stays at the picture that's open
        QImage cover;
        bool hasCover = false;      // it may still be on its way
        bool isSquare = false;
        QString symbol;             // for when there's nothing at all
        QList<Picture> pictures;
    };

    explicit ArtStage(QWidget *parent = nullptr);

    void show(const Show &show);
    void setOnPicture(bool isOnPicture);        // what's behind it

    int count() const;
    int current() const;
    int picture() const;            // of the pictures. -1: the artwork
    void setPicture(int picture);
    void step(int by);
    double ratio() const;           // how wide it likes to be for its height
    // Does the change when the next one has another shape, and so needs another place
    void setReshape(const std::function<void (const std::function<void ()> &change)> &reshape);

signals:
    void turned(int picture);
    void reshaped();                // now that it's here, it's known how wide it is
    void pressed();

protected:
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    bool isCover(int index) const;
    double ratioOf(int index) const;
    void setCurrent(int index);
    void place();
    void sayWhere();
    QPixmap pixmapOf(int index) const;

    Show m_show;
    std::function<void (const std::function<void ()> &)> m_reshape;
    int m_current = 0;
    bool m_isOnPicture = false;
    PictureSwipe *m_swipe = nullptr;
    ArrowButton *m_back = nullptr;
    ArrowButton *m_next = nullptr;
    QTimer *m_countTimer = nullptr;         // "2 of 7" goes again
    mutable QPixmap m_coverPixmap;
    mutable QHash<QString, double> m_ratios;
};
