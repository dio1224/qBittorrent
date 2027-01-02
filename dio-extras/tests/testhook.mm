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

#include "gui/shell/controls.h"
#include "gui/shell/nativemenus.h"
#include "gui/shell/sidebar.h"

#import <Cocoa/Cocoa.h>
#import <objc/runtime.h>
#include <dlfcn.h>
#include <typeinfo>

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QAction>
#include <QComboBox>
#include <QApplication>
#include <QContextMenuEvent>
#include <QDialog>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileOpenEvent>
#include <QGroupBox>
#include <QHeaderView>
#include <QImage>
#include <QHash>
#include <QHelpEvent>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <algorithm>
#include <QMenu>
#include <QMenuBar>
#include <numeric>
#include <QThread>
#include <QMouseEvent>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSaveFile>
#include <QLayout>
#include <QPointer>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyleHints>
#include <QTabBar>
#include <QTabWidget>
#include <QTextEdit>
#include <QTimer>
#include <QToolTip>
#include <QTreeView>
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

    // what would have opened elsewhere on this Mac, questions that stopped everything until they were answered, and how the windows looked
    // when they were last asked
    QStringList sentAway;
    QStringList questions;
    // how the next one is answered, if not with Cancel
    QJsonObject reply;
    int questionCount = 0;
    QHash<QWidget *, QImage> looks;

    void pretendWorkspace()
    {
        static bool isPretending = false;
        if (isPretending)
            return;
        isPretending = true;
        const auto note = [](NSArray *urls, const QString &how)
        {
            for (NSURL *url in urls)
                sentAway.append(how + u' ' + QString::fromNSString(url.absoluteString));
        };
        method_setImplementation(class_getInstanceMethod(NSWorkspace.class, @selector(activateFileViewerSelectingURLs:)), imp_implementationWithBlock(^(id, NSArray *urls) { note(urls, u"Finder"_s); }));
        method_setImplementation(class_getInstanceMethod(NSWorkspace.class, @selector(openURL:)), imp_implementationWithBlock(^BOOL(id, NSURL *url) { note(@[url], u"open"_s); return YES; }));
        method_setImplementation(class_getInstanceMethod(NSWorkspace.class, @selector(openURLs:withApplicationAtURL:configuration:completionHandler:))
            , imp_implementationWithBlock(^(id, NSArray *urls, NSURL *, id, id) { note(urls, u"open"_s); }));
    }

    QString titlesOf(NSMenu *menu)
    {
        QStringList names;
        for (NSMenuItem *item in menu.itemArray)
        {
            if (!item.hidden)
                names.append(item.separatorItem ? u"-"_s : (QString::fromNSString(item.title) + (item.submenu ? u" >"_s : QString()) + (item.enabled ? QString() : u" (off)"_s)));
        }
        return names.join(u" | "_s);
    }

    // what it has once it's opened: most of them are only filled then
    void opens(NSMenu *menu)
    {
        if ([menu.delegate respondsToSelector:@selector(menuNeedsUpdate:)])
            [menu.delegate menuNeedsUpdate:menu];
        if ([menu.delegate respondsToSelector:@selector(menuWillOpen:)])
            [menu.delegate menuWillOpen:menu];
        [menu update];
    }

    void closes(NSMenu *menu)
    {
        if ([menu.delegate respondsToSelector:@selector(menuDidClose:)])
            [menu.delegate menuDidClose:menu];
    }

    // all of a menu, with what's in the ones inside it. The system can only hang a menu in one place: where it is in two, one of them is dead
    QJsonArray allOf(const QList<QAction *> &actions)
    {
        QJsonArray list;
        for (QAction *action : actions)
        {
            if (!action->isVisible() || action->isSeparator())
                continue;
            QJsonObject one {{u"text"_s, action->text().remove(u'&')}, {u"on"_s, action->isEnabled()}};
            if (action->isChecked())
                one[u"ticked"_s] = true;
            if (QMenu *menu = action->menu())
            {
                emit menu->aboutToShow();
                one[u"in"_s] = allOf(menu->actions());
                emit menu->aboutToHide();
                const QList<QObject *> places = action->associatedObjects();
                if (std::ranges::count_if(places, [](const QObject *place) { return qobject_cast<const QMenu *>(place) || qobject_cast<const QMenuBar *>(place); }) > 1)
                    one[u"twice"_s] = true;
            }
            list.append(one);
        }
        return list;
    }

    // chooses one of its entries; says what stood in the way
    QString chooseIn(NSMenu *menu, const QStringList &path)
    {
        for (qsizetype i = 0; i < path.size(); ++i)
        {
            opens(menu);
            NSMenuItem *found = nil;
            for (NSMenuItem *item in menu.itemArray)
            {
                if (!item.hidden && QString::fromNSString(item.title).startsWith(path[i]))
                {
                    found = item;
                    break;
                }
            }
            if (!found)
                return u"no %1 in: %2"_s.arg(path[i], titlesOf(menu));
            if (!found.enabled)
                return u"%1 is off"_s.arg(path[i]);
            if (i == (path.size() - 1))
            {
                [menu performActionForItemAtIndex:[menu indexOfItem:found]];
                return {};
            }
            if (!found.submenu)
                return u"nothing in %1"_s.arg(path[i]);
            menu = found.submenu;
        }
        return u"nothing to choose"_s;
    }

    // the system's buttons in the bar at the top
    void findViewers(NSView *view, NSMutableArray<NSView *> *found)
    {
        for (NSView *one in view.subviews)
        {
            if ([NSStringFromClass(one.class) containsString:@"ToolbarItemViewer"])
                [found addObject:one];
            else
                findViewers(one, found);
        }
    }

    QString nameOfWindow(const QWidget *window)
    {
        return u"%1 \u201c%2\u201d %3x%4"_s.arg(QString::fromLatin1(window->metaObject()->className()), window->windowTitle()).arg(window->width()).arg(window->height());
    }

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
        // what a window says about the pointer, too: without it a release went to wherever the real one happened to be
        const Method inside = class_getInstanceMethod(NSWindow.class, @selector(mouseLocationOutsideOfEventStream));
        const auto really = reinterpret_cast<NSPoint (*)(id, SEL)>(method_getImplementation(inside));
        method_setImplementation(inside, imp_implementationWithBlock(^(NSWindow *self)
        {
            return isPointing ? [self convertPointFromScreen:pointer] : really(self, @selector(mouseLocationOutsideOfEventStream));
        }));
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
    // Some windows wait for their answer right where the click came in, and with them the step that made it. They're noted and sent away
    NSTimer *watch = [NSTimer timerWithTimeInterval:0.5 repeats:YES block:^(NSTimer *)
    {
        QWidget *modal = QApplication::activeModalWidget();
        if (!m_isBusy || !modal || !m_since.isValid() || (m_since.elapsed() < 2200))
            return;
        QStringList words;
        for (const QLabel *label : modal->findChildren<QLabel *>())
        {
            if (label->isVisible() && !label->text().isEmpty())
                words.append(label->text());
        }
        for (const QAbstractButton *button : modal->findChildren<QAbstractButton *>())
        {
            if (button->isVisible())
                words.append(u'[' + plain(button->text()) + u']');
        }
        const QString file = u"/private/tmp/walk/question %1.png"_s.arg(++questionCount);
        modal->grab().save(file);
        questions.append(nameOfWindow(modal) + u": "_s + words.join(u" | "_s) + u" ("_s + file.section(u'/', -1) + u')');
        m_since.restart();
        if (!reply.isEmpty())
        {
            // this one gets a real answer
            const QJsonObject mine = std::exchange(reply, {});
            for (QLineEdit *field : modal->findChildren<QLineEdit *>())
            {
                if (!field->isVisible() || !mine.contains(u"fill"_s))
                    continue;
                field->setText(mine[u"fill"_s].toString());
                break;
            }
            for (QAbstractButton *button : modal->findChildren<QAbstractButton *>())
            {
                if (button->isVisible() && button->isEnabled() && (plain(button->text()) == mine[u"press"_s].toString()))
                {
                    button->click();
                    return;
                }
            }
        }
        if (auto *dialog = qobject_cast<QDialog *>(modal))
            dialog->reject();
        else
            modal->close();
    }];
    [NSRunLoop.mainRunLoop addTimer:watch forMode:NSRunLoopCommonModes];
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
    {
        m_since.start();
        answers.append(perform(step.toObject()));
    }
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
    if (what == u"split")
    {
        // what a video inside the window does to it: the lists become a view of their own, which has its own account of what's pressed
        for (QWidget *top : QApplication::topLevelWidgets())
        {
            if (const auto *window = qobject_cast<QMainWindow *>(top); window && window->isVisible())
                return {{u"ok"_s, (window->centralWidget()->winId() != 0)}};
        }
        return no(u"no window"_s);
    }
    if (what == u"reply")
    {
        reply = step;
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

    if (what == u"things")
    {
        // everything somebody could press in a window, and where
        QWidget *window = find(step);
        if (!window)
            return no(u"no such window"_s);
        window = window->window();
        QJsonArray list;
        const QRect all = window->rect();
        const auto note = [&](const QWidget *w, const QString &kind, const QString &text, const QPoint &at, const bool isOn = true)
        {
            const QPoint there = w->mapTo(window, at);
            // the rest of it may be scrolled away
            const QWidget *on = window->childAt(there);
            const bool isSeen = all.contains(there) && on && ((on == w) || w->isAncestorOf(on) || on->isAncestorOf(w));
            list.append(QJsonObject {{u"kind"_s, kind}, {u"class"_s, QString::fromLatin1(w->metaObject()->className())}, {u"name"_s, w->objectName()}, {u"text"_s, text}, {u"at"_s, QJsonArray {there.x(), there.y()}}, {u"on"_s, isOn}, {u"seen"_s, isSeen}, {u"ticked"_s, (qobject_cast<const QAbstractButton *>(w) && static_cast<const QAbstractButton *>(w)->isChecked())}});
        };
        const auto wordsOf = [](const QWidget *w, const QString &text)
        {
            return !plain(text).isEmpty() ? plain(text) : !w->accessibleName().isEmpty() ? w->accessibleName() : (u"("_s + w->toolTip().left(60) + u')');
        };
        for (const QWidget *w : window->findChildren<QWidget *>())
        {
            if (!w->isVisible() || (w->window() != window))
                continue;
            const QPoint middle = w->rect().center();
            const QString name = QString::fromLatin1(w->metaObject()->className());
            if (const auto *button = qobject_cast<const QAbstractButton *>(w))
                note(w, u"button"_s, wordsOf(w, button->text()), (button->isCheckable() && (w->width() > 60)) ? QPoint(12, middle.y()) : middle, w->isEnabled());
            else if (const auto *tabs = qobject_cast<const QTabBar *>(w))
                for (int i = 0; i < tabs->count(); ++i) note(w, u"tab"_s, tabs->tabText(i), tabs->tabRect(i).center(), tabs->isTabEnabled(i));
            else if (const auto *header = qobject_cast<const QHeaderView *>(w))
                for (int i = 0; i < header->count(); ++i) { if (!header->isSectionHidden(i) && (header->orientation() == Qt::Horizontal)) note(w, u"column"_s, header->model()->headerData(i, Qt::Horizontal).toString(), QPoint((header->sectionViewportPosition(i) + (header->sectionSize(i) / 2)), middle.y())); }
            else if (const auto *view = qobject_cast<const QAbstractItemView *>(w))
            {
                // the first ones that are there to be seen: the list may be scrolled, and another view can lie on top of it
                const QRect inside = view->viewport()->rect();
                const int count = view->model() ? std::min(view->model()->rowCount(view->rootIndex()), 600) : 0;
                for (int i = 0, seen = 0; (i < count) && (seen < step[u"rows"_s].toInt(3)); ++i)
                {
                    const QModelIndex index = view->model()->index(i, 0, view->rootIndex());
                    const QPoint at = view->visualRect(index).center();
                    const QWidget *on = inside.contains(at) ? window->childAt(view->viewport()->mapTo(window, at)) : nullptr;
                    while (on && !qobject_cast<const QAbstractItemView *>(on))
                        on = on->parentWidget();
                    if (on != view)
                        continue;
                    ++seen;
                    note(w, u"row"_s, index.data().toString().left(60), (view->viewport()->pos() + at));
                }
            }
            else if (const auto *box = qobject_cast<const QComboBox *>(w))
                note(w, u"choice"_s, box->currentText(), middle, w->isEnabled());
            else if (qobject_cast<const QLineEdit *>(w) && !qobject_cast<const QAbstractSpinBox *>(w->parentWidget()))
                note(w, u"field"_s, wordsOf(w, static_cast<const QLineEdit *>(w)->text().isEmpty() ? static_cast<const QLineEdit *>(w)->placeholderText() : static_cast<const QLineEdit *>(w)->text()), middle, w->isEnabled());
            else if (qobject_cast<const QAbstractSpinBox *>(w))
                note(w, u"number"_s, wordsOf(w, static_cast<const QAbstractSpinBox *>(w)->text()), middle, w->isEnabled());
            else if (const auto *slider = qobject_cast<const QAbstractSlider *>(w); slider && !qobject_cast<const QScrollBar *>(w))
                note(w, u"slider"_s, wordsOf(w, {}), middle, w->isEnabled());
            else if (const auto *label = qobject_cast<const QLabel *>(w); label && label->text().contains(u"<a "_s))
                note(w, u"link"_s, label->text().left(80), middle);
            else if (const auto *bar = qobject_cast<const SegmentedBar *>(w))
                for (const auto &[text, rect] : bar->places()) note(w, u"part"_s, text, rect.center());
            else if (const auto *side = qobject_cast<const Sidebar *>(w))
                for (const auto &[text, rect] : side->places()) note(w, u"place"_s, text, rect.center());
        }
        NSWindow *native = reinterpret_cast<NSView *>(window->winId()).window;
        NSMutableArray<NSView *> *viewers = [[NSMutableArray new] autorelease];
        findViewers(native.contentView.superview, viewers);
        for (NSView *viewer in viewers)
        {
            const NSRect rect = [viewer convertRect:viewer.bounds toView:nil];
            NSToolbarItem *item = nil;
            @try { item = [viewer valueForKey:@"item"]; } @catch (NSException *) {}
            const int count = [item isKindOfClass:NSToolbarItemGroup.class] ? static_cast<int>(static_cast<NSToolbarItemGroup *>(item).subitems.count) : 1;
            for (int i = 0; i < count; ++i)
            {
                NSToolbarItem *part = (count > 1) ? static_cast<NSToolbarItemGroup *>(item).subitems[i] : item;
                const QPoint there {static_cast<int>(NSMinX(rect) + (NSWidth(rect) * (i + 0.5) / count)), static_cast<int>(NSHeight(native.contentView.frame) - NSMidY(rect))};
                list.append(QJsonObject {{u"kind"_s, u"bar"_s}, {u"class"_s, QString::fromNSString(NSStringFromClass(item.class))}, {u"name"_s, QString::fromNSString(item.itemIdentifier)}
                    , {u"text"_s, QString::fromNSString((part.label.length > 0) ? part.label : (part.toolTip ? part.toolTip : @""))}, {u"at"_s, QJsonArray {there.x(), there.y()}}, {u"on"_s, static_cast<bool>(part.enabled)}, {u"seen"_s, !viewer.hidden && (NSWidth(rect) > 4)}});
            }
        }
        return {{u"ok"_s, true}, {u"list"_s, list}, {u"window"_s, nameOfWindow(window)}};
    }
    if (what == u"look")
    {
        // what's different since the last time: windows that came or went, and how much of each one
        pretendWorkspace();
        QJsonArray came, went, changed;
        QHash<QWidget *, QImage> now;
        for (QWidget *top : QApplication::topLevelWidgets())
        {
            if (!top->isVisible() || (top->width() < 4))
                continue;
            __block QImage image;
            [NSApp.effectiveAppearance performAsCurrentDrawingAppearance:^{ image = top->grab().toImage().scaled((top->size() / 2), Qt::IgnoreAspectRatio, Qt::FastTransformation).convertToFormat(QImage::Format_RGB32); }];
            now.insert(top, image);
            if (!looks.contains(top))
            {
                came.append(nameOfWindow(top));
                continue;
            }
            const QImage before = looks.value(top);
            int count = 0;
            QRect where;
            if (before.size() == image.size())
            {
                for (int y = 0; y < image.height(); ++y)
                {
                    const auto *a = reinterpret_cast<const QRgb *>(before.constScanLine(y));
                    const auto *b = reinterpret_cast<const QRgb *>(image.constScanLine(y));
                    for (int x = 0; x < image.width(); ++x)
                    {
                        if (a[x] == b[x])
                            continue;
                        ++count;
                        where |= QRect((x * 2), (y * 2), 2, 2);
                    }
                }
            }
            if ((count > 0) || (before.size() != image.size()))
                changed.append(QJsonObject {{u"window"_s, nameOfWindow(top)}, {u"pixels"_s, count}, {u"where"_s, toArray(where)}});
        }
        for (auto it = looks.cbegin(); it != looks.cend(); ++it)
        {
            if (!now.contains(it.key()))
                went.append(u"a window"_s);
        }
        looks = now;
        const QJsonArray away = QJsonArray::fromStringList(sentAway);
        sentAway.clear();
        const QJsonArray asked = QJsonArray::fromStringList(questions);
        questions.clear();
        const QWidget *focus = QApplication::focusWidget();
        return {{u"ok"_s, true}, {u"came"_s, came}, {u"went"_s, went}, {u"changed"_s, changed}, {u"away"_s, away}, {u"asked"_s, asked}, {u"windows"_s, static_cast<int>(now.size())}
            , {u"focus"_s, (focus ? u"%1/%2"_s.arg(QString::fromLatin1(focus->metaObject()->className()), focus->objectName()) : u"-"_s)}};
    }
    if (what == u"close")
    {
        // every window but the first one, the way Escape does it
        QJsonArray names;
        for (int i = 0; i < 6; ++i)
        {
            QPointer<QWidget> top = QApplication::activePopupWidget() ? QApplication::activePopupWidget() : QApplication::activeModalWidget();
            if (!top)
            {
                for (QWidget *one : QApplication::topLevelWidgets())
                {
                    if (one->isVisible() && !qobject_cast<QMainWindow *>(one) && (one->width() > 4))
                        top = one;
                }
            }
            if (!top || (QString::fromLatin1(top->metaObject()->className()) == step[u"keep"_s].toString()))
                break;
            names.append(nameOfWindow(top));
            for (const QEvent::Type type : {QEvent::KeyPress, QEvent::KeyRelease})
            {
                QKeyEvent event {type, Qt::Key_Escape, Qt::NoModifier};
                QCoreApplication::sendEvent(top, &event);
            }
            QEventLoop loop;
            QTimer::singleShot(250, &loop, &QEventLoop::quit);
            loop.exec();
            if (top && top->isVisible() && (names.size() > 3))
                top->close();
        }
        return {{u"ok"_s, true}, {u"closed"_s, names}};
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
            if (step[u"margins"_s].toBool())
            {
                const auto numbers = [](const QMargins &m) { return QJsonArray {m.left(), m.top(), m.right(), m.bottom()}; };
                o[u"margins"_s] = QJsonArray {numbers(w->contentsMargins()), (w->layout() ? QJsonValue(numbers(w->layout()->contentsMargins())) : QJsonValue()), w->testAttribute(Qt::WA_ContentsMarginsRespectsSafeArea)
                    , window->windowFlags().testFlag(Qt::ExpandedClientAreaHint)};
                QJsonArray items;
                for (int i = 0; w->layout() && (i < w->layout()->count()); ++i)
                {
                    const QLayoutItem *item = w->layout()->itemAt(i);
                    items.append(QJsonArray {toArray(item->geometry()), item->isEmpty(), item->sizeHint().height(), item->minimumSize().height(), item->maximumSize().height(), static_cast<int>(item->alignment()), w->layout()->spacing()});
                }
                o[u"items"_s] = items;
            }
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
    if (what == u"sheet")
    {
        // the system's own window that hangs on ours (the toolbar's, for one): what's in it, a picture, and a button of it pressed
        NSWindow *sheet = reinterpret_cast<NSView *>(widget->window()->winId()).window.attachedSheet;
        if (!sheet)
            return {{u"ok"_s, true}, {u"open"_s, false}};
        QJsonArray words;
        NSMutableArray<NSView *> *all = [NSMutableArray arrayWithObject:sheet.contentView];
        NSButton *wanted = nil;
        for (NSUInteger i = 0; i < all.count; ++i)
        {
            [all addObjectsFromArray:all[i].subviews];
            if ([all[i] isKindOfClass:NSButton.class])
            {
                NSButton *button = static_cast<NSButton *>(all[i]);
                words.append(u"[%1]"_s.arg(QString::fromNSString(button.title)));
                if (QString::fromNSString(button.title) == step[u"press"_s].toString())
                    wanted = button;
            }
            else if ([all[i] isKindOfClass:NSTextField.class])
                words.append(QString::fromNSString(static_cast<NSTextField *>(all[i]).stringValue));
        }
        bool isSaved = false;
        if (const QString file = step[u"file"_s].toString(); !file.isEmpty())
        {
            NSBitmapImageRep *rep = [sheet.contentView bitmapImageRepForCachingDisplayInRect:sheet.contentView.bounds];
            [sheet.contentView cacheDisplayInRect:sheet.contentView.bounds toBitmapImageRep:rep];
            isSaved = [[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}] writeToFile:file.toNSString() atomically:YES];
        }
        if (wanted)
            [wanted performClick:nil];
        return {{u"ok"_s, true}, {u"open"_s, true}, {u"class"_s, QString::fromNSString(NSStringFromClass(sheet.class))}, {u"words"_s, words}, {u"saved"_s, isSaved}, {u"pressed"_s, (wanted != nil)}};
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
    if (what == u"held")
    {
        // the keys that count as held down right now, and the ones that are
        return {{u"ok"_s, true}, {u"known"_s, static_cast<int>(QGuiApplication::keyboardModifiers())}, {u"real"_s, static_cast<int>(QGuiApplication::queryKeyboardModifiers())}
            , {u"system"_s, static_cast<double>(NSEvent.modifierFlags)}};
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
        static NSPoint place;           // blocks and the function below both use it
        place = point;
        const auto send = [&](const NSEventType type)
        {
            held = ((type == NSEventTypeLeftMouseDown) || (type == NSEventTypeLeftMouseDragged)) ? 1 : (type == NSEventTypeRightMouseDown) ? 2 : 0;
            [NSApp postEvent:[NSEvent mouseEventWithType:type location:place modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:window.windowNumber context:nil
                eventNumber:0 clickCount:1 pressure:(((type == NSEventTypeLeftMouseDown) || (type == NSEventTypeLeftMouseDragged)) ? 1 : 0)] atStart:NO];
        };
        // a menu of the system's own runs by itself until it's closed, so everything that follows has to come from a timer that runs meanwhile.
        // Nobody has to see it either
        pretendMouse();
        const int before = moves;
        const QPointer<QWidget> still {widget};         // "OK" closes its window, and everything in it is gone then
        Witness *witness = new Witness;
        qApp->installEventFilter(witness);
        __block NSMenu *shown = nil;
        NSNotificationCenter *center = NSNotificationCenter.defaultCenter;
        id begins = [center addObserverForName:NSMenuDidBeginTrackingNotification object:nil queue:nil usingBlock:^(NSNotification *note)
        {
            shown = note.object;
            witness->note(u"MENU OPEN "_s + titlesOf(shown));
            // does what's chosen in it reach anybody?
            for (QWidget *one : QApplication::allWidgets())
            {
                if (auto *menu = qobject_cast<QMenu *>(one))
                    QObject::connect(menu, &QMenu::triggered, witness, [witness](const QAction *action) { witness->note(u"CHOSEN "_s + action->text()); });
            }
        }];
        id ends = [center addObserverForName:NSMenuDidEndTrackingNotification object:nil queue:nil usingBlock:^(NSNotification *) { shown = nil; witness->note(u"MENU GONE"_s); }];
        const auto at_ = [](const double seconds, const bool repeats, void (^block)(NSTimer *))
        {
            NSTimer *timer = [NSTimer timerWithTimeInterval:seconds repeats:repeats block:block];
            [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
            return timer;
        };
        // with "to" it's dragged there, in small steps, as a hand does it
        const bool isDrag = step.contains(u"to"_s);
        const int parts = step[u"parts"_s].toInt(30);
        const double pause = step[u"pause"_s].toDouble(16) / 1000.0;
        const double hold = isDrag ? (0.06 + (parts * pause) + 0.05) : (step[u"hold"_s].toInt(90) / 1000.0);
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
        if (isDrag)
        {
            const QPoint far = widget->mapTo(widget->window(), QPoint(step[u"to"_s].toArray()[0].toInt(), step[u"to"_s].toArray()[1].toInt()));
            const NSPoint end = NSMakePoint(far.x(), (NSHeight(window.contentView.frame) - far.y()));
            for (int i = 1; i <= parts; ++i)
            {
                const double part = static_cast<double>(i) / parts;
                at_((0.06 + (i * pause)), false, ^(NSTimer *)
                {
                    place = NSMakePoint((point.x + ((end.x - point.x) * part)), (point.y + ((end.y - point.y) * part)));
                    pointer = [window convertPointToScreen:place];
                    send(NSEventTypeLeftMouseDragged);
                    if (i == parts)
                        witness->note(u"dragged there"_s);
                });
            }
        }
        if (!step[u"noup"_s].toBool())
            at_(hold, false, ^(NSTimer *) { witness->note(u"let go"_s); send(isRight ? NSEventTypeRightMouseUp : NSEventTypeLeftMouseUp); });
        else        // let go as well, but nobody tells the app
            at_(hold, false, ^(NSTimer *) { held = 0; });
        // one of its entries by its name, also in a menu inside it
        if (step.contains(u"pick"_s))
        {
            QStringList path;
            for (const QJsonValue &part : step[u"pick"_s].toArray())
                path.append(part.toString());
            at_((hold + 0.35), false, ^(NSTimer *)
            {
                if (!shown)
                    return witness->note(u"NO MENU TO PICK FROM"_s);
                NSMenu *menu = shown;
                const QString why = chooseIn(menu, path);
                witness->note(why.isEmpty() ? u"PICKED"_s : (u"NOT PICKED "_s + why));
                [menu cancelTrackingWithoutAnimation];
            });
        }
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
                    // the pointer is there as well: what lies under the menu hears of it once that's closed
                    pointer = [one convertPointToScreen:NSMakePoint(60, (NSHeight(one.frame) - down))];
                    for (const NSEventType type : {NSEventTypeMouseMoved, NSEventTypeLeftMouseDown, NSEventTypeLeftMouseUp})
                    {
                        [NSApp postEvent:[NSEvent mouseEventWithType:type location:NSMakePoint(60, (NSHeight(one.frame) - down)) modifierFlags:0 timestamp:NSProcessInfo.processInfo.systemUptime
                            windowNumber:one.windowNumber context:nil eventNumber:0 clickCount:1 pressure:((type == NSEventTypeLeftMouseDown) ? 1 : 0)] atStart:NO];
                    }
                    break;
                }
            });
        }
        // again and again until it's gone: a menu can take its time to open, and one that nobody closes would hold up everything from then on
        NSTimer *closes = [[[NSTimer alloc] initWithFireDate:[NSDate dateWithTimeIntervalSinceNow:(hold + after)] interval:0.1 repeats:YES block:^(NSTimer *)
        {
            if (shown)
            {
                witness->note(u"still open"_s);
                [shown cancelTrackingWithoutAnimation];
            }
        }] autorelease];
        [NSRunLoop.mainRunLoop addTimer:closes forMode:NSRunLoopCommonModes];
        wait(static_cast<int>((hold + after) * 1000) + 120);
        [closes invalidate];
        [cover invalidate];
        [center removeObserver:begins];
        [center removeObserver:ends];
        isPointing = false;
        qApp->removeEventFilter(witness);
        const QJsonArray seen = witness->seen;
        delete witness;
        QWidget *under = still ? still->window()->childAt(at) : nullptr;
        QWidget *popup = QApplication::activePopupWidget();
        return {{u"ok"_s, true}, {u"seen"_s, seen}, {u"moves"_s, (moves - before)}, {u"buttons"_s, static_cast<int>(QGuiApplication::mouseButtons())}, {u"at"_s, QJsonArray {at.x(), at.y()}}
            , {u"under"_s, (under ? u"%1/%2"_s.arg(QString::fromLatin1(under->metaObject()->className()), under->objectName()) : u"-"_s)}
            , {u"popup"_s, (popup ? QString::fromLatin1(popup->metaObject()->className()) : u"-"_s)}
            , {u"grabber"_s, (QWidget::mouseGrabber() ? QString::fromLatin1(QWidget::mouseGrabber()->metaObject()->className()) : u"-"_s)}
            , {u"active"_s, static_cast<bool>(NSApp.active)}, {u"key"_s, static_cast<bool>(window.keyWindow)}};
    }
    // The menus at the top, all of them or one entry by its path
    if (what == u"bar")
    {
        // from Qt's side: the system only fills them for an app that's in front, and this one never is
        QMenuBar *top = nullptr;
        for (QWidget *one : QApplication::allWidgets())
        {
            if (auto *bar = qobject_cast<QMenuBar *>(one); bar && (bar->actions().size() > 2))
                top = bar;
        }
        if (!top)
            return {{u"ok"_s, false}, {u"why"_s, u"no menus"_s}};
        if (!step.contains(u"path"_s))
            return {{u"ok"_s, true}, {u"list"_s, allOf(top->actions())}};
        QList<QAction *> actions = top->actions();
        QAction *found = nullptr;
        for (const QJsonValue &part : step[u"path"_s].toArray())
        {
            if (found && found->menu())
            {
                emit found->menu()->aboutToShow();
                actions = found->menu()->actions();
            }
            const auto iter = std::ranges::find_if(actions, [&part](const QAction *action) { return action->isVisible() && action->text().remove(u'&').startsWith(part.toString()); });
            if ((iter == actions.cend()) || !(*iter)->isEnabled())
                return {{u"ok"_s, false}, {u"why"_s, part}};
            found = *iter;
        }
        found->trigger();
        return yes;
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
    if (what == u"reveal")
    {
        // a long page is scrolled until it can be seen
        for (QWidget *up = widget->parentWidget(); up; up = up->parentWidget())
        {
            if (auto *area = qobject_cast<QScrollArea *>(up))
                area->ensureWidgetVisible(widget, 20, 90);
        }
        return yes;
    }
    if (what == u"open")
    {
        // as if it had been double-clicked in Finder
        QFileOpenEvent event {QUrl(step[u"url"_s].toString())};
        QCoreApplication::sendEvent(qApp, &event);
        return yes;
    }
    if (what == u"select")
    {
        auto *view = qobject_cast<QAbstractItemView *>(widget);
        if (!view)
            return no(u"no list"_s);
        // in a column that's there to be seen, or the list doesn't scroll to it
        int column = 0;
        for (const auto *tree = qobject_cast<const QTreeView *>(view); tree && tree->isColumnHidden(column) && ((column + 1) < tree->model()->columnCount());)
            ++column;
        view->setCurrentIndex(view->model()->index(step[u"row"_s].toInt(), column));
        return {{u"ok"_s, true}, {u"text"_s, view->currentIndex().data().toString()}};
    }
    if (what == u"scroll")
    {
        auto *view = qobject_cast<QAbstractScrollArea *>(widget);
        if (!view)
            return no(u"nothing to scroll"_s);
        QScrollBar *bar = step[u"across"_s].toBool() ? view->horizontalScrollBar() : view->verticalScrollBar();
        bar->setValue(step[u"to"_s].toInt());
        return {{u"ok"_s, true}, {u"most"_s, bar->maximum()}};
    }
    // How smoothly it scrolls: a little further each time, painted, and how long that took. 120 pictures a second leave 8.3 ms for each
    if (what == u"smooth")
    {
        auto *view = qobject_cast<QAbstractScrollArea *>(widget);
        if (!view)
            return no(u"nothing to scroll"_s);
        QScrollBar *bar = view->verticalScrollBar();
        bar->setValue(step[u"from"_s].toInt());
        QCoreApplication::processEvents();
        QList<double> times;
        QJsonArray rests;           // the work in between that took long: at which frame, and how many ms
        const int by = step[u"by"_s].toInt(40);
        for (int i = 0, n = step[u"frames"_s].toInt(240); (i < n) && (bar->value() < bar->maximum()); ++i)
        {
            QElapsedTimer timer;
            timer.start();
            bar->setValue(bar->value() + by);
            const QPixmap painted = view->viewport()->grab();
            const double paint = timer.nsecsElapsed() / 1e6;
            QCoreApplication::processEvents();
            times.append(timer.nsecsElapsed() / 1e6);
            if ((times.last() - paint) > 3)
                rests.append(QJsonArray {i, (times.last() - paint)});
            // what's made meanwhile comes in between, as it does on a screen
            QThread::usleep(static_cast<unsigned long>(std::max(0.0, (8300 - (times.last() * 1000)))));
        }
        if (times.isEmpty())
            return no(u"nothing to scroll through"_s);
        const double sum = std::accumulate(times.cbegin(), times.cend(), 0.0);
        QList<double> sorted = times;
        std::ranges::sort(sorted);
        return {{u"ok"_s, true}, {u"frames"_s, times.size()}, {u"mean"_s, (sum / times.size())}, {u"p95"_s, sorted[(sorted.size() * 95) / 100]}, {u"longest"_s, sorted.last()}
            , {u"late"_s, static_cast<int>(std::ranges::count_if(times, [](const double t) { return t > 8.3; }))}, {u"at"_s, bar->value()}, {u"most"_s, bar->maximum()}, {u"rests"_s, rests}};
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
