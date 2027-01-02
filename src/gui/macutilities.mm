/*
 * Bittorrent Client using Qt and libtorrent.
 * Copyright (C) 2017  Brian Kendall <brian@briankendall.net>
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

#include "macutilities.h"

#import <Cocoa/Cocoa.h>
#import <CoreImage/CoreImage.h>
#import <Foundation/Foundation.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#import <UserNotifications/UserNotifications.h>
#include <objc/message.h>
#include <objc/runtime.h>

#include <cmath>

#include <QAbstractItemView>
#include <QColor>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QHash>
#include <QImage>
#include <QMenu>
#include <QMouseEvent>
#include <QPixmap>
#include <QPointer>
#include <QSet>
#include <QSize>
#include <QString>

#include "base/global.h"
#include "base/logger.h"
#include "base/path.h"

QImage qt_mac_toQImage(CGImageRef image);

namespace
{
    // Qt's own menus take the release of a right-click with them, so a list never hears of it. It was told of the ones below, and dropped
    // what was selected when the pointer was beside its rows by then: "Remove" and everything else in the menu had nothing left to work on.
    // It depended on where the menu ended, so it worked every now and then (Dio, Jan 1)
    class QuietRelease final : public QObject
    {
        Q_DISABLE_COPY_MOVE(QuietRelease)

    public:
        explicit QuietRelease(QObject *parent)
            : QObject(parent)
        {
        }

        // they arrive a moment later, and all there is to know them by is when they were made
        void expect(const NSTimeInterval time)
        {
            if (m_times.size() > 16)
                m_times.clear();
            m_times.insert(static_cast<quint64>(time * 1000));
        }

    protected:
        bool eventFilter(QObject *watched, QEvent *event) override
        {
            if ((event->type() != QEvent::MouseButtonRelease) || m_times.isEmpty() || !watched->isWidgetType())
                return false;
            const auto *release = static_cast<const QMouseEvent *>(event);
            const auto *view = qobject_cast<const QAbstractItemView *>(watched->parent());
            return view && (view->viewport() == watched) && (release->button() == Qt::RightButton) && m_times.remove(release->timestamp());
        }

    private:
        QSet<quint64> m_times;
    };

    QuietRelease *quietRelease()
    {
        static QPointer<QuietRelease> filter;
        if (!filter)
        {
            filter = new QuietRelease(qApp);
            qApp->installEventFilter(filter);
        }
        return filter;
    }
}

namespace MacUtils
{
    QPixmap pixmapForExtension(const QString &ext, const QSize &size)
    {
        @autoreleasepool
        {
            const NSImage *image = [[NSWorkspace sharedWorkspace]
                iconForContentType:[UTType typeWithFilenameExtension:ext.toNSString()]];
            if (image)
            {
                NSRect rect = NSMakeRect(0, 0, size.width(), size.height());
                CGImageRef cgImage = [image CGImageForProposedRect:&rect context:nil hints:nil];
                return QPixmap::fromImage(qt_mac_toQImage(cgImage));
            }

            return QPixmap();
        }
    }

    void overrideDockClickHandler(bool (*dockClickHandler)(id, SEL, ...))
    {
        NSApplication *appInst = [NSApplication sharedApplication];

        if (!appInst)
            return;

        Class delClass = [[appInst delegate] class];
        SEL shouldHandle = sel_registerName("applicationShouldHandleReopen:hasVisibleWindows:");

        if (class_getInstanceMethod(delClass, shouldHandle))
        {
            if (class_replaceMethod(delClass, shouldHandle, reinterpret_cast<IMP>(dockClickHandler), "B@:"))
                qDebug("Registered dock click handler (replaced original method)");
            else
                qWarning("Failed to replace method for dock click handler");
        }
        else
        {
            if (class_addMethod(delClass, shouldHandle, reinterpret_cast<IMP>(dockClickHandler), "B@:"))
                qDebug("Registered dock click handler");
            else
                qWarning("Failed to register dock click handler");
        }
    }

    void askForNotificationPermission()
    {
        @autoreleasepool
        {
            [UNUserNotificationCenter.currentNotificationCenter requestAuthorizationWithOptions:
                    (UNAuthorizationOptionAlert + UNAuthorizationOptionSound)
                            completionHandler:^([[maybe_unused]] BOOL granted, NSError * _Nullable error)
                            {
                                if (error)
                                {
                                    LogMsg(QCoreApplication::translate("MacUtils", "Permission for notifications not granted. Error: \"%1\"").arg
                                                                               (QString::fromNSString(error.localizedDescription)), Log::WARNING);
                                }
                            }];
        }
    }

    // macOS slows programs down whose windows can't be seen ("App Nap"): downloads, the search and the phone's page would suffer. The Mac may still go to sleep.
    void keepFullSpeed()
    {
        static const id<NSObject> activity = [[NSProcessInfo.processInfo beginActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep
            reason:@"Downloads and the phone's page go on while the window is out of sight"] retain];
        Q_UNUSED(activity);
    }

    void displayNotification(const QString &title, const QString &message)
    {
        @autoreleasepool
        {
            UNMutableNotificationContent *content = [[UNMutableNotificationContent alloc] init];
            content.title = title.toNSString();
            content.body = message.toNSString();
            content.sound = [UNNotificationSound defaultSound];
            UNNotificationRequest *request = [UNNotificationRequest requestWithIdentifier:
                                              [[NSUUID UUID] UUIDString] content:content
                                                                                trigger:nil];
            [UNUserNotificationCenter.currentNotificationCenter
                addNotificationRequest:request withCompletionHandler:nil];
        }
    }

    void openFiles(const PathList &pathList)
    {
        @autoreleasepool
        {
            NSMutableArray *pathURLs = [NSMutableArray arrayWithCapacity:pathList.size()];

            for (const auto &path : pathList)
                [pathURLs addObject:[NSURL fileURLWithPath:path.toString().toNSString()]];

            // In some unknown way, the next line affects Qt's main loop causing the crash
            // in QApplication::exec() on processing next event after this call.
            // Even crash doesn't happen exactly after this call, it will happen on
            // application exit. Call stack and disassembly are the same in all cases.
            // But running it in another thread (aka in background) solves the issue.
            dispatch_async(dispatch_get_global_queue(DISPATCH_QUEUE_PRIORITY_DEFAULT, 0), ^
            {
                [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:pathURLs];
            });
        }
    }

    bool isMagnetLinkAssocSet()
    {
        @autoreleasepool
        {
            const NSURL *magnetStandardURL = [[NSWorkspace sharedWorkspace] URLForApplicationToOpenURL:[NSURL URLWithString:@"magnet:"]];
            const NSURL *qbtURL = [[NSBundle mainBundle] bundleURL];
            return [magnetStandardURL isEqual:qbtURL];
        }
    }

    void setMagnetLinkAssoc()
    {
        @autoreleasepool
        {
            [[NSWorkspace sharedWorkspace] setDefaultApplicationAtURL:[[NSBundle mainBundle] bundleURL]
                toOpenURLsWithScheme:@"magnet" completionHandler:nil];
        }
    }

    bool isTorrentFileAssocSet()
    {
        @autoreleasepool
        {
            const NSURL *torrentStandardURL = [[NSWorkspace sharedWorkspace]
                URLForApplicationToOpenContentType:[UTType typeWithFilenameExtension:@"torrent"]];
            const NSURL *qbtURL = [[NSBundle mainBundle] bundleURL];
            return [torrentStandardURL isEqual:qbtURL];
        }
    }

    void setTorrentFileAssoc()
    {
        @autoreleasepool
        {
            [[NSWorkspace sharedWorkspace] setDefaultApplicationAtURL:[[NSBundle mainBundle] bundleURL]
                toOpenContentType:[UTType typeWithFilenameExtension:@"torrent"]
                completionHandler:nil];
        }
    }

    QString badgeLabelText()
    {
        return QString::fromNSString(NSApp.dockTile.badgeLabel);
    }

    void setBadgeLabelText(const QString &text)
    {
        NSApp.dockTile.badgeLabel = text.toNSString();
    }

    void setupWindowMenu(QMenu *windowMenu)
    {
        Q_ASSERT(windowMenu);
        if (!windowMenu) [[unlikely]]
            return;

        @autoreleasepool
        {
            NSMenu *nsWindowMenu = windowMenu->toNSMenu();

            if (!nsWindowMenu)
            {
                qWarning("Failed to get NSMenu from QMenu for Window menu setup");
                return;
            }

            [nsWindowMenu setTitle:NSLocalizedStringFromTableInBundle(
                              @"Window",
                              @"MenuCommands",
                              [NSBundle bundleForClass:[NSApplication class]],
                              @"")];

            NSMenuItem *minimizeItem = [[[NSMenuItem alloc]
                initWithTitle:NSLocalizedStringFromTableInBundle(
                    @"Minimize",
                    @"MenuCommands",
                    [NSBundle bundleForClass:[NSApplication class]],
                    @"")
                action:@selector(performMiniaturize:)
                keyEquivalent:@"m"] autorelease];
            [nsWindowMenu addItem:minimizeItem];

            NSMenuItem *zoomItem = [[[NSMenuItem alloc]
                initWithTitle:NSLocalizedStringFromTableInBundle(
                    @"Zoom",
                    @"MenuCommands",
                    [NSBundle bundleForClass:[NSApplication class]],
                    @"")
                action:@selector(performZoom:)
                keyEquivalent:@""] autorelease];
            [nsWindowMenu addItem:zoomItem];

            [nsWindowMenu addItem:[NSMenuItem separatorItem]];

            NSMenuItem *bringAllToFrontItem = [[[NSMenuItem alloc]
                initWithTitle:NSLocalizedStringFromTableInBundle(
                    @"Bring All to Front",
                    @"MenuCommands",
                    [NSBundle bundleForClass:[NSApplication class]],
                    @"")
                action:@selector(arrangeInFront:)
                keyEquivalent:@""] autorelease];
            [nsWindowMenu addItem:bringAllToFrontItem];

            // Set it as the Window menu for the application
            // macOS will automatically populate it with the remaining standard window operations
            [NSApp setWindowsMenu:nsWindowMenu];
        }
    }

    QColor systemColor(const QString &name)
    {
        static QHash<QString, QColor> known;
        @autoreleasepool
        {
            NSAppearance *appearance = NSApp.effectiveAppearance;
            const QString key = name + u' ' + QString::fromNSString(appearance.name) + u' ' + QString::number(NSColor.controlAccentColor.hash);
            if (const auto iter = known.constFind(key); iter != known.cend())
                return *iter;
            const SEL selector = NSSelectorFromString(name.toNSString());
            if (![NSColor respondsToSelector:selector])
                return {};
            NSColor *color = ((NSColor *(*)(id, SEL)) [NSColor methodForSelector:selector])(NSColor.class, selector);
            __block NSColor *plain = nil;
            [appearance performAsCurrentDrawingAppearance:^{ plain = [color colorUsingColorSpace:NSColorSpace.sRGBColorSpace]; }];
            if (!plain)
                return {};
            const QColor result = QColor::fromRgbF(static_cast<float>(plain.redComponent), static_cast<float>(plain.greenComponent)
                , static_cast<float>(plain.blueComponent), static_cast<float>(plain.alphaComponent));
            if (known.size() > 200)
                known.clear();
            known.insert(key, result);
            return result;
        }
    }

    QPixmap symbol(const QString &name, const qreal points, const int weight, const QColor &color, const qreal ratio)
    {
        static QHash<QString, QPixmap> known;
        const QString key = u"%1 %2 %3 %4 %5"_s.arg(name, QString::number(points), QString::number(weight), color.name(QColor::HexArgb), QString::number(ratio));
        if (const auto iter = known.constFind(key); iter != known.cend())
            return *iter;

        @autoreleasepool
        {
            NSImage *image = [NSImage imageWithSystemSymbolName:name.toNSString() accessibilityDescription:nil];
            const NSFontWeight thickness = (weight >= 700) ? NSFontWeightBold : (weight >= 600) ? NSFontWeightSemibold : (weight >= 500) ? NSFontWeightMedium : NSFontWeightRegular;
            image = [image imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:points weight:thickness scale:NSImageSymbolScaleMedium]];
            if (!image)
                return {};

            const NSSize size = image.size;
            QImage canvas {static_cast<int>(std::ceil(size.width * ratio)), static_cast<int>(std::ceil(size.height * ratio)), QImage::Format_ARGB32_Premultiplied};
            canvas.fill(Qt::transparent);
            CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
            CGContextRef context = CGBitmapContextCreate(canvas.bits(), canvas.width(), canvas.height(), 8, canvas.bytesPerLine(), space
                , (static_cast<uint32_t>(kCGImageAlphaPremultipliedFirst) | static_cast<uint32_t>(kCGBitmapByteOrder32Host)));
            CGColorSpaceRelease(space);
            if (!context)
                return {};
            CGContextScaleCTM(context, ratio, ratio);
            [NSGraphicsContext saveGraphicsState];
            NSGraphicsContext.currentContext = [NSGraphicsContext graphicsContextWithCGContext:context flipped:NO];
            const NSRect whole = NSMakeRect(0, 0, size.width, size.height);
            [image drawInRect:whole];
            [[NSColor colorWithSRGBRed:color.redF() green:color.greenF() blue:color.blueF() alpha:color.alphaF()] set];
            NSRectFillUsingOperation(whole, NSCompositingOperationSourceIn);
            [NSGraphicsContext restoreGraphicsState];
            CGContextRelease(context);

            QPixmap pixmap = QPixmap::fromImage(canvas);
            pixmap.setDevicePixelRatio(ratio);
            if (known.size() > 300)
                known.clear();
            known.insert(key, pixmap);
            return pixmap;
        }
    }

    void wearOwnAccentColor()
    {
        @autoreleasepool
        {
            // a number that stands for none of the system's colors makes macOS take the one the app brings, see NSAccentColorName.
            // Only for this app, and only while it runs
            NSUserDefaults *defaults = [NSUserDefaults standardUserDefaults];
            NSMutableDictionary<NSString *, id> *arguments = [NSMutableDictionary dictionaryWithDictionary:[defaults volatileDomainForName:NSArgumentDomain]];
            arguments[@"AppleAccentColor"] = @(-2);
            arguments[@"AppleHighlightColor"] = @"0.698039 0.843137 1.000000 Blue";
            [defaults setVolatileDomain:arguments forName:NSArgumentDomain];
        }
    }

    bool isMotionReduced()
    {
        return NSWorkspace.sharedWorkspace.accessibilityDisplayShouldReduceMotion;
    }

    // The system's own menus keep the button's release to themselves. Qt then believes that it's still held, and gives every click after
    // that to the widget where it was pressed (Dio, Jan 1: after a right-click the tabs under the list did nothing)
    void settleMouseButtons(NSWindow *window)
    {
        settleMouseButtons(window, NSEvent.pressedMouseButtons);
    }

    void settleMouseButtons(NSWindow *window, const unsigned long held)
    {
        NSView *content = window.contentView;
        const Class qtView = NSClassFromString(@"QNSView");
        if (!content || !qtView || ![content isKindOfClass:qtView])
            return;
        // Since a sample was played, the lists are a view of their own inside the window's, and each of them keeps its own account of what's
        // held: the one with the lists stayed stuck, and every click after that went nowhere again (Jan 1)
        NSMutableArray<NSView *> *views = [NSMutableArray arrayWithObject:content];
        for (NSUInteger i = 0; i < views.count; ++i)
            [views addObjectsFromArray:views[i].subviews];
        const Ivar account = class_getInstanceVariable(qtView, "m_buttons");
        // what was pressed in the bar at the top has an account of its own: the slider there keeps the release to itself, too
        const Ivar barAccount = class_getInstanceVariable(qtView, "m_frameStrutButtons");
        const auto letGo = [window](const NSEventType type)
        {
            const NSTimeInterval now = NSProcessInfo.processInfo.systemUptime;
            quietRelease()->expect(now);
            return [NSEvent mouseEventWithType:type location:window.mouseLocationOutsideOfEventStream modifierFlags:0 timestamp:now
                windowNumber:window.windowNumber context:nil eventNumber:0 clickCount:1 pressure:0];
        };
        for (NSView *view in views)
        {
            if (![view isKindOfClass:qtView])
                continue;
            const auto isStuck = [view, account, held](const Qt::MouseButton button)
            {
                const Qt::MouseButtons mine = account
                    ? Qt::MouseButtons::fromInt(*reinterpret_cast<const int *>(reinterpret_cast<const char *>((__bridge const void *) view) + ivar_getOffset(account)))
                    : QGuiApplication::mouseButtons();
                return (mine & button) && !(held & ((button == Qt::LeftButton) ? 1 : 2));
            };
            if (isStuck(Qt::RightButton))
                [view rightMouseUp:letGo(NSEventTypeRightMouseUp)];
            // also a right-click made with Control and the left button
            if (isStuck(Qt::LeftButton) || isStuck(Qt::RightButton))
                [view mouseUp:letGo(NSEventTypeLeftMouseUp)];

            const SEL tell = NSSelectorFromString(@"handleFrameStrutMouseEvent:");
            if (!barAccount || ![view respondsToSelector:tell])
                continue;
            const auto inBar = Qt::MouseButtons::fromInt(*reinterpret_cast<const int *>(reinterpret_cast<const char *>((__bridge const void *) view) + ivar_getOffset(barAccount)));
            const auto say = reinterpret_cast<void (*)(id, SEL, NSEvent *)>([view methodForSelector:tell]);
            if ((inBar & Qt::LeftButton) && !(held & 1))
                say(view, tell, letGo(NSEventTypeLeftMouseUp));
            if ((inBar & Qt::RightButton) && !(held & 2))
                say(view, tell, letGo(NSEventTypeRightMouseUp));
        }
    }

    QPixmap qrCode(const QString &text, const int size)
    {
        @autoreleasepool
        {
            CIFilter *filter = [CIFilter filterWithName:@"CIQRCodeGenerator"];
            [filter setValue:[text.toNSString() dataUsingEncoding:NSUTF8StringEncoding] forKey:@"inputMessage"];
            [filter setValue:@"M" forKey:@"inputCorrectionLevel"];
            CIImage *code = filter.outputImage;
            if (!code)
                return {};

            CGImageRef image = [[CIContext context] createCGImage:code fromRect:code.extent];
            if (!image)
                return {};
            const QImage modules = qt_mac_toQImage(image);
            CGImageRelease(image);
            return QPixmap::fromImage(modules.scaled(size, size, Qt::KeepAspectRatio, Qt::FastTransformation));
        }
    }

    bool isInstalled(const QString &bundleID)
    {
        @autoreleasepool
        {
            return [NSWorkspace.sharedWorkspace URLForApplicationWithBundleIdentifier:bundleID.toNSString()] != nil;
        }
    }

    void launchQuietly(const QString &bundleID)
    {
        @autoreleasepool
        {
            NSURL *app = [NSWorkspace.sharedWorkspace URLForApplicationWithBundleIdentifier:bundleID.toNSString()];
            if (!app)
                return;
            NSWorkspaceOpenConfiguration *how = [NSWorkspaceOpenConfiguration configuration];
            how.activates = NO;
            [NSWorkspace.sharedWorkspace openApplicationAtURL:app configuration:how completionHandler:nil];
        }
    }

    bool isRunning(const QString &bundleID)
    {
        @autoreleasepool
        {
            return [NSRunningApplication runningApplicationsWithBundleIdentifier:bundleID.toNSString()].count > 0;
        }
    }

    static void openWith(const QString &address, const QString &bundleID, const bool isInFront)
    {
        @autoreleasepool
        {
            NSURL *app = [NSWorkspace.sharedWorkspace URLForApplicationWithBundleIdentifier:bundleID.toNSString()];
            NSURL *url = [NSURL URLWithString:address.toNSString()];
            if (!app || !url)
                return;
            NSWorkspaceOpenConfiguration *how = [NSWorkspaceOpenConfiguration configuration];
            how.activates = isInFront;
            [NSWorkspace.sharedWorkspace openURLs:@[url] withApplicationAtURL:app configuration:how completionHandler:nil];
        }
    }

    void openQuietly(const QString &address, const QString &bundleID)
    {
        openWith(address, bundleID, false);
    }

    void openInFront(const QString &address, const QString &bundleID)
    {
        openWith(address, bundleID, true);
    }
}
