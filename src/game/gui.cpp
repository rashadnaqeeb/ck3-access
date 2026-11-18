// gui.h for the Mac build. The layout table below is for arm64, game 1.21.0 ONLY; each entry names the game function
// it was read from (docs/re_mac_binary.md). Windows needs its own table and its own string reader (docs/platforms.md).
#include "game/gui.h"

#include <algorithm>
#include <cstring>
#include <cxxabi.h>
#include <functional>
#include <unordered_map>

#include "game/internal.h"
#include "host.h"

extern "C" void* __dynamic_cast(const void* object, const void* src_type, const void* dst_type, std::ptrdiff_t hint);

namespace ck3::game {
namespace {

namespace layout {
constexpr size_t kContextRoot = 0xb0;       // CPdxGuiWidget*: its children are the layers   [FindLayerByName]
constexpr size_t kWidgetFlags = 0xd0;       // u16; 0x2 disabled, 0x8 hidden   [SetDisabledInternal, SetHiddenInternal]
constexpr size_t kWidgetParent = 0xe8;      // CPdxGuiWidget*                 [AccessParent]
constexpr size_t kWidgetChildren = 0xf0;    // CPdxGuiWidget**                [CountVisibleChildren]
constexpr size_t kWidgetChildCount = 0xfc;  // int                            [GetChildrenCount]
constexpr size_t kWidgetName = 0x1b0;       // CString                        [GetWidgetInfo]
constexpr size_t kSlotGetText = 75;         // virtual const CUTF8String& GetText() const   [vtable of CPdxGuiTextWidget]
constexpr uint16_t kFlagDisabled = 0x2, kFlagHidden = 0x8;
constexpr uint16_t kFlagDestroyed = 0x1;    // set last by CPdxGuiWidget::DestroyWidgetInternal   [read whole]
constexpr uint16_t kFlagMouseThrough = 0x20;   // `alwaystransparent`   [CPdxGuiWidget::SetAlwaysTransparent, read whole]
// CPdxGuiTooltip, as filled in by a widget answering a tooltip event   [CPdxGuiTooltipHandler::GetNextToolTip]
constexpr size_t kTooltipText = 0x0;        // pointer to the text object; strings at +0x10, +0x28, +0x40
constexpr size_t kTooltipWidget = 0x18;     // CPdxGuiWidget* of a tooltip that is a widget of its own, or null
constexpr size_t kContextDataManager = 0x3a0;  // CPdxGuiDataManager*          [CPdxGuiContext::UpdateDataProperties]
constexpr size_t kContextDataTick = 0x434;     // u16, one per frame           [the same]
constexpr size_t kWidgetGfx = 0xc8;         // CPdxGuiGfxType*: what draws the widget   [CPdxGuiWidget::AccessGfxType]
constexpr size_t kToggleGfxDown = 0x254;    // bool, in CPdxGuiGfxTypeTogglePushButton   [its DetermineFrame, SetProperty]
constexpr size_t kUpDownGfxDown = 0x248;    // bool, in CPdxGuiGfxTypeUpDownFramedPushButton, the game's `buttongfx`, what
                                            //   draws an ordinary `button`   [its SetProperty: the same property]
constexpr size_t kCheckChecked = 0x8e8;     // bool, CPdxGuiCheckButton        [SetChecked, OnToggle]
constexpr size_t kScrollValue = 0x3f0;      // float, CPdxGuiScrollBar; then min +4, max +8, step +0xc   [SetValue,
constexpr size_t kScrollMin = 0x3f4;        //   SetMinValue, SetMaxValue, SetStepSize]
constexpr size_t kScrollMax = 0x3f8;
constexpr size_t kScrollStep = 0x3fc;
constexpr size_t kDropdownExpanded = 0x3e8; // bool, CPdxGuiDropdown           [ToggleExpand]
constexpr size_t kDropdownSelected = 0x404; // int                             [GetSelectedIndex]
constexpr size_t kEditCaret = 0x418;        // u32, CPdxGuiEditbox: the caret, in characters   [SetCursorIndex]
constexpr size_t kContextFocus = 0xe0;      // CPdxGuiWidget*: who has the keyboard   [CPdxGuiContext::SetFocusWidget]
constexpr int kFocusReasonCode = 6;         // PdxGui::EFocusReason as the game passes it for a field it focuses
                                            //   itself   [CSaveGameWindowBase<CFrontEndView>::Show]
constexpr size_t kGridColumns = 0x3fc;      // int, CPdxGuiGridBox: `maxhorizontalslots`   [SetMaxHorizontalSlots]
}  // namespace layout

struct TooltipEvent {  // CPdxGuiTooltipEvent   [CPdxGuiTooltipHandler::GetNextToolTip]
  void* vptr;          // vtable for CPdxGuiTooltipEvent + 16
  uint32_t zero, type;  // type 30
  uint8_t flag, pad[3];  // 1
  float x, y;
  uint32_t pad2;
  void* tooltip;  // CPdxGuiTooltip*, filled in by the widget
};

const Services* g_sv = nullptr;
bool g_ready = false;
void* (*g_get_context)() = nullptr;
const void* g_ti_widget = nullptr;
const void* g_ti_text = nullptr;
const void* g_ti_button = nullptr;
const void* g_ti_window = nullptr;
const void* g_ti_check = nullptr;
const void* g_ti_scrollbar = nullptr;
const void* g_ti_scroll_area = nullptr;
const void* g_ti_dropdown = nullptr;
const void* g_ti_editbox = nullptr;
const void* g_ti_grid = nullptr;
const char* g_toggle_gfx_vtable = nullptr;   // the symbol table's own name pointer for that class's vtable
const char* g_updown_gfx_vtable = nullptr;   // and for the ordinary button's
void (*g_scroll_change_start)(void*) = nullptr;
void (*g_scroll_set_value)(void*, float) = nullptr;
void (*g_scroll_change_finish)(void*) = nullptr;
void (*g_dropdown_toggle)(void*) = nullptr;
void (*g_dropdown_item_selected)(void*, const void*, const int*) = nullptr;
void (*g_scroll_to_widget)(void*, const void*, const float*) = nullptr;
bool (*g_tag_tooltip)(void* context, void* text_widget, void* event, const std::string* tag) = nullptr;
void (*g_set_visible)(void*, bool, bool) = nullptr;
void (*g_update_data)(void* manager, void* widget, unsigned short tick) = nullptr;
void (*g_tooltip_destroy)(void*) = nullptr;
void (*g_on_click)(void*, const uint32_t*) = nullptr;
// Dev only, optional: the game's own screenshot   [NScreenshotHelper::AddScreenshotTask]
// CGfxMasterContext::QueueRenderTask is static, takes the function alone, and RETURNS a CPdxPtr<CGfxTask> (one
// counted pointer) through the caller's buffer in x8: it tail-calls CGfxRenderThread::AddTask, which writes the
// handle there. Called as a function returning nothing it wrote through a stale x8 and faulted (2026-11-18).
// A struct with a destructor is returned the same way; the destructor is the game's own, which drops the count.
void (*g_task_ptr_destroy)(void*) = nullptr;   // CPdxPtr<CGfxTask>::~CPdxPtr()
struct TaskPtr {
  void* task = nullptr;
  TaskPtr() = default;
  TaskPtr(const TaskPtr&) = delete;
  ~TaskPtr() { if (task && g_task_ptr_destroy) g_task_ptr_destroy(this); }
};
TaskPtr (*g_queue_render_task)(const std::function<void()>*) = nullptr;
void (*g_take_screenshot)(const std::string*) = nullptr;                // NScreenshotHelper::TakeScreenshotTask
void (*g_set_focus)(void* widget, int reason) = nullptr;
void (*g_set_focus_widget)(void* context, void* widget, int policy, int reason) = nullptr;
// CPdxStringView: a pointer, a 32-bit length and a flag byte   [CGameRuleSetting::GetName builds one for a key]
struct StringView { const char* data; int32_t size; uint8_t flag; uint8_t pad[3]; };
StringView (*g_localize)(const StringView*) = nullptr;
void* g_tooltip_event_vptr = nullptr;
void* (*g_event_helper)(void* context, void* from, void* at, void* event) = nullptr;
std::unordered_map<const char*, std::string> g_class_names;  // by the symbol table's own name pointer
std::unordered_map<uintptr_t, const char*> g_known_vptrs;    // vtable pointer -> that name pointer (live_class)

// An object of a class the game's symbol table knows, read through the kernel: it cannot fault. This is all that can
// be asked of a widget that hangs from nothing (a tooltip's own widget, the root itself).
bool known_object(const void* w) { return g_ready && w && g_sv->vtable_name(w) != nullptr; }

template <class T>
T field(Widget w, size_t offset) {
  T value;
  std::memcpy(&value, static_cast<const char*>(w) + offset, sizeof(T));
  return value;
}

// The texts of a tooltip widget, one per line. The text the .gui files name `title` is the tooltip's heading: its
// look comes from the widget, not from markup, so it is given the markup of a heading here (core/game_text.h).
void collect_texts(Widget w, int depth, std::string& out) {
  if (depth > 40 || hidden(w)) return;
  if (is_text(w)) {
    std::string t = raw_text(w);
    if (!t.empty()) {
      if (name(w) == "title" && t.find('\x15') == std::string::npos) t = "\x15T " + t + "\x15!";
      if (!out.empty()) out += '\n';
      out += t;
    }
  }
  for (Widget k : children(w)) collect_texts(k, depth + 1, out);
}

Widget first_text(Widget w, int depth) {
  if (depth > 60) return nullptr;
  if (is_text(w)) return w;
  for (Widget k : children(w))
    if (Widget t = first_text(k, depth + 1)) return t;
  return nullptr;
}

// What a filled-in CPdxGuiTooltip says, then its destructor: the tooltip holds counted references to its text
// objects, and one never destroyed keeps them alive for good   [CPdxGuiTooltip::~CPdxGuiTooltip].
std::string read_tooltip(void* context, unsigned char* tip) {
  void* text_object = nullptr;
  void* tip_widget = nullptr;
  std::memcpy(&text_object, tip + layout::kTooltipText, sizeof text_object);
  std::memcpy(&tip_widget, tip + layout::kTooltipWidget, sizeof tip_widget);
  std::string out;
  if (text_object) {
    for (size_t offset : {size_t{0x10}, size_t{0x28}, size_t{0x40}}) {
      std::string s = internal::read_string(static_cast<char*>(text_object) + offset);
      if (s.empty() || out.find(s) != std::string::npos) continue;
      if (!out.empty()) out += '\n';
      out += s;
    }
  }
  if (known_object(tip_widget)) {   // it hangs from nothing: is_widget() would say no
    // A tooltip that is a widget stays hidden and EMPTY until the game shows it. Do what the game does then
    // [CPdxGuiContext::UpdateActiveTooltip]: make it visible, have the data manager fill in what is bound to the
    // game's data, read it, and put it back as it was.
    const bool was_hidden = hidden(tip_widget);
    void* manager = nullptr;
    uint16_t tick = 0;
    g_sv->read(static_cast<char*>(context) + layout::kContextDataManager, &manager, sizeof manager);
    g_sv->read(static_cast<char*>(context) + layout::kContextDataTick, &tick, sizeof tick);
    if (was_hidden) g_set_visible(tip_widget, true, false);
    if (manager) g_update_data(manager, tip_widget, tick);
    std::string inner;
    collect_texts(tip_widget, 0, inner);
    if (was_hidden) g_set_visible(tip_widget, false, false);
    if (!inner.empty()) out += (out.empty() ? "" : "\n") + inner;
  }
  g_tooltip_destroy(tip);
  return out;
}

}  // namespace

namespace internal {

const Services* services() { return g_sv; }

// CString / CUTF8String on the Mac are libc++ std::string: 24 bytes; the top bit of byte 23 set = on the heap
// (pointer +0, size +8), else the bytes are in place and byte 23 is the length.
std::string read_string(const void* s) {
  if (!s) return {};
  unsigned char b[24];
  if (!g_sv->read(s, b, sizeof b)) return {};
  if (b[23] & 0x80) {
    const char* data;
    uint64_t size;
    std::memcpy(&data, b, 8);
    std::memcpy(&size, b + 8, 8);
    if (size == 0 || size > (1u << 20)) return {};
    std::string out(size, '\0');
    if (!g_sv->read(data, out.data(), size)) return {};
    return out;
  }
  return b[23] <= 22 ? std::string(reinterpret_cast<const char*>(b), b[23]) : std::string();
}

}  // namespace internal

bool init(const Services* sv, std::string* error) {
  g_sv = sv;
  g_ready = false;
  g_class_names.clear();
  g_known_vptrs.clear();
  std::string missing;
  auto need = [&](const char* mangled) {
    void* p = sv->sym(mangled);
    if (!p) missing += std::string(missing.empty() ? "" : ", ") + mangled;
    return p;
  };
  g_get_context = reinterpret_cast<void* (*)()>(need("__ZN8PdxTools13GetGuiContextEv"));
  g_ti_widget = need("__ZTI13CPdxGuiWidget");
  g_ti_text = need("__ZTI17CPdxGuiTextWidget");
  g_ti_button = need("__ZTI17CPdxGuiButtonBase");
  g_ti_window = need("__ZTI13CPdxGuiWindow");
  g_on_click = reinterpret_cast<void (*)(void*, const uint32_t*)>(need("__ZN17CPdxGuiButtonBase7OnClickERK13SKeyModifiers"));
  g_ti_check = need("__ZTI18CPdxGuiCheckButton");
  g_ti_scrollbar = need("__ZTI16CPdxGuiScrollBar");
  g_ti_scroll_area = need("__ZTI17CPdxGuiScrollArea");
  g_ti_dropdown = need("__ZTI15CPdxGuiDropdown");
  g_ti_editbox = need("__ZTI14CPdxGuiEditbox");
  g_ti_grid = need("__ZTI14CPdxGuiGridBox");
  g_set_focus = reinterpret_cast<void (*)(void*, int)>(need("__ZN13CPdxGuiWidget8SetFocusEN6PdxGui12EFocusReasonE"));
  g_set_focus_widget = reinterpret_cast<void (*)(void*, void*, int, int)>(
      need("__ZN14CPdxGuiContext14SetFocusWidgetEP13CPdxGuiWidgetN6PdxGui12EFocusPolicyENS2_12EFocusReasonE"));
  g_localize = reinterpret_cast<StringView (*)(const StringView*)>(need("__Z18LocalizeStringViewRK14CPdxStringView"));
  g_toggle_gfx_vtable = nullptr;
  g_updown_gfx_vtable = nullptr;
  need("__ZTV30CPdxGuiGfxTypeTogglePushButton");
  g_scroll_change_start = reinterpret_cast<void (*)(void*)>(need("__ZN16CPdxGuiScrollBar23TriggerValueChangeStartEv"));
  g_scroll_set_value = reinterpret_cast<void (*)(void*, float)>(need("__ZN16CPdxGuiScrollBar16SetValueInteractEf"));
  g_scroll_change_finish = reinterpret_cast<void (*)(void*)>(need("__ZN16CPdxGuiScrollBar24TriggerValueChangeFinishEv"));
  g_dropdown_toggle = reinterpret_cast<void (*)(void*)>(need("__ZN15CPdxGuiDropdown12ToggleExpandEv"));
  g_dropdown_item_selected = reinterpret_cast<void (*)(void*, const void*, const int*)>(
      need("__ZN15CPdxGuiDropdown12ItemSelectedEPK13CPdxGuiWidgetRK7CVectorIiLi2EE"));
  g_scroll_to_widget = reinterpret_cast<void (*)(void*, const void*, const float*)>(
      need("__ZN17CPdxGuiScrollArea14ScrollToWidgetEPK13CPdxGuiWidgetRK13SPdxGuiMargin"));
  g_tag_tooltip = reinterpret_cast<bool (*)(void*, void*, void*, const std::string*)>(
      need("__ZNK14CPdxGuiContext23CallTagTooltipCallbacksEP17CPdxGuiTextWidgetP19CPdxGuiTooltipEventRK7CString"));
  g_set_visible = reinterpret_cast<void (*)(void*, bool, bool)>(need("__ZN13CPdxGuiWidget10SetVisibleEbb"));
  g_update_data = reinterpret_cast<void (*)(void*, void*, unsigned short)>(
      need("__ZN18CPdxGuiDataManager20UpdateDataPropertiesEP13CPdxGuiWidgett"));
  g_tooltip_destroy = reinterpret_cast<void (*)(void*)>(need("__ZN14CPdxGuiTooltipD1Ev"));
  void* event_vtable = need("__ZTV19CPdxGuiTooltipEvent");
  g_tooltip_event_vptr = event_vtable ? static_cast<char*>(event_vtable) + 16 : nullptr;
  g_event_helper = reinterpret_cast<void* (*)(void*, void*, void*, void*)>(
      need("__ZN14CPdxGuiContext11EventHelperEP13CPdxGuiWidgetS1_P12CPdxGuiEvent"));
  // not needed to run: a build without them only loses the dev screenshot
  g_queue_render_task = reinterpret_cast<TaskPtr (*)(const std::function<void()>*)>(
      sv->sym("__ZN17CGfxMasterContext15QueueRenderTaskERKNSt3__18functionIFvvEEE"));
  g_take_screenshot = reinterpret_cast<void (*)(const std::string*)>(
      sv->sym("__ZN17NScreenshotHelper18TakeScreenshotTaskERK7CString"));
  g_task_ptr_destroy = reinterpret_cast<void (*)(void*)>(sv->sym("__ZN7CPdxPtrI8CGfxTaskED1Ev"));
  if (!missing.empty()) {
    if (error) *error = "names not found in the game: " + missing;
    return false;
  }
  // THE GAME HANGS ON EXIT once a linked word's tooltip has been made (seen 2026-11-18; docs/devlog.md). The game
  // keeps every such tooltip widget in a global, `(anonymous namespace)::TooltipHelper`
  // (source/interface/tag_tooltip_callbacks.cpp): an array of { asker, counted holder }, its data pointer first
  // [STooltipHelper::GetTooltipWidget, read whole]. The game's shutdown destroys the widgets with the rest of the
  // interface; then, when the process exits, the global's destructor [~STooltipHelper, read whole] destroys each
  // of them a second time, faults, and the game's crash handler never returns: the window is gone and the process
  // stays. The destructor does nothing when the data pointer is null, so the pointer is cleared at that moment,
  // between the shutdown and the destructors. What it pointed to is left to the dying process.
  if (void* helper = sv->sym("__ZN12_GLOBAL__N_113TooltipHelperE"); helper && sv->zero_at_exit) sv->zero_at_exit(helper, 8);
  g_ready = true;
  return true;
}

bool ready() { return g_ready; }

Widget root() {
  if (!g_ready) return nullptr;
  void* context = g_get_context();
  void* r = nullptr;
  if (!context || !g_sv->read(static_cast<char*>(context) + layout::kContextRoot, &r, sizeof r)) return nullptr;
  return known_object(r) ? r : nullptr;
}

// "Has a vtable" was the whole test until 2026-11-18, and it is not enough for a pointer a screen kept: a widget the
// game destroyed keeps its vtable pointer until its memory is used again, so a dead widget passed, and the click or
// the virtual call that followed went into a destroyed object. What the game does to a widget it destroys
// [CPdxGuiWidget::DestroyWidgetInternal, read whole]: destroys its children, tells the context, calls
// SetParent(null) -- which takes it out of its parent's list of children and clears its parent pointer
// [CPdxGuiWidget::SetParent, read as far as the store of the new parent] -- drops its drawing object, and sets
// bit 0x1 of its flags. So a widget on screen is one that is not flagged destroyed and HANGS FROM THE ROOT: every
// ancestor lists the one below among its children. Every read on the way is through the kernel, because every
// pointer on the way came out of memory that may be stale.
// What this cannot tell: a NEW widget that the game built at the very address of the dead one, under the same
// parent. The kind is checked by every caller (is_button and so on), and a key acts on a render made in the same
// tick, so that leaves a line of text read from the wrong row for at most a few frames.
bool is_widget(Widget w) {
  if (!known_object(w)) return false;
  const Widget top = root();
  if (!top) return false;
  std::vector<void*> siblings;
  uint16_t flags = 0;
  if (!g_sv->read(static_cast<const char*>(w) + layout::kWidgetFlags, &flags, sizeof flags) || (flags & layout::kFlagDestroyed)) return false;
  const void* at = w;
  for (int depth = 0; depth < 80; depth++) {
    if (at == top) return true;
    const void* up = nullptr;
    struct { void** array; int pad; int count; } list{};   // the children pointer, and the count 12 bytes after it
    static_assert(layout::kWidgetChildCount - layout::kWidgetChildren == 12 && sizeof list == 16);
    if (!g_sv->read(static_cast<const char*>(at) + layout::kWidgetParent, &up, sizeof up) || !known_object(up)) return false;
    if (!g_sv->read(static_cast<const char*>(up) + layout::kWidgetChildren, &list, sizeof list)) return false;
    if (!list.array || list.count <= 0 || list.count > 200000) return false;
    siblings.resize(static_cast<size_t>(list.count));
    if (!g_sv->read(list.array, siblings.data(), siblings.size() * sizeof(void*))) return false;
    if (std::find(siblings.begin(), siblings.end(), at) == siblings.end()) return false;
    at = up;
  }
  return false;
}

namespace {

// TWO KINDS OF POINTER. One a screen kept from an earlier frame (a closure's widget): the game may have freed it,
// so is_widget() above asks the loader, which reads through the kernel and cannot fault. And one taken THIS tick
// out of a live widget's own members (its children, its parent, its drawing object, its strings): that memory is
// the game's own, which the game itself walks every frame, and reading it through the kernel cost a system call
// per widget: 9% of the game's main thread with the 218 achievements on screen (`sample`, 2026-11-18). These are
// read directly. What stays checked is the class: the object's vtable pointer must be one the loader knows, asked
// once per class and remembered (g_known_vptrs).

const char* live_class(const void* object) {
  if (!object) return nullptr;
  uintptr_t vptr;
  std::memcpy(&vptr, object, sizeof vptr);
  const auto it = g_known_vptrs.find(vptr);
  if (it != g_known_vptrs.end()) return it->second;
  const char* name = g_sv->vtable_name(object);
  if (name) g_known_vptrs.emplace(vptr, name);
  return name;
}

// A CString / CUTF8String that is a member of a live object (see above): libc++'s std::string, 24 bytes; the top
// bit of byte 23 set = on the heap (pointer +0, size +8), else the bytes are in place and byte 23 is the length.
std::string live_string(const void* s) {
  if (!s) return {};
  unsigned char b[24];
  std::memcpy(b, s, sizeof b);
  if (b[23] & 0x80) {
    const char* data;
    uint64_t size;
    std::memcpy(&data, b, 8);
    std::memcpy(&size, b + 8, 8);
    if (!data || size == 0 || size > (1u << 20)) return {};
    return std::string(data, size);
  }
  return b[23] <= 22 ? std::string(reinterpret_cast<const char*>(b), b[23]) : std::string();
}

}  // namespace

std::string class_name(Widget w) {
  const char* mangled = g_ready && w ? live_class(w) : nullptr;
  if (!mangled) return {};
  auto it = g_class_names.find(mangled);
  if (it != g_class_names.end()) return it->second;
  int status = 0;
  char* d = abi::__cxa_demangle(mangled + 1, nullptr, nullptr, &status);  // skip the Mach-O underscore
  std::string out = d && !std::strncmp(d, "vtable for ", 11) ? d + 11 : mangled;
  std::free(d);
  return g_class_names.emplace(mangled, out).first->second;
}

std::string name(Widget w) { return live_string(static_cast<const char*>(w) + layout::kWidgetName); }
bool hidden(Widget w) { return (field<uint16_t>(w, layout::kWidgetFlags) & layout::kFlagHidden) != 0; }
bool disabled(Widget w) { return (field<uint16_t>(w, layout::kWidgetFlags) & layout::kFlagDisabled) != 0; }
bool mouse_through(Widget w) { return (field<uint16_t>(w, layout::kWidgetFlags) & layout::kFlagMouseThrough) != 0; }

std::vector<Widget> children(Widget w) {
  std::vector<Widget> out;
  void** array = field<void**>(w, layout::kWidgetChildren);
  const int count = field<int>(w, layout::kWidgetChildCount);
  // The cap is only against a garbage count: the Encyclopedia's All Pages list has more than 5,000 children, and
  // a cap of 5,000 here once made that list silently empty.
  if (!array || count <= 0 || count > 200000) return out;
  out.reserve(static_cast<size_t>(count));
  for (int i = 0; i < count; i++)
    if (live_class(array[i])) out.push_back(array[i]);
  return out;
}

Widget parent(Widget w) {
  Widget p = field<Widget>(w, layout::kWidgetParent);
  return live_class(p) ? p : nullptr;
}

bool is_text(Widget w) { return __dynamic_cast(w, g_ti_widget, g_ti_text, 0) != nullptr; }
bool is_button(Widget w) { return __dynamic_cast(w, g_ti_widget, g_ti_button, 0) != nullptr; }
bool is_window(Widget w) { return __dynamic_cast(w, g_ti_widget, g_ti_window, 0) != nullptr; }

std::string raw_text(Widget w) {
  if (!is_text(w)) return {};
  void** vtable = field<void**>(w, 0);
  void* fn = vtable[layout::kSlotGetText];
  if (!fn) return {};
  return live_string(reinterpret_cast<const void* (*)(const void*)>(fn)(w));
}

namespace {
bool is_a(Widget w, const void* type) { return __dynamic_cast(w, g_ti_widget, type, 0) != nullptr; }
}  // namespace

bool is_checkbox(Widget w) { return is_a(w, g_ti_check); }
bool checked(Widget w) { return field<uint8_t>(w, layout::kCheckChecked) != 0; }
bool is_slider(Widget w) { return is_a(w, g_ti_scrollbar); }
SliderRange slider(Widget w) {
  return {field<float>(w, layout::kScrollValue), field<float>(w, layout::kScrollMin), field<float>(w, layout::kScrollMax),
          field<float>(w, layout::kScrollStep)};
}
bool is_scroll_area(Widget w) { return is_a(w, g_ti_scroll_area); }
bool is_dropdown(Widget w) { return is_a(w, g_ti_dropdown); }
bool dropdown_expanded(Widget w) { return field<uint8_t>(w, layout::kDropdownExpanded) != 0; }
int dropdown_selected(Widget w) { return field<int>(w, layout::kDropdownSelected); }
bool is_editbox(Widget w) { return is_a(w, g_ti_editbox); }
bool is_grid(Widget w) { return is_a(w, g_ti_grid); }
int edit_caret(Widget w) { return is_editbox(w) ? static_cast<int>(field<uint32_t>(w, layout::kEditCaret)) : 0; }
Widget focused() {
  if (!g_ready) return nullptr;
  void* context = g_get_context();
  void* w = nullptr;
  if (!context || !g_sv->read(static_cast<char*>(context) + layout::kContextFocus, &w, sizeof w)) return nullptr;
  return w;
}
void focus(Widget w) {
  if (g_ready && is_widget(w)) g_set_focus(w, layout::kFocusReasonCode);
}
void unfocus() {
  if (!g_ready) return;
  if (void* context = g_get_context()) g_set_focus_widget(context, nullptr, 0, layout::kFocusReasonCode);
}
int grid_columns(Widget w) { return is_grid(w) ? field<int>(w, layout::kGridColumns) : 0; }

std::optional<bool> pressed_in(Widget w) {
  void* gfx = field<void*>(w, layout::kWidgetGfx);
  const char* vtable = live_class(gfx);
  if (!vtable) return std::nullopt;
  // The loader hands out one name pointer per vtable: compare the text once, the pointer after that.
  if (!g_toggle_gfx_vtable && !std::strcmp(vtable, "__ZTV30CPdxGuiGfxTypeTogglePushButton")) g_toggle_gfx_vtable = vtable;
  if (!g_updown_gfx_vtable && !std::strcmp(vtable, "__ZTV36CPdxGuiGfxTypeUpDownFramedPushButton")) g_updown_gfx_vtable = vtable;
  // Two classes draw a button with a `down = ...` state, and each keeps the flag at its own place.
  size_t offset;
  if (vtable == g_toggle_gfx_vtable) offset = layout::kToggleGfxDown;
  else if (vtable == g_updown_gfx_vtable) offset = layout::kUpDownGfxDown;
  else return std::nullopt;
  uint8_t down = 0;
  std::memcpy(&down, static_cast<char*>(gfx) + offset, 1);
  return down != 0;
}

void set_slider(Widget slider_widget, float value) {
  if (!g_ready || !is_slider(slider_widget)) return;
  g_scroll_change_start(slider_widget);
  g_scroll_set_value(slider_widget, value);
  g_scroll_change_finish(slider_widget);
}

void toggle_dropdown(Widget dropdown) {
  if (g_ready && is_dropdown(dropdown)) g_dropdown_toggle(dropdown);
}

void select_dropdown(Widget dropdown, Widget row, int index) {
  if (!g_ready || !is_dropdown(dropdown) || index < 0) return;
  const int cell[2] = {0, index};   // CVector<int, 2>: column, row; GetSelectedIndex reads the second   [ItemSelected]
  g_dropdown_item_selected(dropdown, row, cell);
}

void scroll_to(Widget area, Widget target) {
  if (!g_ready || !is_scroll_area(area) || !is_widget(target)) return;
  const float no_margin[4] = {0, 0, 0, 0};   // SPdxGuiMargin: four floats   [CPdxGuiScrollArea::ScrollToRect]
  g_scroll_to_widget(area, target, no_margin);
}

std::string localize(std::string_view key) {
  if (!g_ready || key.empty()) return {};
  const StringView in{key.data(), static_cast<int32_t>(key.size()), 0, {0, 0, 0}};
  const StringView out = g_localize(&in);
  if (!out.data || out.size <= 0 || out.size > (1 << 20) || out.data == key.data()) return {};
  std::string text(static_cast<std::size_t>(out.size), '\0');
  if (!g_sv->read(out.data, text.data(), text.size())) return {};
  return text == key ? std::string() : text;
}

bool screenshot(const std::string& path) {
  if (!g_ready || !g_queue_render_task || !g_take_screenshot || !g_task_ptr_destroy || path.empty()) return false;
  // What the game's own screenshot key does: a task for its render thread that saves the frame it has just drawn.
  // The task is this library's code: it runs within a frame or two, long before a reload could unload it.
  const std::function<void()> task = [path, take = g_take_screenshot] { take(&path); };
  const TaskPtr handle = g_queue_render_task(&task);   // released at once: nothing here waits for the task
  return true;
}

void click(Widget button) {
  if (!g_ready || !is_button(button)) return;
  const uint32_t no_modifiers = 0;
  g_on_click(button, &no_modifiers);
}

std::string tooltip(Widget w) {
  if (!g_ready || !is_widget(w)) return {};
  void* context = g_get_context();
  if (!context) return {};
  alignas(16) unsigned char tip[0x100] = {};
  TooltipEvent event{g_tooltip_event_vptr, 0, 30, 1, {}, 0, 0, 0, tip};
  g_event_helper(context, w, w, &event);
  return read_tooltip(context, tip);
}

std::string link_tooltip(Widget near, const std::string& tag) {
  if (!g_ready || tag.empty()) return {};
  void* context = g_get_context();
  if (!context) return {};
  // The handler dereferences the text widget it is given (a null one faulted, 2026-11-18): always a real one.
  Widget source = is_widget(near) ? first_text(near, 0) : nullptr;
  if (!source) {
    const Widget r = root();
    source = r ? first_text(r, 0) : nullptr;
  }
  if (!source) return {};
  alignas(16) unsigned char tip[0x100] = {};
  TooltipEvent event{g_tooltip_event_vptr, 0, 30, 1, {}, 0, 0, 0, tip};
  g_tag_tooltip(context, source, &event, &tag);   // CString const& is a libc++ std::string on the Mac
  return read_tooltip(context, tip);
}

}  // namespace ck3::game
