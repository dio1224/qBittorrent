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

#include <QUrl>
#include <QWidget>

// Dio: shows a sample. On the Mac with its own player; elsewhere the computer's usual one opens in its own window
class SampleView : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SampleView)

public:
    using QWidget::QWidget;

    static SampleView *create(QWidget *parent);

    virtual void open(const QUrl &address) = 0;
    virtual void close() = 0;
    virtual void setPlaying(bool playing) = 0;
    virtual void setMuted(bool muted) = 0;
    virtual void seek(double seconds) = 0;
    virtual bool isPlaying() const = 0;     // the picture is moving, not only meant to
    virtual bool isOver() const = 0;
    virtual double time() const = 0;        // seconds since the start of the clip
    virtual QString problem() const = 0;
};
