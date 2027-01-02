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

#include "nativetoolbar.h"

#import <AppKit/AppKit.h>
#import <objc/runtime.h>

#include <algorithm>
#include <cmath>
#include <memory>

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QPoint>
#include <QPointer>
#include <QTimer>
#include <QWidget>

#include "base/global.h"
#include "gui/macutilities.h"

// The page's name and what there is to say about it. No button, so there's no glass under it
@interface SWTitleView : NSView
@property (nonatomic, strong) NSTextField *title;
@property (nonatomic, strong) NSTextField *subtitle;
@property (nonatomic, strong) NSLayoutConstraint *lead;     // between the button for the sidebar and the words
@end

@implementation SWTitleView
- (instancetype)init
{
    if ((self = [super initWithFrame:NSMakeRect(0, 0, 200, 36)]))
    {
        _title = [NSTextField labelWithString:@""];
        _title.font = [NSFont systemFontOfSize:15 weight:NSFontWeightBold];
        _title.lineBreakMode = NSLineBreakByTruncatingTail;
        _subtitle = [NSTextField labelWithString:@""];
        _subtitle.font = [NSFont monospacedDigitSystemFontOfSize:11 weight:NSFontWeightRegular];
        _subtitle.textColor = NSColor.secondaryLabelColor;
        _subtitle.lineBreakMode = NSLineBreakByTruncatingTail;
        NSStackView *stack = [NSStackView stackViewWithViews:@[_title, _subtitle]];
        stack.orientation = NSUserInterfaceLayoutOrientationVertical;
        stack.alignment = NSLayoutAttributeLeading;
        stack.spacing = 0;
        stack.translatesAutoresizingMaskIntoConstraints = NO;
        [self addSubview:stack];
        _lead = [stack.leadingAnchor constraintEqualToAnchor:self.leadingAnchor constant:22];
        [NSLayoutConstraint activateConstraints:@[_lead, [stack.trailingAnchor constraintEqualToAnchor:self.trailingAnchor]
            , [stack.centerYAnchor constraintEqualToAnchor:self.centerYAnchor], [self.heightAnchor constraintEqualToConstant:36]
            , [self.widthAnchor constraintLessThanOrEqualToConstant:340]]];
        for (NSTextField *label in @[_title, _subtitle])
            [label setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow forOrientation:NSLayoutConstraintOrientationHorizontal];
        [self setContentHuggingPriority:NSLayoutPriorityRequired forOrientation:NSLayoutConstraintOrientationHorizontal];
    }
    return self;
}
- (BOOL)mouseDownCanMoveWindow { return YES; }
// The words keep a click to themselves, and the window couldn't be moved by its own name
- (NSView *)hitTest:(NSPoint)point { return [super hitTest:point] ? self : nil; }
@end

// It keeps the button's release to itself. The page under it went on believing that it's held, and nothing reacted to the pointer until the next click:
// no stills under it after the pictures were made larger (Dio, Jan 1). While it's held it stands where the hand is, whatever size came of it
@interface SWSlider : NSSlider
@property (nonatomic) BOOL isHeld;
@end

@implementation SWSlider
- (void)mouseDown:(NSEvent *)event
{
    NSWindow *window = self.window;
    self.isHeld = YES;
    [super mouseDown:event];
    if (NSEvent.pressedMouseButtons & 1)
    {
        // macOS 27 comes back right away and goes on with the events that follow. It's over when the button comes up
        __block id monitor = nil;
        monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskLeftMouseUp handler:^NSEvent *(NSEvent *up)
        {
            if (monitor)
                [NSEvent removeMonitor:monitor];
            monitor = nil;
            dispatch_async(dispatch_get_main_queue(), ^{
                self.isHeld = NO;
                MacUtils::settleMouseButtons(window);
            });
            return up;
        }];
        return;
    }
    self.isHeld = NO;
    MacUtils::settleMouseButtons(window);
}
@end

// Room that's as wide as it has to be
@interface SWRoomView : NSView
@property (nonatomic, strong) NSLayoutConstraint *room;
@end

@implementation SWRoomView
- (instancetype)init
{
    if ((self = [super initWithFrame:NSMakeRect(0, 0, 10, 20)]))
    {
        _room = [self.widthAnchor constraintEqualToConstant:1];
        _room.active = YES;
        [self.heightAnchor constraintEqualToConstant:20].active = YES;
    }
    return self;
}
- (BOOL)mouseDownCanMoveWindow { return YES; }
@end

// What happens at a click. It lives as long as the item it belongs to
@interface SWPress : NSObject
@property (nonatomic, copy) void (^block)(id sender);
+ (void)on:(id)item do:(void (^)(id sender))block;
@end

@implementation SWPress
+ (void)on:(id)item do:(void (^)(id sender))block
{
    SWPress *press = [SWPress new];
    press.block = block;
    objc_setAssociatedObject(item, @selector(press:), press, OBJC_ASSOCIATION_RETAIN_NONATOMIC);
    [item setTarget:press];
    [item setAction:@selector(press:)];
}
- (void)press:(id)sender
{
    if (self.block)
        self.block(sender);
}
@end

using MakeItem = NSToolbarItem *(^)(NSToolbarItemIdentifier identifier);

@interface SWToolbarHelper : NSObject <NSToolbarDelegate, NSSearchFieldDelegate>
@property (nonatomic, assign) NativeToolbar *owner;
@property (nonatomic, strong) NSMutableDictionary<NSToolbarItemIdentifier, MakeItem> *makers;
@property (nonatomic, strong) NSArray<NSToolbarItemIdentifier> *usual;
@property (nonatomic, strong) NSArray<NSToolbarItemIdentifier> *all;
@property (nonatomic, strong) NSMutableSet<NSToolbarItemIdentifier> *hidden;
@end

@implementation SWToolbarHelper

- (instancetype)init
{
    if ((self = [super init]))
    {
        _makers = [NSMutableDictionary new];
        _hidden = [NSMutableSet new];
    }
    return self;
}

- (NSArray<NSToolbarItemIdentifier> *)toolbarDefaultItemIdentifiers:(NSToolbar *)toolbar { return self.usual; }
- (NSArray<NSToolbarItemIdentifier> *)toolbarAllowedItemIdentifiers:(NSToolbar *)toolbar { return self.all; }

- (NSToolbarItem *)toolbar:(NSToolbar *)toolbar itemForItemIdentifier:(NSToolbarItemIdentifier)identifier willBeInsertedIntoToolbar:(BOOL)flag
{
    const MakeItem make = self.makers[identifier];
    NSToolbarItem *item = make ? make(identifier) : nil;
    if (flag && [self.hidden containsObject:identifier])
        item.hidden = YES;
    return item;
}

- (NSSet<NSToolbarItemIdentifier> *)toolbarImmovableItemIdentifiers:(NSToolbar *)toolbar
{
    return [NSSet setWithArray:@[@"room", @"sidebar", @"title"]];
}

- (BOOL)toolbar:(NSToolbar *)toolbar itemIdentifier:(NSToolbarItemIdentifier)identifier canBeInsertedAtIndex:(NSInteger)index
{
    // what's over the sidebar stays there
    return index >= 3;
}

- (void)controlTextDidChange:(NSNotification *)notification
{
    emit self.owner->searchEdited(QString::fromNSString([notification.object stringValue]));
}

- (BOOL)control:(NSControl *)control textView:(NSTextView *)view doCommandBySelector:(SEL)selector
{
    if (selector == @selector(insertNewline:))
    {
        emit self.owner->searchEntered(QString::fromNSString(control.stringValue));
        return YES;
    }
    if (selector == @selector(cancelOperation:))
    {
        control.stringValue = @"";
        emit self.owner->searchEdited({});
        self.owner->leaveSearch();
        return YES;
    }
    return NO;
}

- (void)observeValueForKeyPath:(NSString *)path ofObject:(id)object change:(NSDictionary *)change context:(void *)context
{
    if (NativeToolbar *owner = self.owner)
        emit owner->visibilityChanged(owner->isVisible());
}

@end

namespace
{
    NSImage *imageOf(const QString &symbol, const QString &name)
    {
        return [NSImage imageWithSystemSymbolName:symbol.toNSString() accessibilityDescription:name.toNSString()];
    }

    QString nameOf(const QAction *action)
    {
        QString text = action->text();
        return text.remove(u'&').remove(u"..."_s).remove(u'\u2026').trimmed();
    }

    // On: the filled one of the same symbol
    QString symbolOf(const QAction *action, const QString &symbol)
    {
        return (action->isCheckable() && action->isChecked() && !symbol.endsWith(u".fill")) ? (symbol + u".fill") : symbol;
    }

    void update(NSToolbarItem *item, const QAction *action, const QString &symbol)
    {
        const QString name = nameOf(action);
        item.enabled = action->isEnabled();
        NSImage *image = imageOf(symbolOf(action, symbol), name);
        item.image = image ? image : imageOf(symbol, name);
        item.label = name.toNSString();
        item.toolTip = QString(action->toolTip().isEmpty() ? name : action->toolTip()).remove(u"..."_s).toNSString();
    }

    NSToolbarItemIdentifier identifierOf(const QString &id)
    {
        if (id == NativeToolbar::SPACE)
            return NSToolbarSpaceItemIdentifier;
        if (id == NativeToolbar::SPRING)
            return NSToolbarFlexibleSpaceItemIdentifier;
        return id.toNSString();
    }
}

struct NativeToolbar::Private
{
    QPointer<QWidget> window;
    SWToolbarHelper *helper = nil;
    NSToolbar *toolbar = nil;
    SWTitleView *title = nil;
    __weak SWRoomView *room = nil;
    __weak SWSlider *slider = nil;
    __weak NSSearchField *search = nil;
    QStringList order;                  // as they were added
    QString searchHint;
    QString searchText;
    QPointer<QMenu> searchMenu;
    double sliderValue = 0;
    bool isSliderOn = false;
    double edgeAt = 220;

    NSWindow *native() const
    {
        return [(__bridge NSView *) reinterpret_cast<void *>(window->winId()) window];
    }

    NSToolbarItem *item(const QString &id) const
    {
        NSString *wanted = id.toNSString();
        for (NSToolbarItem *item in toolbar.items)
        {
            if ([item.itemIdentifier isEqualToString:wanted])
                return item;
        }
        return nil;
    }

    // The room in front of the title grows by as much as it's still away from where it belongs
    void placeEdge() const
    {
        SWRoomView *view = room;
        if (!view || !title.window)
            return;
        title.lead.constant = (edgeAt > 100) ? 22 : 8;
        [view.window layoutIfNeeded];
        const double now = NSMinX([title convertRect:title.bounds toView:nil]);
        const double wanted = edgeAt - 2;
        const double width = std::max(1.0, (view.room.constant + (wanted - now)));
        if (std::abs(width - view.room.constant) < 0.5)
            return;
        view.room.constant = width;
        [view.window layoutIfNeeded];
    }
};

NativeToolbar::NativeToolbar(QWidget *window)
    : QObject(window)
    , d {std::make_unique<Private>()}
{
    d->window = window;
    d->helper = [SWToolbarHelper new];
    d->helper.owner = this;
}

NativeToolbar::~NativeToolbar()
{
    if (d->toolbar)
        [d->toolbar removeObserver:d->helper forKeyPath:@"visible"];
    d->helper.owner = nullptr;
    d->toolbar.delegate = nil;
    d->search.delegate = nil;
}

void NativeToolbar::addButton(const Button &button, const bool isProminent)
{
    d->order.append(button.id);
    const QPointer<QAction> action = button.action;
    const QString symbol = button.symbol;
    d->helper.makers[button.id.toNSString()] = [^NSToolbarItem *(NSToolbarItemIdentifier identifier)
    {
        if (!action)
            return nil;
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
        item.autovalidates = NO;
        item.bordered = YES;
        update(item, action, symbol);
        item.paletteLabel = item.label;
        if (isProminent)
            item.style = NSToolbarItemStyleProminent;
        [SWPress on:item do:^(id) { if (action) action->trigger(); }];
        __weak NSToolbarItem *weak = item;
        QObject::connect(action, &QAction::changed, this, [weak, action, symbol]
        {
            if (NSToolbarItem *strong = weak; strong && action)
                update(strong, action, symbol);
        });
        return item;
    } copy];
}

void NativeToolbar::addGroup(const QString &id, const QString &groupName, const QList<Button> &all, const bool isSwitch)
{
    d->order.append(id);
    // a block keeps a reference as it is, so it gets copies
    const QString name = groupName;
    const QList<Button> buttons = all;
    d->helper.makers[id.toNSString()] = [^NSToolbarItem *(NSToolbarItemIdentifier identifier)
    {
        NSMutableArray<NSImage *> *images = [NSMutableArray new];
        NSMutableArray<NSString *> *labels = [NSMutableArray new];
        for (const Button &button : buttons)
        {
            [images addObject:imageOf(button.symbol, nameOf(button.action))];
            [labels addObject:nameOf(button.action).toNSString()];
        }
        NSToolbarItemGroup *group = [NSToolbarItemGroup groupWithItemIdentifier:identifier images:images
            selectionMode:(isSwitch ? NSToolbarItemGroupSelectionModeSelectOne : NSToolbarItemGroupSelectionModeMomentary) labels:labels target:nil action:nil];
        group.label = name.toNSString();
        group.paletteLabel = group.label;
        group.autovalidates = NO;
        [SWPress on:group do:^(NSToolbarItemGroup *sender)
        {
            const NSInteger index = sender.selectedIndex;
            if ((index >= 0) && (index < buttons.size()) && buttons[index].action)
                buttons[index].action->trigger();
        }];
        __weak NSToolbarItemGroup *weak = group;
        const auto show = [weak, buttons, isSwitch]
        {
            NSToolbarItemGroup *strong = weak;
            if (!strong)
                return;
            bool isAny = false;
            NSInteger chosen = -1;
            for (qsizetype i = 0; i < buttons.size(); ++i)
            {
                const QAction *action = buttons[i].action;
                NSToolbarItem *part = strong.subitems[i];
                part.autovalidates = NO;
                part.enabled = action->isEnabled();
                part.toolTip = QString(action->toolTip()).remove(u"..."_s).toNSString();
                isAny = isAny || action->isEnabled();
                if (isSwitch && action->isChecked())
                    chosen = i;
            }
            if ((chosen >= 0) && (strong.selectedIndex != chosen))
                strong.selectedIndex = chosen;
            strong.enabled = isAny;
        };
        show();
        // once all of them have changed: for a moment the former one and the new one are both chosen, and the system went on showing both
        const auto isWaiting = std::make_shared<bool>(false);
        for (const Button &button : buttons)
        {
            QObject::connect(button.action, &QAction::changed, this, [this, show, isWaiting]
            {
                if (*isWaiting)
                    return;
                *isWaiting = true;
                QTimer::singleShot(0, this, [show, isWaiting]
                {
                    *isWaiting = false;
                    show();
                });
            });
        }
        return group;
    } copy];
}

void NativeToolbar::addMenu(const QString &id, const QString &menuName, const QString &menuSymbol, QMenu *menu, const bool isProminent)
{
    d->order.append(id);
    const QString name = menuName;
    const QString symbol = menuSymbol;
    const QPointer<QMenu> content = menu;
    d->helper.makers[id.toNSString()] = [^NSToolbarItem *(NSToolbarItemIdentifier identifier)
    {
        if (!content)
            return nil;
        NSMenuToolbarItem *item = [[NSMenuToolbarItem alloc] initWithItemIdentifier:identifier];
        item.autovalidates = NO;
        item.bordered = YES;
        item.image = imageOf(symbol, name);
        item.label = name.toNSString();
        item.paletteLabel = item.label;
        item.toolTip = item.label;
        item.menu = content->toNSMenu();
        item.showsIndicator = isProminent ? NO : YES;
        if (isProminent)
        {
            item.style = NSToolbarItemStyleProminent;
            item.backgroundTintColor = [NSColor colorWithName:nil dynamicProvider:^NSColor *(NSAppearance *appearance)
            {
                const bool isDark = [[appearance bestMatchFromAppearancesWithNames:@[NSAppearanceNameAqua, NSAppearanceNameDarkAqua]] isEqualToString:NSAppearanceNameDarkAqua];
                return isDark ? [NSColor colorWithSRGBRed:0.184 green:0.384 blue:0.910 alpha:1] : [NSColor colorWithSRGBRed:0.141 green:0.325 blue:0.831 alpha:1];
            }];
        }
        return item;
    } copy];
}

void NativeToolbar::addSlider(const QString &id, const QString &sliderName)
{
    d->order.append(id);
    const QString name = sliderName;
    Private *const p = d.get();
    d->helper.makers[id.toNSString()] = [^NSToolbarItem *(NSToolbarItemIdentifier identifier)
    {
        SWSlider *slider = [SWSlider sliderWithValue:p->sliderValue minValue:0 maxValue:1 target:nil action:nil];
        slider.controlSize = NSControlSizeSmall;
        slider.enabled = p->isSliderOn;
        slider.continuous = YES;
        slider.accessibilityLabel = name.toNSString();
        [slider.widthAnchor constraintEqualToConstant:92].active = YES;
        [SWPress on:slider do:^(NSSlider *sender) { emit sliderMoved(sender.doubleValue); }];
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
        item.view = slider;
        item.bordered = NO;
        item.label = name.toNSString();
        item.paletteLabel = item.label;
        item.toolTip = item.label;
        item.visibilityPriority = NSToolbarItemVisibilityPriorityLow;
        p->slider = slider;
        return item;
    } copy];
}

void NativeToolbar::addSearch(const QString &id, const QString &fieldName)
{
    d->order.append(id);
    const QString name = fieldName;
    Private *const p = d.get();
    d->helper.makers[id.toNSString()] = [^NSToolbarItem *(NSToolbarItemIdentifier identifier)
    {
        NSSearchToolbarItem *item = [[NSSearchToolbarItem alloc] initWithItemIdentifier:identifier];
        item.label = name.toNSString();
        item.paletteLabel = item.label;
        item.preferredWidthForSearchField = 230;
        item.resignsFirstResponderWithCancel = YES;
        item.visibilityPriority = NSToolbarItemVisibilityPriorityHigh;
        NSSearchField *field = item.searchField;
        field.delegate = p->helper;
        field.placeholderString = p->searchHint.toNSString();
        field.stringValue = p->searchText.toNSString();
        field.sendsWholeSearchString = NO;
        if (p->searchMenu)
            field.searchMenuTemplate = p->searchMenu->toNSMenu();
        p->search = field;
        return item;
    } copy];
}

void NativeToolbar::install(const QStringList &usual)
{
    NSWindow *window = d->native();
    if (!window || d->toolbar)
        return;

    Private *const p = d.get();
    d->title = [SWTitleView new];
    d->helper.makers[@"room"] = [^NSToolbarItem *(NSToolbarItemIdentifier identifier)
    {
        SWRoomView *view = [SWRoomView new];
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
        item.view = view;
        item.bordered = NO;
        item.label = @"";
        item.visibilityPriority = NSToolbarItemVisibilityPriorityUser;
        p->room = view;
        return item;
    } copy];
    SWTitleView *title = d->title;
    d->helper.makers[@"title"] = [^NSToolbarItem *(NSToolbarItemIdentifier identifier)
    {
        NSToolbarItem *item = [[NSToolbarItem alloc] initWithItemIdentifier:identifier];
        item.view = title;
        item.bordered = NO;
        item.label = @"";
        item.visibilityPriority = NSToolbarItemVisibilityPriorityUser;
        return item;
    } copy];

    const auto listOf = [](const QStringList &ids)
    {
        NSMutableArray<NSToolbarItemIdentifier> *list = [NSMutableArray new];
        for (const QString &id : ids)
            [list addObject:identifierOf(id)];
        return list;
    };
    d->helper.usual = listOf(usual);
    NSMutableArray<NSToolbarItemIdentifier> *all = listOf(d->order);
    [all insertObject:@"title" atIndex:0];
    [all insertObject:@"room" atIndex:0];
    [all addObject:NSToolbarSpaceItemIdentifier];
    [all addObject:NSToolbarFlexibleSpaceItemIdentifier];
    d->helper.all = all;

    d->toolbar = [[NSToolbar alloc] initWithIdentifier:@"Sharewright.Window"];
    d->toolbar.delegate = d->helper;
    d->toolbar.displayMode = NSToolbarDisplayModeIconOnly;
    d->toolbar.allowsUserCustomization = YES;
    d->toolbar.autosavesConfiguration = YES;
    window.toolbarStyle = NSWindowToolbarStyleUnified;
    window.titleVisibility = NSWindowTitleHidden;
    window.titlebarSeparatorStyle = NSTitlebarSeparatorStyleNone;
    window.toolbar = d->toolbar;
    [d->toolbar addObserver:d->helper forKeyPath:@"visible" options:0 context:nil];
    // it isn't laid out before the window is
    QTimer::singleShot(0, this, [p] { p->placeEdge(); });
    QTimer::singleShot(200, this, [p] { p->placeEdge(); });
}

bool NativeToolbar::isInstalled() const
{
    return d->toolbar != nil;
}

void NativeToolbar::setShown(const QString &id, const bool isShown)
{
    NSString *identifier = id.toNSString();
    if (isShown)
        [d->helper.hidden removeObject:identifier];
    else
        [d->helper.hidden addObject:identifier];
    if (NSToolbarItem *item = d->item(id); item && (item.hidden == isShown))
        item.hidden = !isShown;
}

void NativeToolbar::setTitle(const QString &title, const QString &subtitle)
{
    NSWindow *window = d->native();
    if (!window)
        return;
    if (![window.title isEqualToString:title.toNSString()])
        d->window->setWindowTitle(title);
    if (![d->title.title.stringValue isEqualToString:title.toNSString()])
        d->title.title.stringValue = title.toNSString();
    if (![d->title.subtitle.stringValue isEqualToString:subtitle.toNSString()])
        d->title.subtitle.stringValue = subtitle.toNSString();
    d->title.subtitle.hidden = subtitle.isEmpty();
}

void NativeToolbar::setEdge(const double x)
{
    d->edgeAt = x;
    d->placeEdge();
}

bool NativeToolbar::isVisible() const
{
    return d->toolbar.visible;
}

void NativeToolbar::setVisible(const bool isVisible)
{
    d->toolbar.visible = isVisible;
}

void NativeToolbar::customize()
{
    [d->toolbar runCustomizationPalette:nil];
}

void NativeToolbar::setSlider(const double value, const bool isEnabled)
{
    d->sliderValue = value;
    d->isSliderOn = isEnabled;
    if (SWSlider *slider = d->slider)
    {
        slider.enabled = isEnabled;
        if (!slider.isHeld && (std::abs(slider.doubleValue - value) > 0.002))
            slider.doubleValue = value;
    }
}

QString NativeToolbar::searchText() const
{
    return d->search ? QString::fromNSString(d->search.stringValue) : d->searchText;
}

void NativeToolbar::setSearchText(const QString &text)
{
    d->searchText = text;
    if (NSSearchField *field = d->search; field && ![field.stringValue isEqualToString:text.toNSString()])
        field.stringValue = text.toNSString();
}

void NativeToolbar::setSearchHint(const QString &hint)
{
    d->searchHint = hint;
    d->search.placeholderString = hint.toNSString();
}

void NativeToolbar::setSearchMenu(QMenu *menu)
{
    d->searchMenu = menu;
    d->search.searchMenuTemplate = menu ? menu->toNSMenu() : nil;
}

void NativeToolbar::makeRoom(QWidget *window)
{
    NSWindow *native = [(__bridge NSView *) reinterpret_cast<void *>(window->winId()) window];
    if (!native || native.toolbar)
        return;
    NSToolbar *toolbar = [[NSToolbar alloc] initWithIdentifier:@"room"];
    toolbar.allowsUserCustomization = NO;
    native.toolbar = toolbar;
    native.toolbarStyle = NSWindowToolbarStyleUnified;
    native.titleVisibility = NSWindowTitleHidden;
    native.titlebarSeparatorStyle = NSTitlebarSeparatorStyleNone;
}

void NativeToolbar::letMove(QWidget *window, const std::function<bool (const QPoint &)> &isFree)
{
    const QPointer<QWidget> guard {window};
    const std::function<bool (const QPoint &)> isFreeAt = isFree;
    id monitor = [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskLeftMouseDown handler:^NSEvent *(NSEvent *event)
    {
        if (!guard || !guard->windowHandle() || (event.modifierFlags & NSEventModifierFlagControl) || QApplication::activePopupWidget())
            return event;
        NSView *page = (__bridge NSView *) reinterpret_cast<void *>(guard->winId());
        NSWindow *native = page.window;
        if (!native || (event.window != native) || native.attachedSheet || (native.styleMask & NSWindowStyleMaskFullScreen))
            return event;
        const NSPoint at = event.locationInWindow;
        if (([page.superview hitTest:at] != page) || !isFreeAt({qRound(at.x), qRound(NSHeight(page.frame) - at.y)}))
            return event;

        if (event.clickCount == 2)
        {
            // as it's set for every window
            NSString *what = [NSUserDefaults.standardUserDefaults stringForKey:@"AppleActionOnDoubleClick"];
            if ([what isEqualToString:@"Minimize"])
                [native performMiniaturize:nil];
            else if (![what isEqualToString:@"None"])
                [native performZoom:nil];
            return nil;
        }
        if (!native.keyWindow && !(event.modifierFlags & NSEventModifierFlagCommand))
            [native makeKeyAndOrderFront:nil];
        [native performWindowDragWithEvent:event];
        // the page never hears of it: the button's release doesn't come back from there
        return nil;
    }];
    QObject::connect(window, &QObject::destroyed, qApp, [monitor] { [NSEvent removeMonitor:monitor]; });
}

bool NativeToolbar::isSearchFocused() const
{
    NSSearchField *field = d->search;
    return field && field.currentEditor;
}

void NativeToolbar::leaveSearch()
{
    if (isSearchFocused() && d->window)
        [d->native() makeFirstResponder:(__bridge NSView *) reinterpret_cast<void *>(d->window->winId())];
}

void NativeToolbar::focusSearch()
{
    if (NSSearchField *field = d->search)
    {
        for (NSToolbarItem *item in d->toolbar.items)
        {
            if ([item isKindOfClass:NSSearchToolbarItem.class])
                [static_cast<NSSearchToolbarItem *>(item) beginSearchInteraction];
        }
        [field.window makeFirstResponder:field];
    }
}
