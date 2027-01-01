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

#include "nativemenus.h"

#import <AppKit/AppKit.h>

#include <utility>

#include <QApplication>
#include <QEvent>
#include <QMenu>
#include <QPointer>

#include "gui/macutilities.h"

namespace
{
    bool isPress(NSEvent *event)
    {
        const NSEventType type = event.type;
        return (type == NSEventTypeLeftMouseDown) || (type == NSEventTypeRightMouseDown) || (type == NSEventTypeOtherMouseDown);
    }

    // It opens where the event says. With the press it answers to, it knows that the button is still down: it stays open once that's let go,
    // and takes what the pointer is dragged to
    void show(QMenu *menu, const QPoint &at, NSEvent *press)
    {
        @autoreleasepool
        {
            NSMenu *native = menu->toNSMenu();
            // the screens count from the bottom of the first one
            const CGFloat height = NSHeight(NSScreen.screens.firstObject.frame);
            const NSPoint where = NSMakePoint(at.x(), (height - at.y()));
            NSWindow *window = press.window;
            // in front of a dialog the entries are only alive with an event as well
            if (const QWidget *modal = QApplication::activeModalWidget(); !window && modal)
                window = ((__bridge NSView *) reinterpret_cast<void *>(modal->window()->winId())).window;
            if (!window)
            {
                [native popUpMenuPositioningItem:nil atLocation:where inView:nil];
                return;
            }
            native.allowsContextMenuPlugIns = NO;
            NSEvent *here = [NSEvent mouseEventWithType:(press ? press.type : NSEventTypeRightMouseDown) location:[window convertPointFromScreen:where]
                modifierFlags:0 timestamp:(press ? press.timestamp : NSProcessInfo.processInfo.systemUptime) windowNumber:window.windowNumber context:nil
                eventNumber:press.eventNumber clickCount:1 pressure:1];
            // before what was chosen is done: that may open a window of its own
            id ends = [NSNotificationCenter.defaultCenter addObserverForName:NSMenuDidEndTrackingNotification object:native queue:nil usingBlock:^(NSNotification *)
            {
                MacUtils::settleMouseButtons(window);
            }];
            [NSMenu popUpContextMenu:native withEvent:here forView:window.contentView];
            [NSNotificationCenter.defaultCenter removeObserver:ends];
        }
    }

    class Opener final : public QObject
    {
        Q_DISABLE_COPY_MOVE(Opener)

    public:
        explicit Opener(QObject *parent)
            : QObject(parent)
        {
        }

    protected:
        bool eventFilter(QObject *watched, QEvent *event) override
        {
            if ((event->type() == QEvent::Show) && !event->spontaneous())
            {
                if (auto *menu = qobject_cast<QMenu *>(watched); menu && menu->isWindow())
                {
                    // it's shown in a moment, and nobody has to see that
                    menu->setWindowOpacity(0);
                    const QPoint at = menu->geometry().topLeft();
                    NSEvent *press = isPress(NSApp.currentEvent) ? NSApp.currentEvent : nil;
                    // Qt closes its own menus as soon as one of the system's opens. Most are thrown away when they close, and this one would
                    // have taken the system's with it: open for a fraction of a second, then gone (Dio, Jan 1)
                    const bool isOnce = menu->testAttribute(Qt::WA_DeleteOnClose);
                    menu->setAttribute(Qt::WA_DeleteOnClose, false);
                    QMetaObject::invokeMethod(this, [this, menu = QPointer<QMenu>(menu), at, press, isOnce] { open(menu, at, press, isOnce); }, Qt::QueuedConnection);
                }
            }
            return QObject::eventFilter(watched, event);
        }

    private:
        void open(const QPointer<QMenu> &menu, const QPoint &at, NSEvent *press, const bool isOnce)
        {
            if (!menu)
                return;
            if (!menu->isVisible())
            {
                if (isOnce)
                    menu->deleteLater();
                return;
            }
            if (m_isOpen)
            {
                // one that can't be seen would take the next click
                menu->setAttribute(Qt::WA_DeleteOnClose, isOnce);
                menu->setWindowOpacity(1);
                return;
            }
            m_isOpen = true;
            show(menu, at, press);
            m_isOpen = false;
            // what was chosen comes first
            QMetaObject::invokeMethod(this, [menu, press, isOnce]
            {
                if (menu)
                {
                    menu->close();
                    menu->setWindowOpacity(1);
                    if (isOnce)
                        menu->deleteLater();
                }
                MacUtils::settleMouseButtons(press.window);
            }, Qt::QueuedConnection);
        }

        bool m_isOpen = false;
    };
}

void NativeMenus::popUp(QMenu *menu, const QPoint &at)
{
    show(menu, at, nil);
}

void NativeMenus::install(const bool isTest)
{
    // symbols in front of the entries, as the system's own apps have them
    QCoreApplication::setAttribute(Qt::AA_DontShowIconsInMenus, false);
    // the tests look into a menu without anybody opening it
    if (!isTest && qEnvironmentVariableIsSet("SHAREWRIGHT_TEST_DIR"))
        return;
    static bool isInstalled = false;
    if (std::exchange(isInstalled, true))
        return;
    qApp->installEventFilter(new Opener(qApp));
    // Whatever else may have kept a release to itself: it's over with the next press, before that is handed out
    [NSEvent addLocalMonitorForEventsMatchingMask:(NSEventMaskLeftMouseDown | NSEventMaskRightMouseDown) handler:^NSEvent *(NSEvent *event)
    {
        MacUtils::settleMouseButtons(event.window, (NSEvent.pressedMouseButtons & ~((event.type == NSEventTypeLeftMouseDown) ? 1UL : 2UL)));
        return event;
    }];
}
