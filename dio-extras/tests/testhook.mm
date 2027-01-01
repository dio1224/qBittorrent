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

#include "gui/shell/nativemenus.h"

#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>
#include <dlfcn.h>
#include <typeinfo>

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QGroupBox>
#include <QHash>
#include <QHelpEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QLayout>
#include <QPointer>
#include <QScrollBar>
#include <QStyleHints>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>
#include <QWidget>

using namespace Qt::Literals::StringLiterals;

namespace
{
    // What opens a window that waits for an answer mustn't keep the next steps waiting, too
    void later(QAction *action) { QMetaObject::invokeMethod(action, &QAction::trigger, Qt::QueuedConnection); }
    void later(QAbstractButton *button) { QMetaObject::invokeMethod(button, &QAbstractButton::click, Qt::QueuedConnection); }

    QJsonArray toArray(const QRect &rect)
    {
        return {rect.x(), rect.y(), rect.width(), rect.height()};
    }

    QString plain(QString text)
    {
        return text.replace(u"&&"_s, u"\1"_s).remove(u'&').replace(u'\1', u'&');
    }

    // "text", "text *" when it's checked, "text (off)" when it can't be used; [title, [...]] for one that has more
    QJsonArray itemsOf(QMenu *menu)
    {
        QJsonArray items;
        for (QAction *action : menu->actions())
        {
            if (!action->isVisible())
                continue;
            const QString text = action->isSeparator() ? (action->text().isEmpty() ? u"-"_s : (u"--- "_s + action->text()))
                : (plain(action->text()) + (action->isChecked() ? u" *"_s : QString()) + (action->isEnabled() ? QString() : u" (off)"_s));
            if (action->menu())
            {
                emit action->menu()->aboutToShow();
                items.append(QJsonArray {text, itemsOf(action->menu())});
            }
            else
            {
                items.append(text);
            }
        }
        return items;
    }

    bool pick(QMenu *menu, QJsonArray path)
    {
        const QString text = path.takeAt(0).toString();
        for (QAction *action : menu->actions())
        {
            if (plain(action->text()) != text)
                continue;
            if (!path.isEmpty())
                return action->menu() && pick(action->menu(), path);
            if (!action->isEnabled())
                return false;
            later(action);
            return true;
        }
        return false;
    }
}

namespace
{
    // how often a window was told to follow the pointer, and the buttons of the mouse that isn't there
    int moves = 0;
    NSUInteger held = 0;
    bool isPointing = false;
    NSPoint pointer = NSZeroPoint;

    void pretendMouse()
    {
        static bool isPretending = false;
        if (isPretending)
            return;
        isPretending = true;
        method_setImplementation(class_getInstanceMethod(NSWindow.class, @selector(performWindowDragWithEvent:)), imp_implementationWithBlock(^(id, NSEvent *) { ++moves; }));
        method_setImplementation(class_getClassMethod(NSEvent.class, @selector(pressedMouseButtons)), imp_implementationWithBlock(^(id) { return held; }));
        const Method where = class_getClassMethod(NSEvent.class, @selector(mouseLocation));
        const auto original = reinterpret_cast<NSPoint (*)(id, SEL)>(method_getImplementation(where));
        method_setImplementation(where, imp_implementationWithBlock(^(id self) { return isPointing ? pointer : original(self, @selector(mouseLocation)); }));
    }
}

TestHook::TestHook(QObject *parent)
    : QObject(parent)
    , m_folder {qEnvironmentVariable("SHAREWRIGHT_TEST_DIR")}
{
    if (m_folder.isEmpty())
        return;
    // the system's own alerts would stand on the screen and wait for somebody
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] { look(); });
    timer->start(40);
}

// Somebody is working on this computer: they needn't see any of it
void TestHook::hide()
{
    for (NSWindow *window in NSApp.windows)
    {
        if (window.alphaValue == 0)
            continue;
        window.alphaValue = 0;
        window.ignoresMouseEvents = YES;
        [window orderBack:nil];
    }
}

void TestHook::look()
{
    if (m_isBusy)
        return;
    hide();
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
            ? (kind.isEmpty() ? (qobject_cast<QMainWindow *>(widget) != nullptr)
                : ((QString::fromLatin1(widget->metaObject()->className()) == kind) || QString::fromLatin1(typeid(*widget).name()).contains(QString::number(kind.size()) + kind)))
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
                    later(action);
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
                    if (!action->isSeparator() && (plain(action->text()) == step[u"item"_s].toString()))
                    {
                        later(action);
                        return yes;
                    }
                }
            }
        }
        return {{u"ok"_s, step[u"item"_s].toString().isEmpty()}, {u"items"_s, items}};
    }

    if (what == u"native")
    {
        // what the system's own menu would have in it
        for (QWidget *top : QApplication::topLevelWidgets())
        {
            // the ones that are in the menu bar first: older ones may still be around
            QList<QMenu *> menus;
            if (const auto *window = qobject_cast<QMainWindow *>(top))
            {
                for (const QAction *action : window->menuBar()->actions())
                    menus.append(action->menu());
            }
            for (QMenu *menu : menus + top->findChildren<QMenu *>())
            {
                if (!menu || (plain(menu->title()) != step[u"title"_s].toString()))
                    continue;
                NSMenu *native = menu->toNSMenu();
                if ([native.delegate respondsToSelector:@selector(menuNeedsUpdate:)])
                    [native.delegate menuNeedsUpdate:native];
                // that's when Qt puts the menus behind the entries
                if ([native.delegate respondsToSelector:@selector(menu:updateItem:atIndex:shouldCancel:)])
                {
                    for (NSInteger i = 0; i < native.numberOfItems; ++i)
                        [native.delegate menu:native updateItem:[native itemAtIndex:i] atIndex:i shouldCancel:NO];
                }
                [native update];
                QJsonArray items;
                for (NSMenuItem *item in native.itemArray)
                {
                    if (item.separatorItem)
                        items.append(u"-"_s);
                    else if (!item.hidden)
                        items.append(QString(QString::fromNSString(item.title) + (item.image ? (item.image.isTemplate ? u" [i]"_s : u" [color]"_s) : QString()) + ((item.keyEquivalent.length > 0) ? (u" key:"_s + QString::fromNSString(item.keyEquivalent)) : QString())
                            + (item.submenu ? u" >"_s : QString()) + ((item.state == NSControlStateValueOn) ? u" *"_s : QString()) + (item.enabled ? QString() : u" (off)"_s)));
                }
                return {{u"ok"_s, true}, {u"items"_s, items}};
            }
        }
        return no(u"no such menu"_s);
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
            if (!step[u"all"_s].toBool() && (!w->isVisible() || (w->width() < 2)))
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
            if (const auto *bar = qobject_cast<const QScrollBar *>(w); bar && step[u"all"_s].toBool())
                o[u"bar"_s] = QJsonArray {bar->minimum(), bar->maximum(), bar->pageStep(), bar->value(), bar->isVisible()
                    , bar->style()->styleHint(QStyle::SH_ScrollBar_Transient, nullptr, bar), bar->style()->pixelMetric(QStyle::PM_ScrollBarExtent, nullptr, bar), bar->style()->pixelMetric(QStyle::PM_ScrollView_ScrollBarOverlap, nullptr, bar)
                    , bar->isHidden(), bar->testAttribute(Qt::WA_WState_ExplicitShowHide), bar->parentWidget()->isHidden(), bar->parentWidget()->isVisible(), bar->parentWidget()->layout()->count(), bar->parentWidget()->maximumWidth(), bar->parentWidget()->maximumHeight()
                    , bar->sizeHint().width(), bar->sizeHint().height(), bar->maximumWidth(), bar->maximumHeight()};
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
        // glass is only made for a window that can be seen, so a sliver of it is: three points at the very edge of the last screen
        NSScreen *edge = NSScreen.screens.firstObject;
        for (NSScreen *screen in NSScreen.screens)
        {
            if (NSMaxX(screen.frame) > NSMaxX(edge.frame))
                edge = screen;
        }
        const NSRect before = window.frame;
        window.animationBehavior = NSWindowAnimationBehaviorNone;
        [window setFrameOrigin:NSMakePoint((NSMaxX(edge.frame) - 3), (NSMinY(edge.frame) - NSHeight(before) + 60))];
        window.alphaValue = 1;
        [window orderFrontRegardless];
        // as if somebody worked in it, without taking anything from whoever works in another app
        const bool isActive = step[u"active"_s].toBool(true);
        if (isActive)
        {
            [window becomeMainWindow];
            [window becomeKeyWindow];
        }
        // a window that has never been seen paints itself now
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        widget->window()->repaint();
        QEventLoop loop;
        QTimer::singleShot((step.contains(u"ms"_s) ? step[u"ms"_s].toInt() : 700), &loop, &QEventLoop::quit);
        loop.exec(QEventLoop::ExcludeUserInputEvents);
        CGImageRef image = create(CGRectNull, 8 /* including window */, static_cast<uint32_t>(window.windowNumber), 1 /* no frame */);
        const int occlusion = static_cast<int>(window.occlusionState);
        if (isActive)
        {
            [window resignKeyWindow];
            [window resignMainWindow];
        }
        window.alphaValue = 0;
        [window orderBack:nil];
        [window setFrameOrigin:before.origin];
        if (!image)
            return no(u"no picture"_s);
        NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc] initWithCGImage:image] autorelease];
        CGImageRelease(image);
        const bool isSaved = [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:step[u"file"_s].toString().toNSString() atomically:YES];
        return QJsonObject {{u"ok"_s, isSaved}, {u"alpha"_s, window.alphaValue}, {u"visible"_s, static_cast<bool>(window.visible)}, {u"space"_s, static_cast<bool>(window.onActiveSpace)}
            , {u"occlusion"_s, occlusion}, {u"mask"_s, static_cast<int>(window.styleMask)}
            , {u"frame"_s, QString::fromNSString(NSStringFromRect(window.frame))}, {u"content"_s, QString::fromNSString(NSStringFromRect(window.contentView.frame))}
            , {u"opaque"_s, static_cast<bool>(window.opaque)}, {u"toolbar"_s, static_cast<bool>(window.toolbar != nil)}, {u"key"_s, static_cast<bool>(window.keyWindow)}};
    }
    if (what == u"top")
    {
        // who gets a click in the bar at the top, and does it move the window? With "press" it's really sent there
        NSWindow *window = reinterpret_cast<NSView *>(widget->window()->winId()).window;
        NSView *frame = window.contentView.superview;
        pretendMouse();
        QJsonArray list;
        for (const QJsonValue &at : step[u"at"_s].toArray())
        {
            const NSPoint point = NSMakePoint(at.toArray()[0].toDouble(), (NSHeight(window.frame) - at.toArray()[1].toDouble()));
            NSView *hit = [frame hitTest:point];
            QJsonObject one {{u"at"_s, at}, {u"hit"_s, QString::fromNSString(NSStringFromClass(hit.class))}, {u"can"_s, static_cast<bool>(hit.mouseDownCanMoveWindow)}};
            if (step[u"press"_s].toBool())
            {
                const int before = moves;
                for (const NSEventType type : {NSEventTypeLeftMouseDown, NSEventTypeLeftMouseUp})
                {
                    [NSApp postEvent:[NSEvent mouseEventWithType:type location:point modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:window.windowNumber context:nil
                        eventNumber:0 clickCount:(step[u"double"_s].toBool() ? 2 : 1) pressure:((type == NSEventTypeLeftMouseDown) ? 1 : 0)] atStart:NO];
                }
                QEventLoop loop;
                QTimer::singleShot(60, &loop, &QEventLoop::quit);
                loop.exec();
                one[u"moves"_s] = moves - before;
            }
            list.append(one);
        }
        return {{u"ok"_s, true}, {u"list"_s, list}, {u"movable"_s, static_cast<bool>(window.movable)}, {u"byBackground"_s, static_cast<bool>(window.movableByWindowBackground)}};
    }
    if (what == u"menus")
    {
        // the system's own menus, as outside of the tests
        NativeMenus::install(true);
        return yes;
    }
    if (what == u"click")
    {
        // A click the way it really comes: through AppKit into the window, not straight to the widget. Who got what of it?
        class Witness final : public QObject
        {
        public:
            QJsonArray seen;
            bool eventFilter(QObject *watched, QEvent *event) override
            {
                static const QHash<int, QString> wanted {{QEvent::MouseButtonPress, u"press"_s}, {QEvent::MouseButtonRelease, u"release"_s}, {QEvent::MouseButtonDblClick, u"double"_s}
                    , {QEvent::ContextMenu, u"context"_s}, {QEvent::WindowActivate, u"activate"_s}, {QEvent::WindowDeactivate, u"deactivate"_s}, {QEvent::ApplicationStateChange, u"app state"_s}};
                const bool isMenu = qobject_cast<QMenu *>(watched) && ((event->type() == QEvent::Show) || (event->type() == QEvent::Hide) || (event->type() == QEvent::Close));
                if (wanted.contains(event->type()) || isMenu)
                {
                    const QString word = !isMenu ? wanted.value(event->type()) : (event->type() == QEvent::Show) ? u"menu shown"_s : (event->type() == QEvent::Hide) ? u"menu hidden"_s : u"menu closed"_s;
                    seen.append(u"%1 %2/%3 %4"_s.arg(QString::number(m_clock.elapsed()), QString::fromLatin1(watched->metaObject()->className()), watched->objectName(), word));
                }
                return false;
            }
            Witness() { m_clock.start(); }
            void note(const QString &what) { seen.append(u"%1 %2"_s.arg(QString::number(m_clock.elapsed()), what)); }
        private:
            QElapsedTimer m_clock;
        };
        const auto wait = [](const int ms)
        {
            QEventLoop loop;
            QTimer::singleShot(ms, &loop, &QEventLoop::quit);
            loop.exec();
        };
        NSWindow *window = reinterpret_cast<NSView *>(widget->window()->winId()).window;
        QPoint at = widget->mapTo(widget->window(), widget->rect().center());
        if (step.contains(u"at"_s))
            at = widget->mapTo(widget->window(), QPoint(step[u"at"_s].toArray()[0].toInt(), step[u"at"_s].toArray()[1].toInt()));
        if (const auto *view = qobject_cast<QAbstractItemView *>(widget); view && step.contains(u"row"_s))
        {
            // in the first column that's there to be seen
            QRect row;
            for (int column = step[u"column"_s].toInt(); (row.width() < 60) && (column < view->model()->columnCount()); ++column)
                row = view->visualRect(view->model()->index(step[u"row"_s].toInt(), column));
            at = view->viewport()->mapTo(widget->window(), QPoint((row.left() + std::min(200, (row.width() / 2))), row.center().y()));
        }
        const NSPoint point = NSMakePoint(at.x(), (NSHeight(window.contentView.frame) - at.y()));
        pointer = [window convertPointToScreen:point];
        isPointing = true;
        const bool isRight = step[u"right"_s].toBool();
        const auto send = [&](const NSEventType type)
        {
            held = (type == NSEventTypeLeftMouseDown) ? 1 : (type == NSEventTypeRightMouseDown) ? 2 : 0;
            [NSApp postEvent:[NSEvent mouseEventWithType:type location:point modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:window.windowNumber context:nil
                eventNumber:0 clickCount:1 pressure:((type == NSEventTypeLeftMouseDown) ? 1 : 0)] atStart:NO];
        };
        // a menu of the system's own runs by itself until it's closed, so everything that follows has to come from a timer that runs meanwhile.
        // Nobody has to see it either
        pretendMouse();
        const int before = moves;
        Witness *witness = new Witness;
        qApp->installEventFilter(witness);
        __block NSMenu *shown = nil;
        NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
        id begins = [center addObserverForName:NSMenuDidBeginTrackingNotification object:nil queue:nil usingBlock:^(NSNotification *note) { shown = note.object; witness->note(u"MENU OPEN"_s); }];
        id ends = [center addObserverForName:NSMenuDidEndTrackingNotification object:nil queue:nil usingBlock:^(NSNotification *) { shown = nil; witness->note(u"MENU GONE"_s); }];
        const auto at_ = [](const double seconds, const bool repeats, void (^block)(NSTimer *))
        {
            NSTimer *timer = [NSTimer timerWithTimeInterval:seconds repeats:repeats block:block];
            [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
            return timer;
        };
        const double hold = step[u"hold"_s].toInt(90) / 1000.0;
        const double after = step[u"after"_s].toInt(400) / 1000.0;
        NSTimer *cover = at_(0.004, true, ^(NSTimer *)
        {
            for (NSWindow *one in NSApp.windows)
            {
                if ((one.level >= NSPopUpMenuWindowLevel) && (one.alphaValue > 0))
                    one.alphaValue = 0;
            }
        });
        send(isRight ? NSEventTypeRightMouseDown : NSEventTypeLeftMouseDown);
        if (!step[u"noup"_s].toBool())
            at_(hold, false, ^(NSTimer *) { witness->note(u"let go"_s); send(isRight ? NSEventTypeRightMouseUp : NSEventTypeLeftMouseUp); });
        // one of its entries, by how far down it is
        if (step.contains(u"choose"_s))
        {
            const double down = step[u"choose"_s].toDouble();
            at_((hold + 0.35), false, ^(NSTimer *)
            {
                for (NSWindow *one in NSApp.windows)
                {
                    if ((one.level < NSPopUpMenuWindowLevel) || !one.visible)
                        continue;
                    witness->note(u"menu window %1 x %2"_s.arg(NSWidth(one.frame)).arg(NSHeight(one.frame)));
                    for (const NSEventType type : {NSEventTypeMouseMoved, NSEventTypeLeftMouseDown, NSEventTypeLeftMouseUp})
                    {
                        [NSApp postEvent:[NSEvent mouseEventWithType:type location:NSMakePoint(60, (NSHeight(one.frame) - down)) modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime
                            windowNumber:one.windowNumber context:nil eventNumber:0 clickCount:1 pressure:((type == NSEventTypeLeftMouseDown) ? 1 : 0)] atStart:NO];
                    }
                    break;
                }
            });
        }
        at_((hold + after), false, ^(NSTimer *)
        {
            if (shown)
            {
                witness->note(u"still open"_s);
                [shown cancelTrackingWithoutAnimation];
            }
        });
        wait(static_cast<int>((hold + after) * 1000) + 120);
        [cover invalidate];
        [center removeObserver:begins];
        [center removeObserver:ends];
        isPointing = false;
        qApp->removeEventFilter(witness);
        const QJsonArray seen = witness->seen;
        delete witness;
        QWidget *under = widget->window()->childAt(at);
        QWidget *popup = QApplication::activePopupWidget();
        return {{u"ok"_s, true}, {u"seen"_s, seen}, {u"moves"_s, (moves - before)}, {u"buttons"_s, static_cast<int>(QGuiApplication::mouseButtons())}, {u"at"_s, QJsonArray {at.x(), at.y()}}
            , {u"under"_s, (under ? u"%1/%2"_s.arg(QString::fromLatin1(under->metaObject()->className()), under->objectName()) : u"-"_s)}
            , {u"popup"_s, (popup ? QString::fromLatin1(popup->metaObject()->className()) : u"-"_s)}
            , {u"grabber"_s, (QWidget::mouseGrabber() ? QString::fromLatin1(QWidget::mouseGrabber()->metaObject()->className()) : u"-"_s)}
            , {u"active"_s, static_cast<bool>(NSApp.active)}, {u"key"_s, static_cast<bool>(window.keyWindow)}};
    }
    if (what == u"resize")
    {
        widget->window()->resize(step[u"w"_s].toInt(1200), step[u"h"_s].toInt(800));
        return yes;
    }
    // "light", "dark" or nothing for what the system has
    if (what == u"scheme")
    {
        const QString scheme = step[u"scheme"_s].toString();
        QGuiApplication::styleHints()->setColorScheme((scheme == u"light") ? Qt::ColorScheme::Light : (scheme == u"dark") ? Qt::ColorScheme::Dark : Qt::ColorScheme::Unknown);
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
                later(button);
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
                    later(action);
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
    if (what == u"select")
    {
        auto *view = qobject_cast<QAbstractItemView *>(widget);
        if (!view)
            return no(u"no list"_s);
        view->setCurrentIndex(view->model()->index(step[u"row"_s].toInt(), 0));
        return {{u"ok"_s, true}, {u"text"_s, view->currentIndex().data().toString()}};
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
    if (what == u"context")
    {
        // what a right-click offers
        QWidget *target = widget;
        if (auto *area = qobject_cast<QAbstractScrollArea *>(widget))
            target = area->viewport();
        const QPoint pos {step[u"x"_s].toInt(), step[u"y"_s].toInt()};
        QContextMenuEvent event {QContextMenuEvent::Mouse, pos, target->mapToGlobal(pos)};
        QCoreApplication::sendEvent(target, &event);
        hide();
        QPointer<QMenu> menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        if (!menu)
            return no(u"no menu"_s);
        QJsonObject answer {{u"ok"_s, true}, {u"items"_s, itemsOf(menu)}};
        if (const QString native = step[u"native"_s].toString(); !native.isEmpty())
        {
            // as the system draws it: open for half a second in the corner of the last screen
            using Create = CGImageRef (*)(CGRect, uint32_t, uint32_t, uint32_t);
            const auto create = reinterpret_cast<Create>(dlsym(RTLD_DEFAULT, "CGWindowListCreateImage"));
            NSScreen *edge = NSScreen.screens.firstObject;
            for (NSScreen *screen in NSScreen.screens)
            {
                if (NSMaxX(screen.frame) > NSMaxX(edge.frame))
                    edge = screen;
            }
            __block bool isSaved = false;
            NSMenu *shown = menu->toNSMenu();
            NSTimer *timer = [NSTimer timerWithTimeInterval:0.5 repeats:NO block:^(NSTimer *)
            {
                NSArray *list = [(NSArray *) CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly, kCGNullWindowID) autorelease];
                for (NSDictionary *one in list)
                {
                    if (([one[(id) kCGWindowOwnerPID] intValue] != getpid()) || ([one[(id) kCGWindowLayer] intValue] < 100) || !create)
                        continue;
                    CGImageRef image = create(CGRectNull, 8, [one[(id) kCGWindowNumber] unsignedIntValue], 1);
                    if (!image)
                        continue;
                    NSBitmapImageRep *rep = [[[NSBitmapImageRep alloc] initWithCGImage:image] autorelease];
                    CGImageRelease(image);
                    isSaved = [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:native.toNSString() atomically:YES] || isSaved;
                    break;
                }
                [shown cancelTrackingWithoutAnimation];
            }];
            [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
            const CGFloat height = NSHeight(NSScreen.screens.firstObject.frame);
            NativeMenus::popUp(menu, QPoint((NSMaxX(edge.frame) - 40), (height - NSMinY(edge.frame) - 60)));
            answer[u"saved"_s] = isSaved;
        }
        if (const QString file = step[u"file"_s].toString(); menu && !file.isEmpty())
            menu->grab().save(file);
        if (const QJsonArray path = step[u"pick"_s].toArray(); menu && !path.isEmpty())
            answer[u"ok"_s] = pick(menu, path);
        if (menu)
            menu->close();
        return answer;
    }
    if (what == u"wheel")
    {
        // two fingers on the trackpad
        QWidget *target = widget;
        if (auto *area = qobject_cast<QAbstractScrollArea *>(widget))
            target = area->viewport();
        const QPointF pos {step[u"x"_s].toDouble(), step[u"y"_s].toDouble()};
        const QPoint by {step[u"dx"_s].toInt(), step[u"dy"_s].toInt()};
        static const QHash<QString, Qt::ScrollPhase> phases {{u"begin"_s, Qt::ScrollBegin}, {u"update"_s, Qt::ScrollUpdate}, {u"momentum"_s, Qt::ScrollMomentum}, {u"end"_s, Qt::ScrollEnd}};
        QWheelEvent event {pos, target->mapToGlobal(pos), by, by, Qt::NoButton, Qt::NoModifier, phases.value(step[u"phase"_s].toString(), Qt::NoScrollPhase), false
            , Qt::MouseEventSynthesizedBySystem};
        QCoreApplication::sendEvent(target, &event);
        return {{u"ok"_s, true}, {u"taken"_s, event.isAccepted()}};
    }
    if (what == u"check")
    {
        const bool isOn = step[u"on"_s].toBool(true);
        if (auto *box = qobject_cast<QGroupBox *>(widget))
            box->setChecked(isOn);
        else if (auto *button = qobject_cast<QAbstractButton *>(widget))
            button->setChecked(isOn);
        else
            return no(u"nothing to check"_s);
        return yes;
    }
    if (what == u"text")
    {
        // as if somebody typed it
        if (auto *many = qobject_cast<QPlainTextEdit *>(widget))
        {
            many->setPlainText(step[u"text"_s].toString());
            return yes;
        }
        if (auto *many = qobject_cast<QTextEdit *>(widget))
        {
            many->setPlainText(step[u"text"_s].toString());
            return yes;
        }
        auto *field = qobject_cast<QLineEdit *>(widget);
        if (!field)
            return no(u"nothing to type in"_s);
        field->setText(step[u"text"_s].toString());
        emit field->textEdited(field->text());
        if (step[u"enter"_s].toBool())
            emit field->returnPressed();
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
