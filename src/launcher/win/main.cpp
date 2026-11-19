// CK3 Access, the launcher (Windows): pick a playset, its DLC and mods, and start the game with the mod in it.
// Every window is a real Win32 dialog built from an in-memory template, with the system's own controls (edit, button,
// list box), so NVDA and the other screen readers read them as they read any dialog, a message's text included.
// Everything the windows show comes from launcher::Session; the keys are the Mac app's (src/launcher/mac/main.mm).
//
// The game is started suspended, the mod's loader is loaded into it with a thread of its own, and it is let go (as
// ck3access_launch.exe does for a developer): the game's folder is not touched. A stand-in winmm.dll beside ck3.exe,
// if one is installed too, is harmless: one loader runs.
//
// --selftest STEPS: driven by key messages posted to its own windows (never the desktop's input), what each step
// leaves focused printed to a file (CK3ACCESS_LAUNCHER_TRANSCRIPT) for tools/launcher_selftest.py. The game is not
// started unless CK3ACCESS_LAUNCHER_START is set; what would be started is printed.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <commctrl.h>
#include <initguid.h>
#include <knownfolders.h>
#include <oleacc.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>

#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "core/loc.h"
#include "launcher/session.h"

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "oleacc.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")

using namespace ck3::launcher;

namespace {

Session g_session;
bool g_selftest = false;
FILE* g_transcript = nullptr;

std::wstring wide(const std::string& s) {
  if (s.empty()) return {};
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w((size_t)n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}
std::string utf8(const std::wstring& w) {
  if (w.empty()) return {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s((size_t)n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}
std::wstring T(const char* key) { return wide(text(key)); }
// A button's text with every "&" doubled: Windows would take one as the mark of a keyboard shortcut ("R&B").
std::wstring no_prefix(const std::wstring& s) {
  std::wstring out;
  for (wchar_t c : s) {
    out += c;
    if (c == L'&') out += L'&';
  }
  return out;
}

void test_line(const std::string& line) {
  if (!g_transcript) return;
  std::fprintf(g_transcript, "%s\n", line.c_str());
  std::fflush(g_transcript);
}

std::wstring window_text(HWND h) {
  const int n = GetWindowTextLengthW(h);
  std::wstring s((size_t)n + 1, L'\0');
  GetWindowTextW(h, s.data(), n + 1);
  s.resize((size_t)n);
  return s;
}

// ---- dialog templates in memory ----

enum : WORD { kButton = 0x0080, kEdit = 0x0081, kStatic = 0x0082, kListBox = 0x0083 };

class Template {
 public:
  Template(const std::wstring& title, short cx, short cy, DWORD ex_style = 0) {
    dword(DS_SETFONT | DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU);
    dword(ex_style);
    count_at_ = buf_.size();
    buf_.insert(buf_.end(), {0, 0, 0, (WORD)cx, (WORD)cy, 0, 0});  // items, x, y, cx, cy, no menu, default class
    str(title);
    buf_.push_back(9);
    str(L"Segoe UI");
  }
  void item(WORD cls, WORD id, DWORD style, short x, short y, short cx, short cy, const std::wstring& text = L"") {
    while (buf_.size() % 2) buf_.push_back(0);  // each item starts on a DWORD
    dword(style | WS_CHILD | WS_VISIBLE);
    dword(0);
    buf_.insert(buf_.end(), {(WORD)x, (WORD)y, (WORD)cx, (WORD)cy, id, 0xFFFF, cls});
    str(text);
    buf_.push_back(0);  // no creation data
    buf_[count_at_]++;
  }
  const DLGTEMPLATE* get() const { return reinterpret_cast<const DLGTEMPLATE*>(buf_.data()); }

 private:
  void dword(DWORD d) {
    buf_.push_back(LOWORD(d));
    buf_.push_back(HIWORD(d));
  }
  void str(const std::wstring& s) {
    buf_.insert(buf_.end(), s.begin(), s.end());
    buf_.push_back(0);
  }
  std::vector<WORD> buf_;
  size_t count_at_ = 0;
};

// The accessible name of a control (what a screen reader says for it), set outright.
std::map<HWND, std::wstring> g_names;
void name_control(HWND h, const std::wstring& name) {
  g_names[h] = name;
  IAccPropServices* svc = nullptr;
  if (SUCCEEDED(CoCreateInstance(CLSID_AccPropServices, nullptr, CLSCTX_INPROC_SERVER, IID_IAccPropServices,
                                 reinterpret_cast<void**>(&svc))) && svc) {
    svc->SetHwndPropStr(h, (DWORD)OBJID_CLIENT, CHILDID_SELF, PROPID_ACC_NAME, name.c_str());
    svc->Release();
  }
}

void off_screen_in_selftest(HWND dlg) {
  if (g_selftest) SetWindowPos(dlg, nullptr, -32000, -32000, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

bool shift_down() { return (GetKeyState(VK_SHIFT) & 0x8000) != 0; }
bool ctrl_down() { return (GetKeyState(VK_CONTROL) & 0x8000) != 0; }
bool alt_down() { return (GetKeyState(VK_MENU) & 0x8000) != 0; }

// ---- small dialogs: a message, a question, a name ----

std::wstring g_alert_text;  // what the message on screen says, for the self-test's reading

struct MessageArgs {
  std::wstring text, yes;  // yes empty: a message with OK only
  bool answer = false;
};

INT_PTR CALLBACK message_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_INITDIALOG: {
      SetWindowLongPtrW(dlg, DWLP_USER, lp);
      off_screen_in_selftest(dlg);
      SetFocus(GetDlgItem(dlg, IDOK));
      return FALSE;
    }
    case WM_COMMAND:
      if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) {
        reinterpret_cast<MessageArgs*>(GetWindowLongPtrW(dlg, DWLP_USER))->answer = LOWORD(wp) == IDOK;
        EndDialog(dlg, LOWORD(wp));
        return TRUE;
      }
      break;
    case WM_CLOSE:
      EndDialog(dlg, IDCANCEL);
      return TRUE;
  }
  return FALSE;
}

bool message_box(HWND owner, const std::wstring& message, const std::wstring& yes) {
  MessageArgs args{message, yes};
  Template t(T("window.title"), 240, 74);
  t.item(kStatic, 100, SS_LEFT | SS_NOPREFIX, 8, 8, 224, 36, message);
  if (yes.empty()) {
    t.item(kButton, IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP, 182, 52, 50, 14, no_prefix(T("button.ok")));
  } else {
    t.item(kButton, IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP, 128, 52, 50, 14, no_prefix(yes));
    t.item(kButton, IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 182, 52, 50, 14, no_prefix(T("button.cancel")));
  }
  const std::wstring before = g_alert_text;
  g_alert_text = message;
  DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.get(), owner, message_proc, reinterpret_cast<LPARAM>(&args));
  g_alert_text = before;
  return args.answer;
}

void show_message(HWND owner, const std::string& message) {
  if (message.empty()) return;
  test_line("alert: " + message);
  message_box(owner, wide(message), L"");
}

struct NameArgs {
  std::wstring title, value;
  bool ok = false;
};

INT_PTR CALLBACK name_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_INITDIALOG: {
      SetWindowLongPtrW(dlg, DWLP_USER, lp);
      auto* a = reinterpret_cast<NameArgs*>(lp);
      HWND edit = GetDlgItem(dlg, 101);
      SetWindowTextW(edit, a->value.c_str());
      name_control(edit, T("playsets.name"));
      off_screen_in_selftest(dlg);
      SetFocus(edit);
      SendMessageW(edit, EM_SETSEL, 0, -1);
      return FALSE;
    }
    case WM_COMMAND:
      if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) {
        auto* a = reinterpret_cast<NameArgs*>(GetWindowLongPtrW(dlg, DWLP_USER));
        a->ok = LOWORD(wp) == IDOK;
        a->value = window_text(GetDlgItem(dlg, 101));
        EndDialog(dlg, LOWORD(wp));
        return TRUE;
      }
      break;
    case WM_CLOSE:
      EndDialog(dlg, IDCANCEL);
      return TRUE;
  }
  return FALSE;
}

bool ask_name(HWND owner, const std::wstring& title, const std::string& initial, std::string& out) {
  NameArgs args{title, wide(initial)};
  Template t(title, 220, 62);
  t.item(kStatic, 100, SS_LEFT | SS_NOPREFIX, 8, 8, 204, 9, T("playsets.name"));
  t.item(kEdit, 101, ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 8, 19, 204, 13);
  t.item(kButton, IDOK, BS_DEFPUSHBUTTON | WS_TABSTOP, 108, 40, 50, 14, no_prefix(T("button.ok")));
  t.item(kButton, IDCANCEL, BS_PUSHBUTTON | WS_TABSTOP, 162, 40, 50, 14, no_prefix(T("button.cancel")));
  const std::wstring before = g_alert_text;
  g_alert_text = title;
  DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.get(), owner, name_proc, reinterpret_cast<LPARAM>(&args));
  g_alert_text = before;
  out = utf8(args.value);
  return args.ok;
}

// ---- controls that answer the launcher's keys ----

// The main window's column: Up and Down, Home and End move along it; Return presses a button.
std::vector<HWND> g_column;

bool is_button(HWND h) {
  wchar_t cls[16] = {};
  GetClassNameW(h, cls, 16);
  return _wcsicmp(cls, L"Button") == 0;
}

LRESULT CALLBACK column_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
  if (msg == WM_GETDLGCODE && lp) {
    const MSG* m = reinterpret_cast<const MSG*>(lp);
    if (m->message == WM_KEYDOWN && (m->wParam == VK_UP || m->wParam == VK_DOWN || m->wParam == VK_HOME ||
                                     m->wParam == VK_END || (m->wParam == VK_RETURN && is_button(h))))
      return DLGC_WANTMESSAGE | DefSubclassProc(h, msg, wp, lp);
    if (m->message == WM_CHAR && m->wParam == L'\r' && is_button(h)) return DLGC_WANTMESSAGE;
  }
  if (msg == WM_KEYDOWN && wp == VK_RETURN && is_button(h) && !shift_down() && !ctrl_down() && !alt_down()) {
    SendMessageW(h, BM_CLICK, 0, 0);  // Return presses the focused button, whichever is the dialog's default
    return 0;
  }
  if (msg == WM_CHAR && wp == L'\r' && is_button(h)) return 0;
  if (msg == WM_KEYDOWN && !shift_down() && !ctrl_down() && !alt_down() &&
      (wp == VK_UP || wp == VK_DOWN || wp == VK_HOME || wp == VK_END)) {
    size_t at = 0;
    while (at < g_column.size() && g_column[at] != h) at++;
    if (at < g_column.size()) {
      size_t to = at;
      if (wp == VK_UP && at > 0) to = at - 1;
      if (wp == VK_DOWN && at + 1 < g_column.size()) to = at + 1;
      if (wp == VK_HOME) to = 0;
      if (wp == VK_END) to = g_column.size() - 1;
      if (to != at) SendMessageW(GetParent(h), WM_NEXTDLGCTL, (WPARAM)g_column[to], TRUE);  // the edge is silent
    }
    return 0;
  }
  return DefSubclassProc(h, msg, wp, lp);
}

// A list box whose Return and Space, and Shift with the arrows, go to its dialog as WM_APP messages.
enum : UINT { kActivateRow = WM_APP + 1, kMoveRow = WM_APP + 2 };

LRESULT CALLBACK list_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR) {
  if (msg == WM_GETDLGCODE && lp) {
    const MSG* m = reinterpret_cast<const MSG*>(lp);
    if (m->message == WM_KEYDOWN && m->wParam == VK_RETURN) return DLGC_WANTMESSAGE | DefSubclassProc(h, msg, wp, lp);
    if (m->message == WM_CHAR && (m->wParam == L'\r' || m->wParam == L' ')) return DLGC_WANTMESSAGE;
  }
  if (msg == WM_KEYDOWN) {
    const bool shift = shift_down(), ctrl = ctrl_down(), alt = alt_down();
    if ((wp == VK_RETURN || wp == VK_SPACE) && !shift && !ctrl && !alt) {
      SendMessageW(GetParent(h), kActivateRow, (WPARAM)h, 0);
      return 0;
    }
    if (shift && !ctrl && !alt && (wp == VK_UP || wp == VK_DOWN || wp == VK_HOME || wp == VK_END)) {
      SendMessageW(GetParent(h), kMoveRow, (WPARAM)h, (LPARAM)wp);
      return 0;
    }
  }
  if (msg == WM_CHAR && (wp == L'\r' || wp == L' ')) return 0;  // already handled; a space would be a search
  if (msg == WM_SETFOCUS) {  // a list entered with nothing selected lands on its first row (the Mac app does too)
    const LRESULT r = DefSubclassProc(h, msg, wp, lp);
    if (SendMessageW(h, LB_GETCURSEL, 0, 0) < 0 && SendMessageW(h, LB_GETCOUNT, 0, 0) > 0) SendMessageW(h, LB_SETCURSEL, 0, 0);
    return r;
  }
  return DefSubclassProc(h, msg, wp, lp);
}

void fill_list(HWND list, const std::vector<std::string>& rows, int select) {
  SendMessageW(list, WM_SETREDRAW, FALSE, 0);
  SendMessageW(list, LB_RESETCONTENT, 0, 0);
  for (const std::string& r : rows) SendMessageW(list, LB_ADDSTRING, 0, (LPARAM)wide(r).c_str());
  SendMessageW(list, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(list, nullptr, TRUE);
  SendMessageW(list, LB_SETCURSEL, select >= 0 && select < (int)rows.size() ? select : -1, 0);
}

// ---- the DLC window and the mod window ----

struct Lists {
  bool mods;
  HWND active = nullptr, inactive = nullptr;
  Session::List list_of(HWND h) const {
    if (mods) return h == active ? Session::List::ActiveMods : Session::List::InactiveMods;
    return h == active ? Session::List::ActiveDlc : Session::List::InactiveDlc;
  }
  void reload(HWND keep_in, int select) {
    for (HWND h : {active, inactive}) {
      const int sel = h == keep_in ? select : (int)SendMessageW(h, LB_GETCURSEL, 0, 0);
      fill_list(h, g_session.labels(list_of(h)), sel);
    }
  }
};

INT_PTR CALLBACK lists_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
  Lists* L = reinterpret_cast<Lists*>(GetWindowLongPtrW(dlg, DWLP_USER));
  switch (msg) {
    case WM_INITDIALOG: {
      SetWindowLongPtrW(dlg, DWLP_USER, lp);
      L = reinterpret_cast<Lists*>(lp);
      L->active = GetDlgItem(dlg, 101);
      L->inactive = GetDlgItem(dlg, 103);
      name_control(L->active, T(L->mods ? "mods.active" : "dlc.active"));
      name_control(L->inactive, T(L->mods ? "mods.inactive" : "dlc.inactive"));
      for (HWND h : {L->active, L->inactive}) SetWindowSubclass(h, list_proc, 1, 0);
      fill_list(L->active, g_session.labels(L->list_of(L->active)), 0);
      fill_list(L->inactive, g_session.labels(L->list_of(L->inactive)), -1);
      off_screen_in_selftest(dlg);
      SetFocus(L->active);
      return FALSE;
    }
    case kActivateRow: {
      HWND list = (HWND)wp;
      const int row = (int)SendMessageW(list, LB_GETCURSEL, 0, 0);
      if (row < 0) return TRUE;
      HWND other = list == L->active ? L->inactive : L->active;
      const int count = (int)SendMessageW(list, LB_GETCOUNT, 0, 0);
      const std::vector<std::string> before = g_session.labels(L->list_of(other));
      const int next = g_session.toggle(L->list_of(list), (size_t)row);
      show_message(dlg, g_session.save());
      const std::vector<std::string> mine = g_session.labels(L->list_of(list)), theirs = g_session.labels(L->list_of(other));
      if ((int)mine.size() != count - 1 || theirs.size() != before.size() + 1) {  // not the one-row change expected
        L->reload(list, next);
        return TRUE;
      }
      // The row out first, then the cursor set: a screen reader is told "item N is selected" and looks item N up
      // later, so every row must already be in its final place (moving the cursor first and deleting after made NVDA
      // read the row one below the cursor). Cleared in between, so the cursor's landing is always a change.
      SendMessageW(list, LB_SETCURSEL, (WPARAM)-1, 0);
      SendMessageW(list, LB_DELETESTRING, row, 0);
      SendMessageW(list, LB_SETCURSEL, next >= 0 ? next : (WPARAM)-1, 0);
      size_t at = 0;
      while (at < before.size() && before[at] == theirs[at]) at++;
      const int keep = (int)SendMessageW(other, LB_GETCURSEL, 0, 0);
      SendMessageW(other, LB_INSERTSTRING, at, (LPARAM)wide(theirs[at]).c_str());
      if (keep >= 0 && (int)SendMessageW(other, LB_GETCURSEL, 0, 0) != (keep >= (int)at ? keep + 1 : keep))
        SendMessageW(other, LB_SETCURSEL, keep >= (int)at ? keep + 1 : keep, 0);  // the same row as before
      return TRUE;
    }
    case kMoveRow: {
      HWND list = (HWND)wp;
      if (!L->mods || list != L->active) return TRUE;
      const int row = (int)SendMessageW(list, LB_GETCURSEL, 0, 0), n = (int)SendMessageW(list, LB_GETCOUNT, 0, 0);
      if (row < 0 || n < 2) return TRUE;
      int to = row;
      if (lp == VK_UP) to = row - 1;
      if (lp == VK_DOWN) to = row + 1;
      if (lp == VK_HOME) to = 0;
      if (lp == VK_END) to = n - 1;
      if (to < 0 || to >= n || to == row) return TRUE;  // at the edge: silent
      const size_t now = g_session.move_mod((size_t)row, (size_t)to);
      show_message(dlg, g_session.save());
      L->reload(list, (int)now);  // the list box's own selection event gives the new place ("3 of 7")
      return TRUE;
    }
    case WM_COMMAND:
      if (LOWORD(wp) == IDCANCEL) {
        EndDialog(dlg, IDCANCEL);
        return TRUE;
      }
      break;
    case WM_CLOSE:
      EndDialog(dlg, IDCANCEL);
      return TRUE;
  }
  return FALSE;
}

void run_lists(HWND owner, bool mods) {
  Lists L{mods};
  Template t(T(mods ? "mods.title" : "dlc.title"), 330, 186);
  t.item(kStatic, 100, SS_LEFT | SS_NOPREFIX, 7, 7, 155, 9, T(mods ? "mods.active" : "dlc.active"));
  t.item(kListBox, 101, LBS_NOTIFY | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_BORDER | WS_TABSTOP, 7,
         18, 155, 160);
  t.item(kStatic, 102, SS_LEFT | SS_NOPREFIX, 168, 7, 155, 9, T(mods ? "mods.inactive" : "dlc.inactive"));
  t.item(kListBox, 103, LBS_NOTIFY | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_BORDER | WS_TABSTOP, 168,
         18, 155, 160);
  DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.get(), owner, lists_proc, reinterpret_cast<LPARAM>(&L));
}

// ---- the playsets window ----

void reload_playsets(HWND list, int select) {
  std::vector<std::string> rows;
  for (const Playset& p : g_session.playsets().list) rows.push_back(p.name);
  fill_list(list, rows, select);
}

INT_PTR CALLBACK playsets_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
  HWND list = GetDlgItem(dlg, 101);
  switch (msg) {
    case WM_INITDIALOG:
      name_control(list, T("playsets.list"));
      SetWindowSubclass(list, list_proc, 1, 0);
      reload_playsets(list, (int)g_session.playsets().current);
      off_screen_in_selftest(dlg);
      SetFocus(list);
      return FALSE;
    case kActivateRow: {
      const int row = (int)SendMessageW(list, LB_GETCURSEL, 0, 0);
      if (row < 0) return TRUE;
      g_session.select_playset((size_t)row);
      show_message(dlg, g_session.save());
      EndDialog(dlg, IDOK);
      return TRUE;
    }
    case kMoveRow:
      return TRUE;
    case WM_COMMAND: {
      const int row = (int)SendMessageW(list, LB_GETCURSEL, 0, 0);
      switch (LOWORD(wp)) {
        case IDCANCEL:
          EndDialog(dlg, IDCANCEL);
          return TRUE;
        case 102: {  // new
          std::string name;
          if (!ask_name(dlg, T("playsets.new"), g_session.suggested_name(), name)) return TRUE;
          if (std::string e = g_session.create_playset(name); !e.empty()) {
            show_message(dlg, e);
            return TRUE;
          }
          show_message(dlg, g_session.save());
          EndDialog(dlg, IDOK);  // the new playset is the current one: back to the main window to fill it
          return TRUE;
        }
        case 103: {  // rename
          if (row < 0) return TRUE;
          std::string name;
          if (!ask_name(dlg, T("playsets.rename"), g_session.playsets().list[(size_t)row].name, name)) return TRUE;
          if (std::string e = g_session.rename_playset((size_t)row, name); !e.empty()) {
            show_message(dlg, e);
            return TRUE;
          }
          show_message(dlg, g_session.save());
          reload_playsets(list, row);
          return TRUE;
        }
        case 104: {  // delete
          if (row < 0) return TRUE;
          if (g_session.playsets().list.size() == 1) {
            show_message(dlg, text("playsets.only_one"));
            return TRUE;
          }
          const std::wstring q = wide(text("playsets.confirm_delete", {{"name", g_session.playsets().list[(size_t)row].name}}));
          if (!message_box(dlg, q, T("button.delete"))) return TRUE;
          show_message(dlg, g_session.delete_playset((size_t)row));
          show_message(dlg, g_session.save());
          reload_playsets(list, (int)g_session.playsets().current);
          SendMessageW(dlg, WM_NEXTDLGCTL, (WPARAM)list, TRUE);
          return TRUE;
        }
      }
      break;
    }
    case WM_CLOSE:
      EndDialog(dlg, IDCANCEL);
      return TRUE;
  }
  return FALSE;
}

void run_playsets(HWND owner) {
  Template t(T("playsets.title"), 240, 160);
  t.item(kStatic, 100, SS_LEFT | SS_NOPREFIX, 7, 7, 226, 9, T("playsets.list"));
  t.item(kListBox, 101, LBS_NOTIFY | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT | WS_VSCROLL | WS_BORDER | WS_TABSTOP, 7,
         18, 226, 112);
  t.item(kButton, 102, BS_PUSHBUTTON | WS_TABSTOP, 7, 138, 72, 14, no_prefix(T("playsets.new")));
  t.item(kButton, 103, BS_PUSHBUTTON | WS_TABSTOP, 84, 138, 72, 14, no_prefix(T("playsets.rename")));
  t.item(kButton, 104, BS_PUSHBUTTON | WS_TABSTOP, 161, 138, 72, 14, no_prefix(T("playsets.delete")));
  DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.get(), owner, playsets_proc, 0);
}

// ---- starting the game ----

bool process_running(const wchar_t* exe) {
  HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  if (snap == INVALID_HANDLE_VALUE) return false;
  PROCESSENTRY32W e{};
  e.dwSize = sizeof e;
  bool found = false;
  for (BOOL ok = Process32FirstW(snap, &e); ok && !found; ok = Process32NextW(snap, &e))
    found = _wcsicmp(e.szExeFile, exe) == 0;
  CloseHandle(snap);
  return found;
}

std::wstring env(const wchar_t* name) {
  wchar_t buf[32768];
  const DWORD n = GetEnvironmentVariableW(name, buf, 32768);
  return n && n < 32768 ? std::wstring(buf, n) : std::wstring();
}

fs::path exe_dir() {
  wchar_t buf[32768];
  const DWORD n = GetModuleFileNameW(nullptr, buf, 32768);
  return fs::path(std::wstring(buf, n)).parent_path();
}

// The mod's loader: CK3ACCESS_DIR, or the folder this program is in.
fs::path find_loader() {
  std::vector<fs::path> dirs;
  if (std::wstring d = env(L"CK3ACCESS_DIR"); !d.empty()) dirs.emplace_back(d);
  dirs.push_back(exe_dir());
  std::error_code ec;
  for (const fs::path& d : dirs)
    if (fs::is_regular_file(d / L"ck3access_loader.dll", ec)) return d / L"ck3access_loader.dll";
  return {};
}

std::string last_error_text(DWORD code) {
  wchar_t* msg = nullptr;
  FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                 code, 0, reinterpret_cast<wchar_t*>(&msg), 0, nullptr);
  std::wstring s = msg ? msg : L"";
  if (msg) LocalFree(msg);
  while (!s.empty() && (s.back() == L'\n' || s.back() == L'\r' || s.back() == L' ')) s.pop_back();
  return utf8(s) + " (" + std::to_string(code) + ")";
}

// Starts the game suspended, loads the loader into it, lets it go. Empty, or why not.
std::string start_game(const Install& in, const fs::path& loader) {
  const std::wstring exe = in.exe.wstring(), dir = in.exe.parent_path().wstring(), dll = loader.wstring();
  std::wstring command = L"\"" + exe + L"\"";
  for (const std::string& a : in.exe_args) command += L" " + wide(a);
  // A developer's extra arguments (the VM needs -dx11: its user folder is the Mac's, whose settings say Vulkan).
  if (std::wstring extra = env(L"CK3ACCESS_LAUNCHER_GAME_ARGS"); !extra.empty()) command += L" " + extra;
  if (g_selftest) {
    test_line("play: " + utf8(command) + " | in " + utf8(dir) + " | loader " + utf8(dll));
    if (env(L"CK3ACCESS_LAUNCHER_START").empty()) return {};
  }
  STARTUPINFOW si{};
  si.cb = sizeof si;
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_SUSPENDED, nullptr, dir.c_str(), &si,
                      &pi))
    return last_error_text(GetLastError());
  // kernel32 is at the same address in every process of one architecture, so LoadLibraryW's address here is its
  // address there.
  std::string why;  // empty: loaded
  const size_t bytes = (dll.size() + 1) * sizeof(wchar_t);
  void* remote = VirtualAllocEx(pi.hProcess, nullptr, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
  if (!remote) why = "VirtualAllocEx: " + last_error_text(GetLastError());
  else if (!WriteProcessMemory(pi.hProcess, remote, dll.c_str(), bytes, nullptr))
    why = "WriteProcessMemory: " + last_error_text(GetLastError());
  if (why.empty()) {
    auto load = reinterpret_cast<LPTHREAD_START_ROUTINE>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "LoadLibraryW"));
    HANDLE thread = CreateRemoteThread(pi.hProcess, nullptr, 0, load, remote, 0, nullptr);
    if (!thread) {
      why = "CreateRemoteThread: " + last_error_text(GetLastError());
    } else {
      // The thread's exit code is the low half of the module's address: zero means LoadLibraryW failed in the game.
      DWORD loaded = 0;
      if (WaitForSingleObject(thread, 30000) != WAIT_OBJECT_0) why = "the loader took more than 30 seconds to load";
      else if (!GetExitCodeThread(thread, &loaded) || loaded == 0) why = "LoadLibraryW failed in the game: " + utf8(dll);
      CloseHandle(thread);
    }
  }
  if (!why.empty()) {
    TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return why;
  }
  ResumeThread(pi.hThread);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return {};
}

// ---- the main window ----

enum : WORD { kGame = 101, kPlayset = 102, kDlc = 103, kMods = 104, kPlay = 105 };

void refresh_main(HWND dlg) {
  SetWindowTextW(GetDlgItem(dlg, kGame), wide(g_session.game_label()).c_str());
  SetWindowTextW(GetDlgItem(dlg, kPlayset), no_prefix(wide(g_session.playset_label())).c_str());
  SetWindowTextW(GetDlgItem(dlg, kDlc), no_prefix(wide(g_session.dlc_label())).c_str());
  SetWindowTextW(GetDlgItem(dlg, kMods), no_prefix(wide(g_session.mods_label())).c_str());
}

void back_to(HWND dlg, WORD id) {
  refresh_main(dlg);
  SendMessageW(dlg, WM_NEXTDLGCTL, (WPARAM)GetDlgItem(dlg, id), TRUE);
}

void play(HWND dlg) {
  if (g_selftest == false || !env(L"CK3ACCESS_LAUNCHER_START").empty()) {
    if (process_running(L"ck3.exe")) return show_message(dlg, text("error.game_running"));
    if (!process_running(L"steam.exe")) return show_message(dlg, text("error.no_steam"));
  }
  const fs::path loader = find_loader();
  if (loader.empty()) return show_message(dlg, text("error.no_mod_files"));
  if (std::string e = g_session.prepare_play(); !e.empty()) return show_message(dlg, e);
  if (std::string e = start_game(g_session.install(), loader); !e.empty())
    return show_message(dlg, text("error.start", {{"reason", e}}));
  EndDialog(dlg, IDOK);
}

void start_selftest();

INT_PTR CALLBACK main_proc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_INITDIALOG: {
      g_column = {GetDlgItem(dlg, kGame), GetDlgItem(dlg, kPlayset), GetDlgItem(dlg, kDlc), GetDlgItem(dlg, kMods),
                  GetDlgItem(dlg, kPlay)};
      for (HWND h : g_column) SetWindowSubclass(h, column_proc, 1, 0);
      refresh_main(dlg);
      off_screen_in_selftest(dlg);
      SetFocus(g_column[0]);
      if (!g_session.notice.empty()) {
        test_line("alert: " + g_session.notice);
        if (!g_selftest) PostMessageW(dlg, WM_APP + 9, 0, 0);
      }
      if (g_selftest) start_selftest();
      return FALSE;
    }
    case WM_APP + 9:
      message_box(dlg, wide(g_session.notice), L"");
      return TRUE;
    case WM_COMMAND:
      switch (LOWORD(wp)) {
        case kPlayset:
          run_playsets(dlg);
          back_to(dlg, kPlayset);
          return TRUE;
        case kDlc:
          run_lists(dlg, false);
          back_to(dlg, kDlc);
          return TRUE;
        case kMods:
          run_lists(dlg, true);
          back_to(dlg, kMods);
          return TRUE;
        case kPlay:
          play(dlg);
          return TRUE;
        case IDCANCEL:  // Escape does not close the main window; its close box and Alt+F4 do
          return TRUE;
      }
      break;
    case WM_CLOSE:
      EndDialog(dlg, IDCANCEL);
      return TRUE;
  }
  return FALSE;
}

void run_main() {
  Template t(T("window.title"), 230, 118, WS_EX_APPWINDOW);
  t.item(kEdit, kGame, ES_READONLY | ES_AUTOHSCROLL | WS_TABSTOP, 8, 8, 214, 12);
  t.item(kButton, kPlayset, BS_PUSHBUTTON | WS_TABSTOP, 8, 26, 214, 16);
  t.item(kButton, kDlc, BS_PUSHBUTTON | WS_TABSTOP, 8, 46, 214, 16);
  t.item(kButton, kMods, BS_PUSHBUTTON | WS_TABSTOP, 8, 66, 214, 16);
  t.item(kButton, kPlay, BS_PUSHBUTTON | WS_TABSTOP, 8, 94, 214, 16, no_prefix(T("main.play")));
  DialogBoxIndirectParamW(GetModuleHandleW(nullptr), t.get(), nullptr, main_proc, 0);
}

// ---- the self-test's driver ----

std::vector<std::string> g_steps;
size_t g_next = 0;
HWND g_driver = nullptr;
enum : UINT { kDoStep = WM_APP + 20, kReleaseKeys = WM_APP + 21 };

std::string describe_focus() {
  HWND f = GetFocus();
  HWND root = f ? GetAncestor(f, GA_ROOT) : nullptr;
  // A message, a question or a name is "alert" and what it says or asks, as on the Mac; any other window its title.
  const std::string where = !g_alert_text.empty() ? "alert " + utf8(g_alert_text) : utf8(window_text(root));
  wchar_t cls[64] = {};
  if (f) GetClassNameW(f, cls, 64);
  std::string what;
  if (!f) {
    what = "nothing";
  } else if (_wcsicmp(cls, L"ListBox") == 0) {
    const int n = (int)SendMessageW(f, LB_GETCOUNT, 0, 0), sel = (int)SendMessageW(f, LB_GETCURSEL, 0, 0);
    what = "list " + utf8(g_names[f]);
    if (n == 0) what += " empty";
    else if (sel < 0) what += " no selection";
    else {
      std::wstring row((size_t)SendMessageW(f, LB_GETTEXTLEN, sel, 0) + 1, L'\0');
      SendMessageW(f, LB_GETTEXT, sel, (LPARAM)row.data());
      row.resize(wcslen(row.c_str()));
      what += " " + std::to_string(sel + 1) + "/" + std::to_string(n) + ": " + utf8(row);
    }
  } else if (_wcsicmp(cls, L"Edit") == 0) {
    if (GetWindowLongW(f, GWL_STYLE) & ES_READONLY) what = "text " + utf8(window_text(f));
    else what = "edit " + utf8(g_names[f]) + " = " + utf8(window_text(f));
  } else if (_wcsicmp(cls, L"Button") == 0) {
    std::wstring shown, raw = window_text(f);
    for (size_t k = 0; k < raw.size(); k++) {
      if (raw[k] == L'&' && k + 1 < raw.size() && raw[k + 1] == L'&') k++;
      shown += raw[k];
    }
    what = "button " + utf8(shown);
  } else {
    what = utf8(cls);
  }
  return "[" + where + "] " + what;
}

void post_key(UINT vk, bool shift) {
  HWND f = GetFocus();
  if (!f) return;
  BYTE ks[256];
  GetKeyboardState(ks);
  ks[VK_SHIFT] = ks[VK_LSHIFT] = shift ? 0x80 : 0;
  SetKeyboardState(ks);
  const UINT scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC);
  const bool extended = vk == VK_UP || vk == VK_DOWN || vk == VK_HOME || vk == VK_END;
  const LPARAM down = 1 | ((LPARAM)scan << 16) | (extended ? (1 << 24) : 0);
  PostMessageW(f, WM_KEYDOWN, vk, down);
  PostMessageW(f, WM_KEYUP, vk, down | (1u << 30) | (1u << 31));
  PostMessageW(g_driver, kReleaseKeys, 0, 0);  // after the key has been handled: the modifiers up again
}

void step(const std::string& s) {
  if (s.rfind("type:", 0) == 0) {
    HWND f = GetFocus();
    for (wchar_t c : wide(s.substr(5))) PostMessageW(f, WM_CHAR, c, 1);
    return;
  }
  if (s == "selectall") {
    SendMessageW(GetFocus(), EM_SETSEL, 0, -1);
    return;
  }
  bool shift = false;
  std::string k = s;
  if (k.rfind("shift+", 0) == 0) {
    shift = true;
    k = k.substr(6);
  }
  static const std::pair<const char*, UINT> keys[] = {{"up", VK_UP},         {"down", VK_DOWN},   {"home", VK_HOME},
                                                      {"end", VK_END},       {"enter", VK_RETURN}, {"space", VK_SPACE},
                                                      {"escape", VK_ESCAPE}, {"tab", VK_TAB}};
  for (const auto& [name, vk] : keys)
    if (k == name) return post_key(vk, shift);
  test_line("UNKNOWN STEP " + s);
}

LRESULT CALLBACK driver_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_TIMER) {
    test_line(describe_focus());
    if (g_next >= g_steps.size()) {
      test_line("done");
      KillTimer(h, 1);
      ExitProcess(0);
    }
    test_line("> " + g_steps[g_next]);
    // Not from inside the timer's own message: a step that opens a window does not return until the window closes.
    PostMessageW(h, kDoStep, 0, 0);
    return 0;
  }
  if (msg == kDoStep) {
    step(g_steps[g_next++]);
    return 0;
  }
  if (msg == kReleaseKeys) {
    BYTE ks[256];
    GetKeyboardState(ks);
    ks[VK_SHIFT] = ks[VK_LSHIFT] = 0;
    SetKeyboardState(ks);
    return 0;
  }
  return DefWindowProcW(h, msg, wp, lp);
}

void start_selftest() {
  WNDCLASSW wc{};
  wc.lpfnWndProc = driver_proc;
  wc.hInstance = GetModuleHandleW(nullptr);
  wc.lpszClassName = L"CK3AccessLauncherSelfTest";
  RegisterClassW(&wc);
  g_driver = CreateWindowW(wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
  SetTimer(g_driver, 1, 150, nullptr);  // the game's pace in the VM is slow; so is everything else there
}

fs::path known_folder(REFKNOWNFOLDERID id) {
  PWSTR p = nullptr;
  fs::path out;
  if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p)) && p) out = p;
  CoTaskMemFree(p);
  return out;
}

std::wstring reg_string(HKEY root, const wchar_t* key, const wchar_t* value) {
  wchar_t buf[1024];
  DWORD size = sizeof buf;
  if (RegGetValueW(root, key, value, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) return {};
  return buf;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  int argc = 0;
  LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  for (int i = 1; i < argc; i++) {
    if (std::wstring(argv[i]) == L"--selftest") {
      g_selftest = true;
      if (i + 1 < argc) {
        std::string all = utf8(argv[++i]) + ",", cur;
        for (const char c : all) {
          if (c == ',') {
            if (!cur.empty()) g_steps.push_back(cur);
            cur.clear();
          } else {
            cur += c;
          }
        }
      }
    }
  }
  LocalFree(argv);
  if (g_selftest) {
    const std::wstring out = env(L"CK3ACCESS_LAUNCHER_TRANSCRIPT");
    if (!out.empty()) g_transcript = _wfopen(out.c_str(), L"w");
  }
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  INITCOMMONCONTROLSEX icc{sizeof icc, ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&icc);

  const std::wstring locale = env(L"CK3ACCESS_LOCALE_DIR");
  ck3::loc::current().set_root(!locale.empty() ? fs::path(locale) : exe_dir() / L"locale");
  const fs::path home = env(L"USERPROFILE"), documents = known_folder(FOLDERID_Documents);
  Install guess;
  guess.user_dir = documents / L"Paradox Interactive" / L"Crusader Kings III";
  follow_game_language(guess);  // so that even "the game was not found" is in the player's language

  std::vector<fs::path> roots;
  for (const std::wstring& r : {reg_string(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath"),
                                reg_string(HKEY_LOCAL_MACHINE, L"SOFTWARE\\WOW6432Node\\Valve\\Steam", L"InstallPath"),
                                std::wstring(L"C:\\Program Files (x86)\\Steam")})
    if (!r.empty()) roots.emplace_back(r);
  Overrides o{env(L"CK3ACCESS_LAUNCHER_GAME_DIR"), env(L"CK3ACCESS_LAUNCHER_USER_DIR"),
              env(L"CK3ACCESS_LAUNCHER_WORKSHOP_DIR")};
  Install install;
  if (const std::string problem = discover(install, roots, home, documents, o); !problem.empty()) {
    test_line("alert: " + problem);
    if (!g_selftest) message_box(nullptr, wide(problem), L"");
    return 1;
  }
  follow_game_language(install);
  g_session.load(install);
  run_main();
  if (g_transcript) std::fclose(g_transcript);
  CoUninitialize();
  return 0;
}
