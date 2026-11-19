// CK3 Access, the launcher (macOS): pick a playset, its DLC and mods, and start the game with the mod in it.
// AppKit's own controls, so VoiceOver reads them; everything the windows show comes from launcher::Session.
//
// Keys (the README's "The launcher"): the main window is a column read with Up and Down (Home and End, or Command
// with Up and Down, for its ends) as well as Tab; Return or Space presses a button. In the DLC and mod windows the
// active list and the inactive list are the two Tab stops; Return or Space moves the row to the other list and the
// cursor stays at that row of its own list; Shift with Up, Down, Home or End moves an active mod in the load order.
// Escape closes a window.
//
// --selftest STEPS: the window is driven by its own key events (sent to its own windows, never to the desktop: the
// app does not activate and its windows are off-screen), and what each step leaves focused is printed, for
// tools/launcher_selftest.py. The game is not started (unless CK3ACCESS_LAUNCHER_START is set); what would be started
// is printed.
#import <AppKit/AppKit.h>

#include <crt_externs.h>
#include <fcntl.h>
#include <libproc.h>
#include <spawn.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/loc.h"
#include "launcher/session.h"

using namespace ck3::launcher;

namespace {

Session g_session;
bool g_selftest = false;

NSString* ns(const std::string& s) {
  NSString* r = [NSString stringWithUTF8String:s.c_str()];
  return r ? r : @"";
}
std::string str(NSString* s) { return s.UTF8String ? s.UTF8String : ""; }
NSString* T(const char* key) { return ns(text(key)); }

void test_line(const std::string& line) {
  if (!g_selftest) return;
  std::printf("%s\n", line.c_str());
  std::fflush(stdout);
}

// urgent: immediate key feedback, said at once, cutting off what was being said.
void announce(NSString* what, bool urgent = false) {
  test_line(std::string(urgent ? "say: " : "announce: ") + str(what));
  NSAccessibilityPostNotificationWithUserInfo(
      NSApp, NSAccessibilityAnnouncementRequestedNotification,
      @{NSAccessibilityAnnouncementKey : what,
        NSAccessibilityPriorityKey : @(urgent ? NSAccessibilityPriorityHigh : NSAccessibilityPriorityLow)});
}

void place(NSWindow* w) {
  if (g_selftest) [w setFrameOrigin:NSMakePoint(-20000, -20000)];  // never seen, never in the way
  else [w center];
}

NSString* g_alert_text = nil;  // what the alert on screen says, for the self-test's reading
NSAlert* g_alert = nil;        // and the alert itself

void show_message(const std::string& message) {
  if (message.empty()) return;
  test_line("alert: " + message);
  NSAlert* a = [[NSAlert alloc] init];
  a.messageText = ns(message);
  [a addButtonWithTitle:T("button.ok")];
  g_alert_text = a.messageText;
  g_alert = a;
  place(a.window);
  [a runModal];
  g_alert_text = nil;
  g_alert = nil;
}

// A name typed by the player; false when cancelled.
bool ask_name(NSString* title, const std::string& initial, std::string& out) {
  NSAlert* a = [[NSAlert alloc] init];
  a.messageText = title;
  [a addButtonWithTitle:T("button.ok")];
  NSButton* cancel = [a addButtonWithTitle:T("button.cancel")];
  cancel.keyEquivalent = @"\033";  // Escape, whatever the button is called in the player's language
  NSTextField* field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 280, 24)];
  field.stringValue = ns(initial);
  field.placeholderString = T("playsets.name");
  field.accessibilityLabel = T("playsets.name");
  a.accessoryView = field;
  a.window.initialFirstResponder = field;
  [a layout];
  place(a.window);
  g_alert_text = title;
  g_alert = a;
  const NSModalResponse r = [a runModal];
  g_alert_text = nil;
  g_alert = nil;
  out = str(field.stringValue);
  return r == NSAlertFirstButtonReturn;
}

bool confirm(NSString* question, NSString* yes) {
  NSAlert* a = [[NSAlert alloc] init];
  a.messageText = question;
  [a addButtonWithTitle:yes];
  NSButton* cancel = [a addButtonWithTitle:T("button.cancel")];
  cancel.keyEquivalent = @"\033";
  place(a.window);
  g_alert_text = question;
  g_alert = a;
  const NSModalResponse r = [a runModal];
  g_alert_text = nil;
  g_alert = nil;
  return r == NSAlertFirstButtonReturn;
}

unichar key_char(NSEvent* e) {
  NSString* c = e.charactersIgnoringModifiers;
  return c.length ? [c characterAtIndex:0] : 0;
}
NSEventModifierFlags mods_of(NSEvent* e) {
  return e.modifierFlags & (NSEventModifierFlagShift | NSEventModifierFlagCommand | NSEventModifierFlagOption |
                            NSEventModifierFlagControl);
}
bool is_activate(unichar c) { return c == '\r' || c == 3 || c == ' '; }

}  // namespace

// ---- a window whose controls are a column read with Up and Down ----

@interface LauncherWindow : NSWindow
@property(strong) NSArray<NSView*>* column;  // the order Up and Down walk; empty: the window has none
@property(assign) BOOL closesOnEscape;
- (BOOL)handleKey:(NSEvent*)e from:(NSView*)view;
@end

@implementation LauncherWindow
- (BOOL)handleKey:(NSEvent*)e from:(NSView*)view {
  const unichar c = key_char(e);
  const NSEventModifierFlags m = mods_of(e);
  if (c == 27 && m == 0) {
    if (self.closesOnEscape) [self performClose:nil];
    return self.closesOnEscape;
  }
  // Tab and Shift+Tab along the key-view loop (handled here rather than left to AppKit, which only does it in the
  // key window and only when the system's keyboard-navigation setting is on).
  if (c == '\t' && m == 0) {
    [self selectNextKeyView:nil];
    return YES;
  }
  if (c == 25 || (c == '\t' && m == NSEventModifierFlagShift)) {
    [self selectPreviousKeyView:nil];
    return YES;
  }
  if (is_activate(c) && m == 0 && [view isKindOfClass:[NSButton class]]) {  // Return and Space alike
    [(NSButton*)view performClick:nil];
    return YES;
  }
  const NSUInteger at = [self.column indexOfObject:view];
  if (at == NSNotFound || self.column.count == 0) return NO;
  NSInteger to = -1;
  const bool cmd = m == NSEventModifierFlagCommand;
  if ((c == NSUpArrowFunctionKey && m == 0)) to = at > 0 ? (NSInteger)at - 1 : (NSInteger)at;
  else if (c == NSDownArrowFunctionKey && m == 0) to = at + 1 < self.column.count ? (NSInteger)at + 1 : (NSInteger)at;
  else if ((c == NSHomeFunctionKey && m == 0) || (c == NSUpArrowFunctionKey && cmd)) to = 0;
  else if ((c == NSEndFunctionKey && m == 0) || (c == NSDownArrowFunctionKey && cmd)) to = (NSInteger)self.column.count - 1;
  else return NO;
  if (to != (NSInteger)at) [self makeFirstResponder:self.column[(NSUInteger)to]];  // the edge is silent
  return YES;
}
- (void)keyDown:(NSEvent*)e {
  if (key_char(e) == 27 && self.closesOnEscape) {
    [self performClose:nil];
    return;
  }
  [super keyDown:e];
}
- (void)cancelOperation:(id)sender {
  if (self.closesOnEscape) [self performClose:nil];
}
@end

// A button that Tab and the arrows reach whatever the system's keyboard-navigation setting, and that Return presses.
@interface FocusButton : NSButton
@end
@implementation FocusButton
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)canBecomeKeyView { return YES; }
- (void)keyDown:(NSEvent*)e {
  if ([self.window isKindOfClass:[LauncherWindow class]] && [(LauncherWindow*)self.window handleKey:e from:self]) return;
  [super keyDown:e];
}
@end

// A line of text that takes the keyboard focus, so it can be the first thing read.
@interface FocusText : NSTextField
@end
@implementation FocusText
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)canBecomeKeyView { return YES; }
- (BOOL)becomeFirstResponder {
  [self setKeyboardFocusRingNeedsDisplayInRect:self.bounds];
  return YES;
}
- (BOOL)resignFirstResponder {
  [self setKeyboardFocusRingNeedsDisplayInRect:self.bounds];
  return YES;
}
- (void)drawFocusRingMask { NSRectFill(self.bounds); }
- (NSRect)focusRingMaskBounds { return self.bounds; }
- (void)keyDown:(NSEvent*)e {
  if ([self.window isKindOfClass:[LauncherWindow class]] && [(LauncherWindow*)self.window handleKey:e from:self]) return;
  [super keyDown:e];
}
@end

// ---- a list whose Return, Space and Shift-moves go to its owner ----

@class KeyTable;
@protocol KeyTableOwner
- (void)activateRowOf:(KeyTable*)table;
- (void)move:(KeyTable*)table key:(unichar)c command:(BOOL)cmd;
@end

@interface KeyTable : NSTableView
@property(weak) id<KeyTableOwner> owner;
@end
@implementation KeyTable
- (BOOL)becomeFirstResponder {
  const BOOL ok = [super becomeFirstResponder];
  if (ok && self.numberOfRows > 0 && self.selectedRow < 0)
    [self selectRowIndexes:[NSIndexSet indexSetWithIndex:0] byExtendingSelection:NO];
  return ok;
}
- (void)selectRow:(NSInteger)row {
  if (row < 0 || row >= self.numberOfRows) {
    [self deselectAll:nil];
    return;
  }
  [self selectRowIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)row] byExtendingSelection:NO];
  [self scrollRowToVisible:row];
}
- (void)keyDown:(NSEvent*)e {
  const unichar c = key_char(e);
  const NSEventModifierFlags m = mods_of(e);
  if (is_activate(c) && m == 0) {
    if (e.isARepeat) return;  // a held key moves one mod, not a run of them
    [self.owner activateRowOf:self];
    return;
  }
  if (c == 27 && m == 0) {
    [self.window performClose:nil];
    return;
  }
  if ((c == '\t' || c == 25) && [self.window isKindOfClass:[LauncherWindow class]]) {
    [(LauncherWindow*)self.window handleKey:e from:self];
    return;
  }
  const bool arrows = c == NSUpArrowFunctionKey || c == NSDownArrowFunctionKey;
  const bool ends = c == NSHomeFunctionKey || c == NSEndFunctionKey;
  if ((arrows || ends) && (m == NSEventModifierFlagShift || m == (NSEventModifierFlagShift | NSEventModifierFlagCommand))) {
    [self.owner move:self key:c command:(m & NSEventModifierFlagCommand) != 0];
    return;
  }
  if ((ends && m == 0) || (arrows && m == NSEventModifierFlagCommand)) {  // NSTableView only scrolls on these
    if (self.numberOfRows > 0)
      [self selectRow:(c == NSHomeFunctionKey || c == NSUpArrowFunctionKey) ? 0 : self.numberOfRows - 1];
    return;
  }
  [super keyDown:e];
}
@end

// A plain one-column list of strings, as a view-based table (the kind VoiceOver is built around).
@interface StringList : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property(nonatomic, assign) std::vector<std::string>* rows;
@end
@implementation StringList
- (NSString*)rowText:(NSInteger)row {
  return self.rows && row >= 0 && row < (NSInteger)self.rows->size() ? ns((*self.rows)[(size_t)row]) : @"";
}
- (NSInteger)numberOfRowsInTableView:(NSTableView*)t { return self.rows ? (NSInteger)self.rows->size() : 0; }
- (id)tableView:(NSTableView*)t objectValueForTableColumn:(NSTableColumn*)col row:(NSInteger)row {
  return [self rowText:row];
}
- (NSView*)tableView:(NSTableView*)t viewForTableColumn:(NSTableColumn*)col row:(NSInteger)row {
  NSTableCellView* v = [t makeViewWithIdentifier:@"row" owner:self];
  if (!v) {
    v = [[NSTableCellView alloc] initWithFrame:NSMakeRect(0, 0, col.width, 20)];
    v.identifier = @"row";
    NSTextField* f = [NSTextField labelWithString:@""];
    f.frame = NSMakeRect(2, 2, col.width - 4, 17);
    f.autoresizingMask = NSViewWidthSizable;
    f.lineBreakMode = NSLineBreakByTruncatingTail;
    [v addSubview:f];
    v.textField = f;
  }
  v.textField.stringValue = [self rowText:row];
  return v;
}
// Letters jump to a row (a view-based table only does this when told what each row is called).
- (NSString*)tableView:(NSTableView*)t typeSelectStringForTableColumn:(NSTableColumn*)col row:(NSInteger)row {
  return [self rowText:row];
}
@end

namespace {

KeyTable* make_table(NSString* label, id<KeyTableOwner> owner, StringList* data, NSScrollView** scroll_out) {
  KeyTable* t = [[KeyTable alloc] initWithFrame:NSMakeRect(0, 0, 360, 300)];
  NSTableColumn* col = [[NSTableColumn alloc] initWithIdentifier:@"name"];
  col.width = 340;
  col.editable = NO;
  [t addTableColumn:col];
  t.headerView = nil;
  t.rowHeight = 20;
  t.allowsMultipleSelection = NO;
  t.allowsEmptySelection = YES;
  t.dataSource = data;
  t.delegate = data;
  t.owner = owner;
  t.accessibilityLabel = label;
  NSScrollView* s = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, 360, 300)];
  s.documentView = t;
  s.hasVerticalScroller = YES;
  s.borderType = NSBezelBorder;
  *scroll_out = s;
  return t;
}

NSTextField* make_label(NSString* s) {
  NSTextField* l = [NSTextField labelWithString:s];
  l.font = [NSFont boldSystemFontOfSize:NSFont.systemFontSize];
  return l;
}

LauncherWindow* make_window(NSString* title, NSRect frame) {
  LauncherWindow* w = [[LauncherWindow alloc] initWithContentRect:frame
                                                        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable
                                                          backing:NSBackingStoreBuffered
                                                            defer:NO];
  w.title = title;
  w.releasedWhenClosed = NO;
  return w;
}

// Runs a window as a modal one until it closes.
void run_modal(LauncherWindow* w) {
  place(w);
  [NSApp runModalForWindow:w];
  [w orderOut:nil];
}

}  // namespace

// ---- the DLC window and the mod window ----

@interface ListsController : NSObject <KeyTableOwner, NSWindowDelegate>
@end
@implementation ListsController {
  LauncherWindow* _window;
  KeyTable* _active;
  KeyTable* _inactive;
  StringList* _activeData;
  StringList* _inactiveData;
  std::vector<std::string> _activeRows, _inactiveRows;
  BOOL _mods;
}
- (instancetype)initForMods:(BOOL)mods {
  self = [super init];
  _mods = mods;
  _window = make_window(T(mods ? "mods.title" : "dlc.title"), NSMakeRect(0, 0, 760, 380));
  _window.closesOnEscape = YES;
  _window.delegate = self;
  _activeData = [StringList new];
  _activeData.rows = &_activeRows;
  _inactiveData = [StringList new];
  _inactiveData.rows = &_inactiveRows;
  NSString* activeLabel = T(mods ? "mods.active" : "dlc.active");
  NSString* inactiveLabel = T(mods ? "mods.inactive" : "dlc.inactive");
  NSScrollView *as, *is;
  _active = make_table(activeLabel, self, _activeData, &as);
  _inactive = make_table(inactiveLabel, self, _inactiveData, &is);
  NSStackView* left = [NSStackView stackViewWithViews:@[ make_label(activeLabel), as ]];
  NSStackView* right = [NSStackView stackViewWithViews:@[ make_label(inactiveLabel), is ]];
  for (NSStackView* s in @[ left, right ]) {
    s.orientation = NSUserInterfaceLayoutOrientationVertical;
    s.alignment = NSLayoutAttributeLeading;
  }
  NSStackView* both = [NSStackView stackViewWithViews:@[ left, right ]];
  both.orientation = NSUserInterfaceLayoutOrientationHorizontal;
  both.edgeInsets = NSEdgeInsetsMake(16, 16, 16, 16);
  both.distribution = NSStackViewDistributionFillEqually;
  _window.contentView = both;
  _active.nextKeyView = _inactive;
  _inactive.nextKeyView = _active;
  _window.initialFirstResponder = _active;
  [self reload];
  return self;
}
- (Session::List)listOf:(KeyTable*)t {
  if (_mods) return t == _active ? Session::List::ActiveMods : Session::List::InactiveMods;
  return t == _active ? Session::List::ActiveDlc : Session::List::InactiveDlc;
}
- (void)reload {
  _activeRows = g_session.labels([self listOf:_active]);
  _inactiveRows = g_session.labels([self listOf:_inactive]);
  [_active reloadData];
  [_inactive reloadData];
}
- (void)save {
  show_message(g_session.save());
}
- (std::vector<std::string>&)rowsOf:(KeyTable*)t {
  return t == _active ? _activeRows : _inactiveRows;
}
// Enter or Space: the row to the other list. Built so that the row a screen reader's cursor is on never goes away:
// the rows below shift up into it and the list loses its LAST row instead, the selection stays where it is, and the
// mod now on that row is said at once (a screen reader does not read a row whose text changed under it). Taking the
// cursor's own row out sent VoiceOver's cursor, and with it the selection, elsewhere: the next Enter then took the
// wrong mod. Only at the last row does the cursor have to move, up one.
- (void)activateRowOf:(KeyTable*)table {
  const NSInteger row = table.selectedRow;
  if (row < 0) return;
  KeyTable* other = table == _active ? _inactive : _active;
  std::vector<std::string>& mine = [self rowsOf:table];
  std::vector<std::string>& theirs = [self rowsOf:other];
  const NSInteger n = (NSInteger)mine.size();
  const int next = g_session.toggle([self listOf:table], (size_t)row);
  [self save];
  std::vector<std::string> newMine = g_session.labels([self listOf:table]);
  std::vector<std::string> newTheirs = g_session.labels([self listOf:other]);
  size_t at = 0;  // where the row went in the other list: the first place the two differ
  while (at < theirs.size() && at < newTheirs.size() && theirs[at] == newTheirs[at]) at++;
  std::vector<std::string> expectMine = mine;
  if (row < n) expectMine.erase(expectMine.begin() + row);
  std::vector<std::string> expectTheirs = theirs;
  if (newTheirs.size() == theirs.size() + 1) expectTheirs.insert(expectTheirs.begin() + (std::ptrdiff_t)at, newTheirs[at]);
  if (newMine != expectMine || newTheirs != expectTheirs) {  // not the one-row change expected: rebuild both
    mine = newMine;
    theirs = newTheirs;
    [table reloadData];
    [other reloadData];
    [table selectRow:next];
    if (next >= 0) announce(ns(mine[(size_t)next]), true);
    return;
  }
  if (newMine.empty()) {
    mine = newMine;
    [table deselectAll:nil];
    [table removeRowsAtIndexes:[NSIndexSet indexSetWithIndex:0] withAnimation:NSTableViewAnimationEffectNone];
  } else if (row < n - 1) {
    mine = newMine;
    for (NSInteger r = row; r < n - 1; r++)  // the rows already drawn take their new text where they are
      if (NSTableCellView* v = [table viewAtColumn:0 row:r makeIfNecessary:NO]) v.textField.stringValue = ns(mine[(size_t)r]);
    [table removeRowsAtIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)(n - 1)] withAnimation:NSTableViewAnimationEffectNone];
    if (table.selectedRow != row) [table selectRow:row];
    announce(ns(mine[(size_t)row]), true);
  } else {
    [table selectRow:row - 1];
    mine = newMine;
    [table removeRowsAtIndexes:[NSIndexSet indexSetWithIndex:(NSUInteger)row] withAnimation:NSTableViewAnimationEffectNone];
    announce(ns(mine[(size_t)row - 1]), true);
  }
  theirs = newTheirs;
  [other insertRowsAtIndexes:[NSIndexSet indexSetWithIndex:at] withAnimation:NSTableViewAnimationEffectNone];
}
- (void)move:(KeyTable*)table key:(unichar)c command:(BOOL)cmd {
  if (!_mods || table != _active) return;
  const NSInteger row = table.selectedRow, n = table.numberOfRows;
  if (row < 0 || n < 2) return;
  NSInteger to = row;
  if (c == NSUpArrowFunctionKey) to = cmd ? 0 : row - 1;
  else if (c == NSDownArrowFunctionKey) to = cmd ? n - 1 : row + 1;
  else if (c == NSHomeFunctionKey) to = 0;
  else if (c == NSEndFunctionKey) to = n - 1;
  if (to < 0 || to >= n || to == row) return;  // at the edge: silent
  const size_t now = g_session.move_mod((size_t)row, (size_t)to);
  [self save];
  _activeRows = g_session.labels([self listOf:_active]);
  [table moveRowAtIndex:row toIndex:(NSInteger)now];  // the selection goes with the row
  [table selectRow:(NSInteger)now];
  announce(ns(g_session.position_label(now, (size_t)n)));
}
- (void)run {
  run_modal(_window);
}
- (void)windowWillClose:(NSNotification*)n {
  if (NSApp.modalWindow == _window) [NSApp stopModal];
}
@end

// ---- the playsets window ----

@interface PlaysetsController : NSObject <KeyTableOwner, NSWindowDelegate>
@end
@implementation PlaysetsController {
  LauncherWindow* _window;
  KeyTable* _table;
  StringList* _data;
  std::vector<std::string> _rows;
  FocusButton *_new, *_rename, *_delete;
}
- (instancetype)init {
  self = [super init];
  _window = make_window(T("playsets.title"), NSMakeRect(0, 0, 420, 360));
  _window.closesOnEscape = YES;
  _window.delegate = self;
  _data = [StringList new];
  _data.rows = &_rows;
  NSScrollView* s;
  _table = make_table(T("playsets.list"), self, _data, &s);
  _new = [FocusButton buttonWithTitle:T("playsets.new") target:self action:@selector(newPlayset:)];
  _rename = [FocusButton buttonWithTitle:T("playsets.rename") target:self action:@selector(renamePlayset:)];
  _delete = [FocusButton buttonWithTitle:T("playsets.delete") target:self action:@selector(deletePlayset:)];
  NSStackView* buttons = [NSStackView stackViewWithViews:@[ _new, _rename, _delete ]];
  NSStackView* all = [NSStackView stackViewWithViews:@[ make_label(T("playsets.list")), s, buttons ]];
  all.orientation = NSUserInterfaceLayoutOrientationVertical;
  all.alignment = NSLayoutAttributeLeading;
  all.edgeInsets = NSEdgeInsetsMake(16, 16, 16, 16);
  _window.contentView = all;
  _table.nextKeyView = _new;
  _new.nextKeyView = _rename;
  _rename.nextKeyView = _delete;
  _delete.nextKeyView = _table;
  _window.initialFirstResponder = _table;
  [self reloadSelecting:(NSInteger)g_session.playsets().current];
  return self;
}
- (void)reloadSelecting:(NSInteger)row {
  _rows.clear();
  for (const Playset& p : g_session.playsets().list) _rows.push_back(p.name);
  [_table reloadData];
  [_table selectRow:row];
}
- (void)save {
  show_message(g_session.save());
}
- (void)activateRowOf:(KeyTable*)table {
  if (table.selectedRow < 0) return;
  g_session.select_playset((size_t)table.selectedRow);
  [self save];
  [_window performClose:nil];
}
- (void)move:(KeyTable*)table key:(unichar)c command:(BOOL)cmd {
}
- (void)newPlayset:(id)sender {
  std::string name;
  if (!ask_name(T("playsets.new"), g_session.suggested_name(), name)) return;
  if (std::string e = g_session.create_playset(name); !e.empty()) {
    show_message(e);
    return;
  }
  [self save];
  [_window performClose:nil];  // the new playset is the current one: back to the main window to fill it
}
- (void)renamePlayset:(id)sender {
  const NSInteger row = _table.selectedRow;
  if (row < 0) return;
  std::string name;
  if (!ask_name(T("playsets.rename"), g_session.playsets().list[(size_t)row].name, name)) return;
  if (std::string e = g_session.rename_playset((size_t)row, name); !e.empty()) {
    show_message(e);
    return;
  }
  [self save];
  [self reloadSelecting:row];
}
- (void)deletePlayset:(id)sender {
  const NSInteger row = _table.selectedRow;
  if (row < 0) return;
  if (g_session.playsets().list.size() == 1) {
    show_message(text("playsets.only_one"));
    return;
  }
  if (!confirm(ns(text("playsets.confirm_delete", {{"name", g_session.playsets().list[(size_t)row].name}})),
               T("button.delete")))
    return;
  show_message(g_session.delete_playset((size_t)row));
  [self save];
  [self reloadSelecting:(NSInteger)g_session.playsets().current];
  [_window makeFirstResponder:_table];
}
- (void)run {
  run_modal(_window);
}
- (void)windowWillClose:(NSNotification*)n {
  if (NSApp.modalWindow == _window) [NSApp stopModal];
}
@end

// ---- starting the game ----

namespace {

bool process_running(const char* name) {
  const int n = proc_listallpids(nullptr, 0);
  if (n <= 0) return false;
  std::vector<pid_t> pids((size_t)n + 32);
  const int got = proc_listallpids(pids.data(), (int)(pids.size() * sizeof(pid_t)));
  for (int k = 0; k < got; k++) {
    char comm[2 * MAXCOMLEN + 1] = {};
    if (pids[(size_t)k] > 0 && proc_name(pids[(size_t)k], comm, sizeof comm) > 0 && std::strcmp(comm, name) == 0)
      return true;
  }
  return false;
}

std::string home_dir() {
  const char* h = std::getenv("HOME");
  return h ? h : str(NSHomeDirectory());
}

// The mod's loader: CK3ACCESS_DIR, the folder this app is in, or the install folder.
std::string find_loader() {
  std::vector<std::string> dirs;
  if (const char* d = std::getenv("CK3ACCESS_DIR"); d && *d) dirs.push_back(d);
  dirs.push_back(str([[NSBundle.mainBundle.bundlePath stringByDeletingLastPathComponent] copy]));
  dirs.push_back(home_dir() + "/Library/Application Support/CK3Access");
  for (const std::string& d : dirs) {
    const std::string p = d + "/libck3access_loader.dylib";
    if (access(p.c_str(), R_OK) == 0) return p;
  }
  return {};
}

// Starts the game with the loader in it; empty, or why not.
std::string start_game(const Install& in, const std::string& loader) {
  const std::string exe = path_to_utf8(in.exe), dir = path_to_utf8(in.exe.parent_path());
  std::vector<std::string> args{exe};
  for (const std::string& a : in.exe_args) args.push_back(a);
  if (const char* extra = std::getenv("CK3ACCESS_LAUNCHER_GAME_ARGS")) {  // a developer's extra arguments
    std::string cur;
    for (const char* c = extra;; c++) {
      if (*c == ' ' || !*c) {
        if (!cur.empty()) args.push_back(cur);
        cur.clear();
        if (!*c) break;
      } else {
        cur += *c;
      }
    }
  }
  std::vector<std::string> env;
  for (char** e = *_NSGetEnviron(); *e; e++)
    if (std::strncmp(*e, "DYLD_INSERT_LIBRARIES=", 22) != 0) env.emplace_back(*e);
  env.push_back("DYLD_INSERT_LIBRARIES=" + loader);
  if (g_selftest) {
    std::string line = "play:";
    for (const std::string& a : args) line += " " + a;
    test_line(line + " | in " + dir + " | DYLD_INSERT_LIBRARIES=" + loader);
    if (!std::getenv("CK3ACCESS_LAUNCHER_START")) return {};  // set: the self-test really starts the game
  }
  std::vector<char*> argv, envp;
  for (std::string& a : args) argv.push_back(a.data());
  argv.push_back(nullptr);
  for (std::string& e : env) envp.push_back(e.data());
  envp.push_back(nullptr);
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_addopen(&fa, 1, "/dev/null", O_WRONLY, 0);
  posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"  // its replacement only exists from macOS 26
  posix_spawn_file_actions_addchdir_np(&fa, dir.c_str());
#pragma clang diagnostic pop
  posix_spawnattr_t at;
  posix_spawnattr_init(&at);
  posix_spawnattr_setflags(&at, POSIX_SPAWN_SETSID);
  pid_t pid = 0;
  const int rc = posix_spawn(&pid, exe.c_str(), &fa, &at, argv.data(), envp.data());
  posix_spawn_file_actions_destroy(&fa);
  posix_spawnattr_destroy(&at);
  return rc == 0 ? std::string() : std::string(std::strerror(rc));
}

}  // namespace

// ---- the main window ----

@interface MainController : NSObject <NSWindowDelegate>
@property(strong) LauncherWindow* window;
@end
@implementation MainController {
  FocusText* _game;
  FocusButton *_playset, *_dlc, *_mods, *_play;
}
- (instancetype)init {
  self = [super init];
  _window = make_window(T("window.title"), NSMakeRect(0, 0, 440, 250));
  _window.delegate = self;
  _game = [FocusText labelWithString:@""];
  _game.selectable = NO;
  _playset = [FocusButton buttonWithTitle:@"" target:self action:@selector(playsets:)];
  _dlc = [FocusButton buttonWithTitle:@"" target:self action:@selector(dlc:)];
  _mods = [FocusButton buttonWithTitle:@"" target:self action:@selector(mods:)];
  _play = [FocusButton buttonWithTitle:T("main.play") target:self action:@selector(play:)];
  NSStackView* col = [NSStackView stackViewWithViews:@[ _game, _playset, _dlc, _mods, _play ]];
  col.orientation = NSUserInterfaceLayoutOrientationVertical;
  col.alignment = NSLayoutAttributeLeading;
  col.spacing = 10;
  col.edgeInsets = NSEdgeInsetsMake(20, 20, 20, 20);
  _window.contentView = col;
  _window.column = @[ _game, _playset, _dlc, _mods, _play ];
  _game.nextKeyView = _playset;
  _playset.nextKeyView = _dlc;
  _dlc.nextKeyView = _mods;
  _mods.nextKeyView = _play;
  _play.nextKeyView = _game;
  _window.initialFirstResponder = _game;
  [self refresh];
  return self;
}
- (void)refresh {
  _game.stringValue = ns(g_session.game_label());
  _playset.title = ns(g_session.playset_label());
  _dlc.title = ns(g_session.dlc_label());
  _mods.title = ns(g_session.mods_label());
}
- (void)back:(NSView*)to {
  [self refresh];
  if (!g_selftest) [_window makeKeyAndOrderFront:nil];
  [_window makeFirstResponder:to];
}
- (void)playsets:(id)sender {
  [[PlaysetsController new] run];
  [self back:_playset];
}
- (void)dlc:(id)sender {
  [[[ListsController alloc] initForMods:NO] run];
  [self back:_dlc];
}
- (void)mods:(id)sender {
  [[[ListsController alloc] initForMods:YES] run];
  [self back:_mods];
}
- (void)play:(id)sender {
  if (!g_selftest || std::getenv("CK3ACCESS_LAUNCHER_START")) {
    if (process_running("ck3")) return show_message(text("error.game_running"));
    if (!process_running("steam_osx")) return show_message(text("error.no_steam"));
  }
  const std::string loader = find_loader();
  if (loader.empty()) return show_message(text("error.no_mod_files"));
  if (std::string e = g_session.prepare_play(); !e.empty()) return show_message(e);
  if (std::string e = start_game(g_session.install(), loader); !e.empty())
    return show_message(text("error.start", {{"reason", e}}));
  [NSApp terminate:nil];
}
- (void)windowWillClose:(NSNotification*)n {
  [NSApp terminate:nil];
}
@end

// ---- the self-test's driver ----

namespace {

MainController* g_main = nil;

std::string describe_focus() {
  NSWindow* w = NSApp.modalWindow ? NSApp.modalWindow : g_main.window;
  std::string where = g_alert_text && NSApp.modalWindow ? "alert " + str(g_alert_text) : str(w.title);
  NSResponder* r = w.firstResponder;
  if ([r isKindOfClass:[NSTextView class]] && [[(NSTextView*)r delegate] isKindOfClass:[NSTextField class]])
    r = (NSResponder*)[(NSTextView*)r delegate];
  std::string what;
  if ([r isKindOfClass:[KeyTable class]]) {
    KeyTable* t = (KeyTable*)r;
    what = "list " + str(t.accessibilityLabel);
    if (t.numberOfRows == 0) what += " empty";
    else if (t.selectedRow < 0) what += " no selection";
    else
      what += " " + std::to_string(t.selectedRow + 1) + "/" + std::to_string(t.numberOfRows) + ": " +
              str([t.dataSource tableView:t objectValueForTableColumn:t.tableColumns[0] row:t.selectedRow]);
    // Every row drawn must show what the list holds (rows are changed in place, not rebuilt).
    int drawn = 0;
    for (NSInteger r = 0; r < t.numberOfRows; r++) {
      NSTableCellView* v = [t viewAtColumn:0 row:r makeIfNecessary:NO];
      if (!v) continue;
      drawn++;
      NSString* want = [t.dataSource tableView:t objectValueForTableColumn:t.tableColumns[0] row:r];
      if (![v.textField.stringValue isEqualToString:want])
        test_line("ROW SHOWS THE WRONG TEXT: row " + std::to_string(r) + " shows '" + str(v.textField.stringValue) +
                  "', holds '" + str(want) + "'");
    }
    if (t.numberOfRows > 0 && drawn == 0) test_line("NO ROW DRAWN in " + str(t.accessibilityLabel));
  } else if ([r isKindOfClass:[FocusText class]]) {
    what = "text " + str([(NSTextField*)r stringValue]);
  } else if ([r isKindOfClass:[NSTextField class]]) {
    what = "edit " + str([(NSTextField*)r accessibilityLabel]) + " = " + str([(NSTextField*)r stringValue]);
  } else if ([r isKindOfClass:[NSButton class]]) {
    what = "button " + str([(NSButton*)r title]);
  } else {
    what = r ? str(NSStringFromClass([r class])) : "nothing";
  }
  return "[" + where + "] " + what;
}

void send_key(NSWindow* w, NSString* chars, unsigned short code, NSEventModifierFlags flags) {
  // An alert answers Return with its default button (the first) and Escape with the button that has it as its key
  // equivalent, but only in the key window, and the self-test's windows are never key: press that button, as AppKit
  // would.
  if (g_alert && flags == 0 && ([chars isEqualToString:@"\r"] || [chars isEqualToString:@"\033"])) {
    NSButton* b = [chars isEqualToString:@"\r"] ? g_alert.buttons.firstObject : nil;
    for (NSButton* candidate in g_alert.buttons)
      if ([chars isEqualToString:@"\033"] && [candidate.keyEquivalent isEqualToString:chars]) b = candidate;
    if (b) {
      [b performClick:nil];
      // A modal loop told to stop from outside an event only stops at the next event: give it one.
      [NSApp postEvent:[NSEvent otherEventWithType:NSEventTypeApplicationDefined location:NSZeroPoint modifierFlags:0
                                         timestamp:0 windowNumber:0 context:nil subtype:0 data1:0 data2:0]
               atStart:NO];
    }
    return;
  }
  for (NSEventType type : {NSEventTypeKeyDown, NSEventTypeKeyUp}) {
    NSEvent* e = [NSEvent keyEventWithType:type
                                  location:NSZeroPoint
                             modifierFlags:flags
                                 timestamp:NSProcessInfo.processInfo.systemUptime
                              windowNumber:w.windowNumber
                                   context:nil
                                characters:chars
               charactersIgnoringModifiers:chars
                                 isARepeat:NO
                                   keyCode:code];
    [w sendEvent:e];
  }
}

void step(const std::string& s) {
  NSWindow* w = NSApp.modalWindow ? NSApp.modalWindow : g_main.window;
  if (s.rfind("type:", 0) == 0) {
    for (const char c : s.substr(5)) send_key(w, [NSString stringWithFormat:@"%c", c], 0, 0);
    return;
  }
  if (s == "selectall") {  // the name field's text, so typing replaces it
    NSResponder* r = w.firstResponder;
    if ([r isKindOfClass:[NSTextView class]]) [(NSTextView*)r selectAll:nil];
    return;
  }
  NSEventModifierFlags flags = 0;
  std::string k = s;
  for (std::string prefix : {"shift+", "cmd+"}) {
    if (k.rfind(prefix, 0) == 0) {
      flags |= prefix == "shift+" ? NSEventModifierFlagShift : NSEventModifierFlagCommand;
      k = k.substr(prefix.size());
    }
  }
  struct Key {
    const char* name;
    unichar c;
    unsigned short code;
  };
  static const Key keys[] = {{"up", NSUpArrowFunctionKey, 126},  {"down", NSDownArrowFunctionKey, 125},
                             {"home", NSHomeFunctionKey, 115},   {"end", NSEndFunctionKey, 119},
                             {"enter", '\r', 36},                {"space", ' ', 49},
                             {"escape", 27, 53},                 {"tab", '\t', 48}};
  for (const Key& key : keys) {
    if (k != key.name) continue;
    unichar c = key.c;
    if (k == "tab" && (flags & NSEventModifierFlagShift)) c = 25;  // back-tab, as the system sends it
    if (c >= 0xF700) flags |= NSEventModifierFlagFunction | NSEventModifierFlagNumericPad;
    send_key(w, [NSString stringWithCharacters:&c length:1], key.code, flags);
    return;
  }
  test_line("UNKNOWN STEP " + s);
}

}  // namespace

@interface SelfTest : NSObject
- (void)setSteps:(const std::vector<std::string>&)steps;
@end
@implementation SelfTest {
  std::vector<std::string> _steps;
  size_t _next;
}
- (void)setSteps:(const std::vector<std::string>&)steps {
  _steps = steps;
  _next = 0;
}
- (void)tick:(NSTimer*)timer {
  test_line(describe_focus());
  if (_next >= _steps.size()) {
    test_line("done");
    [timer invalidate];
    std::exit(0);
  }
  test_line("> " + _steps[_next]);
  // Not from inside this timer's own callback: a step that opens a window does not return until the window closes,
  // and a timer does not fire again while its callback is running.
  [self performSelector:@selector(doStep) withObject:nil afterDelay:0 inModes:@[ NSRunLoopCommonModes ]];
}
- (void)doStep {
  step(_steps[_next++]);
}
@end

// ---- the application ----


@interface AppDelegate : NSObject <NSApplicationDelegate>
@end
@implementation AppDelegate
- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)app { return YES; }
@end

namespace {

void build_menu() {
  NSMenu* bar = [NSMenu new];
  NSMenuItem* appItem = [NSMenuItem new];
  [bar addItem:appItem];
  NSMenu* appMenu = [NSMenu new];
  [appMenu addItemWithTitle:T("menu.quit") action:@selector(terminate:) keyEquivalent:@"q"];
  appItem.submenu = appMenu;

  NSMenuItem* editItem = [NSMenuItem new];
  [bar addItem:editItem];
  NSMenu* edit = [[NSMenu alloc] initWithTitle:T("menu.edit")];
  [edit addItemWithTitle:T("menu.undo") action:@selector(undo:) keyEquivalent:@"z"];
  [edit addItemWithTitle:T("menu.redo") action:@selector(redo:) keyEquivalent:@"Z"];
  [edit addItem:[NSMenuItem separatorItem]];
  [edit addItemWithTitle:T("menu.cut") action:@selector(cut:) keyEquivalent:@"x"];
  [edit addItemWithTitle:T("menu.copy") action:@selector(copy:) keyEquivalent:@"c"];
  [edit addItemWithTitle:T("menu.paste") action:@selector(paste:) keyEquivalent:@"v"];
  [edit addItemWithTitle:T("menu.select_all") action:@selector(selectAll:) keyEquivalent:@"a"];
  editItem.submenu = edit;

  NSMenuItem* windowItem = [NSMenuItem new];
  [bar addItem:windowItem];
  NSMenu* window = [[NSMenu alloc] initWithTitle:T("menu.window")];
  [window addItemWithTitle:T("menu.close") action:@selector(performClose:) keyEquivalent:@"w"];
  windowItem.submenu = window;
  NSApp.mainMenu = bar;
}

fs::path locale_root() {
  if (const char* d = std::getenv("CK3ACCESS_LOCALE_DIR"); d && *d) return path_from_utf8(d);
  return path_from_utf8(str([NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"locale"]));
}

fs::path env_path(const char* name) {
  const char* v = std::getenv(name);
  return v && *v ? path_from_utf8(v) : fs::path();
}

}  // namespace

int main(int argc, char** argv) {
  @autoreleasepool {
    std::vector<std::string> steps;
    for (int i = 1; i < argc; i++) {
      if (std::string(argv[i]) == "--selftest") {
        g_selftest = true;
        if (i + 1 < argc) {
          std::string all = argv[++i], cur;
          for (const char c : all + ",") {
            if (c == ',') {
              if (!cur.empty()) steps.push_back(cur);
              cur.clear();
            } else {
              cur += c;
            }
          }
        }
      }
    }
    [NSApplication sharedApplication];
    NSApp.activationPolicy = g_selftest ? NSApplicationActivationPolicyAccessory : NSApplicationActivationPolicyRegular;
    AppDelegate* delegate = [AppDelegate new];
    NSApp.delegate = delegate;

    ck3::loc::current().set_root(locale_root());
    const fs::path home = path_from_utf8(home_dir()), documents = home / "Documents";
    Install guess;
    guess.user_dir = documents / "Paradox Interactive" / "Crusader Kings III";
    follow_game_language(guess);  // so that even "the game was not found" is in the player's language
    build_menu();

    Install install;
    const Overrides o{env_path("CK3ACCESS_LAUNCHER_GAME_DIR"), env_path("CK3ACCESS_LAUNCHER_USER_DIR"),
                      env_path("CK3ACCESS_LAUNCHER_WORKSHOP_DIR")};
    const std::string problem =
        discover(install, {home / "Library" / "Application Support" / "Steam"}, home, documents, o);
    if (!problem.empty()) {
      test_line("alert: " + problem);
      if (!g_selftest) {
        [NSApp activateIgnoringOtherApps:YES];
        show_message(problem);
      }
      return 1;
    }
    follow_game_language(install);
    g_session.load(install);

    g_main = [MainController new];
    place(g_main.window);
    if (g_selftest) {
      [g_main.window orderBack:nil];
      [g_main.window makeFirstResponder:g_main.window.initialFirstResponder];
      SelfTest* t = [SelfTest new];
      [t setSteps:steps];
      NSTimer* timer = [NSTimer timerWithTimeInterval:0.05 target:t selector:@selector(tick:) userInfo:nil repeats:YES];
      [NSRunLoop.mainRunLoop addTimer:timer forMode:NSRunLoopCommonModes];
      if (!g_session.notice.empty()) test_line("alert: " + g_session.notice);
    } else {
      [g_main.window makeKeyAndOrderFront:nil];
      [NSApp activateIgnoringOtherApps:YES];
      if (!g_session.notice.empty())
        dispatch_async(dispatch_get_main_queue(), ^{
          show_message(g_session.notice);
        });
    }
    [NSApp run];
  }
  return 0;
}
