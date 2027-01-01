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

#include <utility>

#include <QAbstractScrollArea>
#include <QHash>
#include <QIcon>
#include <QList>
#include <QString>

#include "motion.h"
#include "symbols.h"

class QTimer;

// The list on the left that everything is reached from: what kinds of downloads there are, the searches, the feeds. It only draws
// the rows it's given and says what somebody did with them
class Sidebar final : public QAbstractScrollArea
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Sidebar)

public:
    struct Row
    {
        QString id;
        QString name;
        QString detail;             // how many
        QString symbol;
        QIcon icon;                 // instead of a symbol
        Symbols::Tint tint = Symbols::Tint::Accent;
        QString tip;
        int depth = 0;
        bool isHeading = false;     // of a group that can be folded
        bool isFolded = false;
        bool isChosen = false;
        bool isBusy = false;
        bool canClose = false;

        bool operator==(const Row &other) const;
    };

    explicit Sidebar(QWidget *parent = nullptr);

    void setRows(const QList<Row> &rows);
    void reveal(const QString &id);         // scrolls there
    QList<std::pair<QString, QRect>> places() const;

signals:
    void activated(const QString &id, Qt::KeyboardModifiers modifiers);
    void closeRequested(const QString &id);
    void foldRequested(const QString &id);
    void menuRequested(const QString &id, const QPoint &globalPos);

protected:
    bool viewportEvent(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    struct Place
    {
        double y = 0;
        double opacity = 1;
    };

    int heightOf(int index) const;
    double now(double from, double to) const;
    int at(const QPoint &pos) const;
    QRect closeRect(int index) const;
    double yOf(int index) const;
    void place();
    void updateBar();
    void paintRow(QPainter &painter, const Row &row, double y, int height, double opacity, bool isHovered, bool isCloseHovered) const;

    QList<Row> m_rows;
    QHash<QString, Place> m_from;           // where everything was before the change
    QHash<QString, Place> m_to;
    QList<Row> m_leaving;                   // for as long as they fade
    Motion::Value m_change {1};
    double m_height = 0;
    QString m_hovered;
    bool m_isCloseHovered = false;
    QString m_pressed;
    bool m_isClosePressed = false;
    bool m_isWarm = false;
    QTimer *m_spin = nullptr;
    int m_turn = 0;
};
