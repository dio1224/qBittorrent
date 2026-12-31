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

#include <QApplication>
#include <QEvent>
#include <QMenu>
#include <QPointer>

namespace
{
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
                    QMetaObject::invokeMethod(this, [this, menu = QPointer<QMenu>(menu), at] { open(menu, at); }, Qt::QueuedConnection);
                }
            }
            return QObject::eventFilter(watched, event);
        }

    private:
        void open(const QPointer<QMenu> &menu, const QPoint &at)
        {
            if (!menu || !menu->isVisible() || m_isOpen)
                return;
            m_isOpen = true;
            NativeMenus::popUp(menu, at);
            m_isOpen = false;
            // what was chosen comes first
            if (menu)
            {
                QMetaObject::invokeMethod(menu.data(), [menu]
                {
                    menu->close();
                    menu->setWindowOpacity(1);
                }, Qt::QueuedConnection);
            }
        }

        bool m_isOpen = false;
    };
}

void NativeMenus::popUp(QMenu *menu, const QPoint &at)
{
    @autoreleasepool
    {
        NSMenu *native = menu->toNSMenu();
        // the screens count from the bottom of the first one
        const CGFloat height = NSHeight(NSScreen.screens.firstObject.frame);
        [native popUpMenuPositioningItem:nil atLocation:NSMakePoint(at.x(), (height - at.y())) inView:nil];
    }
}

void NativeMenus::install()
{
    // symbols in front of the entries, as the system's own apps have them
    QCoreApplication::setAttribute(Qt::AA_DontShowIconsInMenus, false);
    // the tests look into a menu without anybody opening it
    if (qEnvironmentVariableIsSet("SHAREWRIGHT_TEST_DIR"))
        return;
    qApp->installEventFilter(new Opener(qApp));
}
