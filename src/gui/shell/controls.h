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
#include <utility>

#include <QAbstractButton>
#include <QFrame>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QWidget>

#include "motion.h"

class QAbstractItemView;
class QColor;
class QLayout;
class QMenu;
class QPainter;
class QPointF;
class QRectF;
class QTimer;
class QVBoxLayout;

// A small rounded button: a filter that's on, a recent search, a choice with a menu
class Pill final : public QAbstractButton
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Pill)

public:
    explicit Pill(const QString &text = {}, const QString &symbol = {}, QWidget *parent = nullptr);

    void setSymbol(const QString &symbol);
    void setMenu(QMenu *menu);              // it opens under the pill, which gets a small arrow
    void setArrow(bool hasArrow);
    void setClosable(bool isClosable);      // with a cross at its end
    void setOn(bool isOn);                  // in the accent color
    void setProminent(bool isProminent);    // the one thing to do here
    void setWordless(bool isWordless);      // only its symbol, where there's no room for more
    int wholeWidth() const;                 // with its words
    // Takes the place of a button of the app's own and does what that one does
    static Pill *insteadOf(QAbstractButton *button, const QString &text, const QString &symbol = {});

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void closeClicked();

protected:
    void changeEvent(QEvent *event) override;
    void enterEvent(QEnterEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    QRectF closeRect() const;
    QString words() const;

    QString m_symbol;
    QPointer<QMenu> m_menu;
    bool m_hasArrow = false;
    bool m_isClosable = false;
    bool m_isOn = false;
    bool m_isProminent = false;
    bool m_isWordless = false;
    bool m_isCloseHovered = false;
    bool m_isClosePressed = false;
    Motion::Value m_warmth;
};

// In a row that gets longer than its page is wide, the pills with a symbol go without their words
class TightRow final : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(TightRow)

public:
    TightRow(QWidget *page, QLayout *row);

private:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void look();

    QWidget *m_page = nullptr;
    QLayout *m_row = nullptr;
};

// A few views of the same thing side by side. The knob glides to the one that's chosen. Without room for all of them, it's one with a menu
class SegmentedBar final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SegmentedBar)

public:
    explicit SegmentedBar(const QStringList &names, QWidget *parent = nullptr);

    int current() const;
    void setCurrent(int index);         // -1: none of them
    QList<std::pair<QString, QRect>> places() const;

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void clicked(int index);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    QRectF placeOf(int index) const;
    int at(const QPointF &pos) const;
    double room() const;                // beside each word
    bool isFolded() const;
    QRectF foldedPlace() const;
    void showMenu();

    QStringList m_names;
    int m_current = -1;
    int m_hovered = -1;
    Motion::Value m_left;
    Motion::Value m_width;
    Motion::Value m_shown;
};

// A piece of paper that belongs to a button and is gone with a click elsewhere
class Popover final : public QFrame
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Popover)

public:
    explicit Popover(QWidget *parent);

    QVBoxLayout *content() const;
    void popUp(QWidget *anchor);            // under it, or above when there's no room

signals:
    void closed();

protected:
    void hideEvent(QHideEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    QVBoxLayout *m_layout = nullptr;
};

// A line across the page about something that went wrong, with what can be done about it
class Banner final : public QFrame
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(Banner)

public:
    explicit Banner(QWidget *parent = nullptr);

protected:
    void paintEvent(QPaintEvent *event) override;
};

// A few words in the middle of a list that's empty: why it is
class EmptyWords final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(EmptyWords)

public:
    EmptyWords(QAbstractItemView *view, std::function<QString ()> words);

    void look();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    QAbstractItemView *m_view;
    std::function<QString ()> m_words;
};

// What stands where there's nothing yet: a picture, what this place is for, and the way to begin
class EmptyState final : public QWidget
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(EmptyState)

public:
    // Without a symbol it's the glider
    EmptyState(const QString &symbol, const QString &title, const QString &text, QWidget *parent = nullptr);

    void setTexts(const QString &title, const QString &text);
    void addButton(QAbstractButton *button);
    void setBusy(bool isBusy);          // a wheel that turns instead of the picture

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    QString m_symbol;
    QString m_title;
    QString m_text;
    QAbstractButton *m_button = nullptr;
    QTimer *m_spin = nullptr;
    int m_turn = 0;
};

namespace Shell
{
    // Sugarclick's glider, in its blue
    void paintGlider(QPainter *painter, const QRectF &rect);
    // The system's little wheel, one of its eight steps
    void paintWheel(QPainter *painter, const QPointF &middle, double radius, const QColor &color, int turn);
}
