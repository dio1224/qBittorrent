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
#include "testhook.h"

#import <Cocoa/Cocoa.h>
#include <dlfcn.h>

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QEventLoop>
#include <QFile>
#include <QHelpEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollBar>
#include <QTabWidget>
#include <QTimer>
#include <QToolTip>
#include <QWidget>

using namespace Qt::Literals::StringLiterals;

namespace
{
    QJsonArray toArray(const QRect &rect)
    {
        return {rect.x(), rect.y(), rect.width(), rect.height()};
    }

    QString plain(QString text)
    {
        return text.remove(u'&');
    }
}

TestHook::TestHook(QObject *parent)
    : QObject(parent)
    , m_folder {qEnvironmentVariable("SHAREWRIGHT_TEST_DIR")}
{
    if (m_folder.isEmpty())
        return;
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] { look(); });
    timer->start(40);
}

void TestHook::look()
{
    QFile in {m_folder + u"/in.json"_s};
    if (m_isBusy || !in.exists() || !in.open(QIODevice::ReadOnly))
        return;
    const QJsonArray steps = QJsonDocument::fromJson(in.readAll()).array();
    in.close();
    in.remove();

    m_isBusy = true;
    QJsonArray answers;
    for (const QJsonValue &step : steps)
        answers.append(perform(step.toObject()));
    m_isBusy = false;
    QSaveFile out {m_folder + u"/out.json"_s};
    if (out.open(QIODevice::WriteOnly))
    {
        out.write(QJsonDocument(answers).toJson(QJsonDocument::Compact));
        out.commit();
    }
}

QWidget *TestHook::find(const QJsonObject &step) const
{
    const QString name = step[u"name"_s].toString();
    const QString kind = step[u"class"_s].toString();
    int n = step[u"n"_s].toInt();
    const QWidgetList all = QApplication::allWidgets();
    for (QWidget *widget : all)
    {
        if (!widget->isVisible())
            continue;
        const bool fits = name.isEmpty()
            ? (kind.isEmpty() ? (qobject_cast<QMainWindow *>(widget) != nullptr) : (QString::fromLatin1(widget->metaObject()->className()) == kind))
            : (widget->objectName() == name);
        if (fits && (n-- == 0))
            return widget;
    }
    return nullptr;
}

QJsonObject TestHook::perform(const QJsonObject &step)
{
    const QString what = step[u"do"_s].toString();
    const auto no = [&step](const QString &why) { return QJsonObject {{u"ok"_s, false}, {u"why"_s, why}, {u"step"_s, step}}; };
    const QJsonObject yes {{u"ok"_s, true}};

    if (what == u"wait")
    {
        QEventLoop loop;
        QTimer::singleShot(step[u"ms"_s].toInt(200), &loop, &QEventLoop::quit);
        loop.exec();
        return yes;
    }
    if (what == u"quit")
    {
        QTimer::singleShot(100, qApp, &QCoreApplication::quit);
        return yes;
    }
    if (what == u"action")
    {
        const QString text = step[u"text"_s].toString();
        for (QWidget *top : QApplication::topLevelWidgets())
        {
            for (QAction *action : top->findChildren<QAction *>())
            {
                if (plain(action->text()) == text)
                {
                    action->trigger();
                    return yes;
                }
            }
        }
        return no(u"no such action"_s);
    }

    if (what == u"submenu")
    {
        // one of a menu's entries, without opening the menu on the screen
        QJsonArray items;
        for (QWidget *top : QApplication::topLevelWidgets())
        {
            for (QMenu *menu : top->findChildren<QMenu *>())
            {
                if (plain(menu->title()) != step[u"title"_s].toString())
                    continue;
                emit menu->aboutToShow();
                for (QAction *action : menu->actions())
                {
                    items.append(QString(plain(action->text()) + (action->isChecked() ? u" *"_s : QString())));
                    if (plain(action->text()) == step[u"item"_s].toString())
                    {
                        action->trigger();
                        return yes;
                    }
                }
            }
        }
        return {{u"ok"_s, step[u"item"_s].toString().isEmpty()}, {u"items"_s, items}};
    }

    QWidget *widget = find(step);
    if (!widget)
        return no(u"no such widget"_s);

    if (what == u"tree")
    {
        QJsonArray list;
        const QWidget *window = widget->window();
        for (const QWidget *w : widget->findChildren<QWidget *>())
        {
            if (!w->isVisible() || (w->width() < 2))
                continue;
            QJsonObject o {{u"class"_s, QString::fromLatin1(w->metaObject()->className())}, {u"rect"_s, toArray(QRect(w->mapTo(window, QPoint(0, 0)), w->size()))}};
            if (!w->objectName().isEmpty())
                o[u"name"_s] = w->objectName();
            if (const auto *button = qobject_cast<const QAbstractButton *>(w))
                o[u"text"_s] = button->text();
            if (const auto *label = qobject_cast<const QLabel *>(w))
                o[u"text"_s] = label->text();
            if (!w->accessibleName().isEmpty())
                o[u"says"_s] = w->accessibleName();
            list.append(o);
        }
        return {{u"ok"_s, true}, {u"list"_s, list}};
    }
    if (what == u"grab")
    {
        // buttons and menus ask what the window looks like
        __block bool isSaved = false;
        const QString file = step[u"file"_s].toString();
        [NSApp.effectiveAppearance performAsCurrentDrawingAppearance:^{ isSaved = widget->grab().save(file); }];
        return isSaved ? yes : no(u"not saved"_s);
    }
    if (what == u"screen")
    {
        // as the screen shows it, with video; only works for windows of our own
        using Create = CGImageRef (*)(CGRect, uint32_t, uint32_t, uint32_t);
        const auto create = reinterpret_cast<Create>(dlsym(RTLD_DEFAULT, "CGWindowListCreateImage"));
        NSWindow *window = reinterpret_cast<NSView *>(widget->window()->winId()).window;
        if (!create || !window)
            return no(u"not possible here"_s);
        CGImageRef image = create(CGRectNull, 8 /* including window */, static_cast<uint32_t>(window.windowNumber), 1 /* no frame */);
        if (!image)
            return no(u"no picture"_s);
        NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc] initWithCGImage:image] autorelease];
        CGImageRelease(image);
        const bool isSaved = [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:step[u"file"_s].toString().toNSString() atomically:YES];
        return isSaved ? yes : no(u"not saved"_s);
    }
    if (what == u"resize")
    {
        widget->window()->resize(step[u"w"_s].toInt(1200), step[u"h"_s].toInt(800));
        return yes;
    }
    if (what == u"tab")
    {
        auto *tabs = qobject_cast<QTabWidget *>(widget);
        if (!tabs)
            return no(u"no tabs"_s);
        QJsonArray names;
        for (int i = 0; i < tabs->count(); ++i)
            names.append(tabs->tabText(i));
        if (step.contains(u"index"_s))
            tabs->setCurrentIndex(step[u"index"_s].toInt());
        return {{u"ok"_s, true}, {u"tabs"_s, names}, {u"current"_s, tabs->currentIndex()}};
    }
    if (what == u"press")
    {
        const QString text = step[u"text"_s].toString();
        for (QAbstractButton *button : widget->findChildren<QAbstractButton *>())
        {
            if (button->isVisible() && (plain(button->text()) == text))
            {
                if (!button->isEnabled())
                    return no(u"it's switched off"_s);
                button->click();
                return yes;
            }
        }
        return no(u"no such button"_s);
    }
    if (what == u"menu")
    {
        // a button's menu, without opening it on the screen
        for (QPushButton *button : widget->findChildren<QPushButton *>())
        {
            if (!button->menu() || (plain(button->text()) != step[u"text"_s].toString()))
                continue;
            emit button->menu()->aboutToShow();
            QJsonArray items;
            for (QAction *action : button->menu()->actions())
            {
                items.append(plain(action->text()));
                if (plain(action->text()) == step[u"item"_s].toString())
                {
                    action->trigger();
                    return yes;
                }
            }
            return {{u"ok"_s, false}, {u"items"_s, items}};
        }
        return no(u"no such menu"_s);
    }
    if (what == u"rect")
    {
        const auto *view = qobject_cast<QAbstractItemView *>(widget);
        if (!view)
            return no(u"no list"_s);
        const QModelIndex index = view->model()->index(step[u"row"_s].toInt(), step[u"column"_s].toInt());
        return {{u"ok"_s, index.isValid()}, {u"rect"_s, toArray(view->visualRect(index))}, {u"text"_s, index.data().toString()}
            , {u"rows"_s, view->model()->rowCount()}, {u"tip"_s, index.data(Qt::ToolTipRole).toString()}, {u"current"_s, view->currentIndex().row()}};
    }
    if (what == u"scroll")
    {
        auto *view = qobject_cast<QAbstractScrollArea *>(widget);
        if (!view)
            return no(u"nothing to scroll"_s);
        view->verticalScrollBar()->setValue(step[u"to"_s].toInt());
        return {{u"ok"_s, true}, {u"most"_s, view->verticalScrollBar()->maximum()}};
    }
    if (what == u"mouse")
    {
        // lists want it on what's inside them
        QWidget *target = widget;
        if (auto *area = qobject_cast<QAbstractScrollArea *>(widget))
            target = area->viewport();
        const QPointF pos {step[u"x"_s].toDouble(), step[u"y"_s].toDouble()};
        const QPointF global = target->mapToGlobal(pos);
        const QString type = step[u"type"_s].toString();
        const auto send = [target, pos, global](const QEvent::Type kind, const Qt::MouseButton button, const Qt::MouseButtons buttons)
        {
            QMouseEvent event {kind, pos, global, button, buttons, Qt::NoModifier};
            QCoreApplication::sendEvent(target, &event);
        };
        if ((type == u"move") || (type == u"click") || (type == u"double"))
            send(QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
        if ((type == u"click") || (type == u"double") || (type == u"press"))
            send(QEvent::MouseButtonPress, Qt::LeftButton, Qt::LeftButton);
        if (type == u"drag")
            send(QEvent::MouseMove, Qt::NoButton, Qt::LeftButton);
        if ((type == u"click") || (type == u"double") || (type == u"release"))
            send(QEvent::MouseButtonRelease, Qt::LeftButton, Qt::NoButton);
        if (type == u"double")
        {
            send(QEvent::MouseButtonDblClick, Qt::LeftButton, Qt::LeftButton);
            send(QEvent::MouseButtonRelease, Qt::LeftButton, Qt::NoButton);
        }
        if (type == u"leave")
        {
            QEvent event {QEvent::Leave};
            QCoreApplication::sendEvent(target, &event);
        }
        if (type == u"tip")
        {
            QHelpEvent event {QEvent::ToolTip, pos.toPoint(), global.toPoint()};
            QCoreApplication::sendEvent(target, &event);
            return {{u"ok"_s, true}, {u"text"_s, QToolTip::text()}};
        }
        return yes;
    }
    if (what == u"key")
    {
        const QKeySequence keys = QKeySequence::fromString(step[u"key"_s].toString());
        if (keys.isEmpty())
            return no(u"no such key"_s);
        const QKeyCombination key = keys[0];
        for (const QEvent::Type kind : {QEvent::KeyPress, QEvent::KeyRelease})
        {
            QKeyEvent event {kind, key.key(), key.keyboardModifiers()};
            QCoreApplication::sendEvent(widget, &event);
        }
        return yes;
    }
    return no(u"unknown"_s);
}
