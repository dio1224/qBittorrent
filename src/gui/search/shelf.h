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

#include <map>
#include <memory>

#include <QJsonArray>
#include <QList>
#include <QString>
#include <QWidget>

#include "gui/shell/motion.h"

// Dio: the films and shows of a person, or of a studio, side by side above the results of a search for them. A click on one of
// them looks for it
class Shelf final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Shelf)

public:
    explicit Shelf(const QString &person, QWidget *parent = nullptr);
    ~Shelf() override;

    QString person() const;
    QJsonArray works() const;           // for the phone

signals:
    void picked(const QString &title, int year, bool isShow);
    void changed();

protected:
    bool event(QEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    QSize sizeHint() const override;

private:
    struct Work
    {
        QString title;
        int year = 0;
        bool isShow = false;
        bool isOwned = false;
        QString poster;
    };

    void take(const QJsonArray &works);
    void updateSize();
    QRectF placeOf(int index) const;
    int at(const QPoint &pos) const;
    double most() const;                // how far it scrolls
    void page(int direction);
    void hover(int index);

    QString m_person;
    QList<Work> m_works;
    QJsonArray m_json;
    bool m_isKnown = false;
    bool m_isOpen = true;
    bool m_isWarm = false;
    int m_hovered = -1;
    int m_pressed = -1;
    Motion::Value m_scroll;
    Motion::Value m_height;
    std::map<int, std::unique_ptr<Motion::Value>> m_lifts;
};
