// gui.h for the Mac build. The layout table below is for arm64, game 1.21.0 ONLY; each entry names the game function
// it was read from (docs/re_mac_binary.md). Windows needs its own table and its own string reader (docs/platforms.md).
#include "game/gui.h"

#include <cstring>
#include <cxxabi.h>
#include <unordered_map>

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
// CPdxGuiTooltip, as filled in by a widget answering a tooltip event   [CPdxGuiTooltipHandler::GetNextToolTip]
constexpr size_t kTooltipText = 0x0;        // pointer to the text object; strings at +0x10, +0x28, +0x40
constexpr size_t kTooltipWidget = 0x18;     // CPdxGuiWidget* of a tooltip that is a widget of its own, or null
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
void (*g_on_click)(void*, const uint32_t*) = nullptr;
void* g_tooltip_event_vptr = nullptr;
void* (*g_event_helper)(void* context, void* from, void* at, void* event) = nullptr;
std::unordered_map<const char*, std::string> g_class_names;  // by the symbol table's own name pointer

template <class T>
T field(Widget w, size_t offset) {
  T value;
  std::memcpy(&value, static_cast<const char*>(w) + offset, sizeof(T));
  return value;
}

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

void collect_texts(Widget w, int depth, std::string& out) {
  if (depth > 40 || hidden(w)) return;
  if (is_text(w)) {
    std::string t = raw_text(w);
    if (!t.empty()) { if (!out.empty()) out += '\n'; out += t; }
  }
  for (Widget k : children(w)) collect_texts(k, depth + 1, out);
}

}  // namespace

bool init(const Services* sv, std::string* error) {
  g_sv = sv;
  g_ready = false;
  g_class_names.clear();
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
  void* event_vtable = need("__ZTV19CPdxGuiTooltipEvent");
  g_tooltip_event_vptr = event_vtable ? static_cast<char*>(event_vtable) + 16 : nullptr;
  g_event_helper = reinterpret_cast<void* (*)(void*, void*, void*, void*)>(
      need("__ZN14CPdxGuiContext11EventHelperEP13CPdxGuiWidgetS1_P12CPdxGuiEvent"));
  if (!missing.empty()) {
    if (error) *error = "names not found in the game: " + missing;
    return false;
  }
  g_ready = true;
  return true;
}

bool ready() { return g_ready; }

Widget root() {
  if (!g_ready) return nullptr;
  void* context = g_get_context();
  void* r = nullptr;
  if (!context || !g_sv->read(static_cast<char*>(context) + layout::kContextRoot, &r, sizeof r)) return nullptr;
  return is_widget(r) ? r : nullptr;
}

bool is_widget(Widget w) { return g_ready && w && g_sv->vtable_name(w) != nullptr; }

std::string class_name(Widget w) {
  const char* mangled = g_ready && w ? g_sv->vtable_name(w) : nullptr;
  if (!mangled) return {};
  auto it = g_class_names.find(mangled);
  if (it != g_class_names.end()) return it->second;
  int status = 0;
  char* d = abi::__cxa_demangle(mangled + 1, nullptr, nullptr, &status);  // skip the Mach-O underscore
  std::string out = d && !std::strncmp(d, "vtable for ", 11) ? d + 11 : mangled;
  std::free(d);
  return g_class_names.emplace(mangled, out).first->second;
}

std::string name(Widget w) { return read_string(static_cast<const char*>(w) + layout::kWidgetName); }
bool hidden(Widget w) { return (field<uint16_t>(w, layout::kWidgetFlags) & layout::kFlagHidden) != 0; }
bool disabled(Widget w) { return (field<uint16_t>(w, layout::kWidgetFlags) & layout::kFlagDisabled) != 0; }

std::vector<Widget> children(Widget w) {
  std::vector<Widget> out;
  void** array = field<void**>(w, layout::kWidgetChildren);
  const int count = field<int>(w, layout::kWidgetChildCount);
  if (!array || count <= 0 || count > 5000) return out;
  std::vector<void*> raw(static_cast<size_t>(count));
  if (!g_sv->read(array, raw.data(), raw.size() * sizeof(void*))) return out;
  out.reserve(raw.size());
  for (void* k : raw)
    if (is_widget(k)) out.push_back(k);
  return out;
}

Widget parent(Widget w) {
  Widget p = field<Widget>(w, layout::kWidgetParent);
  return is_widget(p) ? p : nullptr;
}

bool is_text(Widget w) { return __dynamic_cast(w, g_ti_widget, g_ti_text, 0) != nullptr; }
bool is_button(Widget w) { return __dynamic_cast(w, g_ti_widget, g_ti_button, 0) != nullptr; }
bool is_window(Widget w) { return __dynamic_cast(w, g_ti_widget, g_ti_window, 0) != nullptr; }

std::string raw_text(Widget w) {
  if (!is_text(w)) return {};
  void** vtable = field<void**>(w, 0);
  void* fn = nullptr;
  if (!g_sv->read(vtable + layout::kSlotGetText, &fn, sizeof fn) || !fn) return {};
  return read_string(reinterpret_cast<const void* (*)(const void*)>(fn)(w));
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
  void* text_object = nullptr;
  void* tip_widget = nullptr;
  std::memcpy(&text_object, tip + layout::kTooltipText, sizeof text_object);
  std::memcpy(&tip_widget, tip + layout::kTooltipWidget, sizeof tip_widget);
  std::string out;
  if (text_object) {
    for (size_t offset : {size_t{0x10}, size_t{0x28}, size_t{0x40}}) {
      std::string s = read_string(static_cast<char*>(text_object) + offset);
      if (s.empty() || out.find(s) != std::string::npos) continue;
      if (!out.empty()) out += '\n';
      out += s;
    }
  }
  if (is_widget(tip_widget)) {
    // A tooltip that is a widget is hidden until the game shows it: read its texts whatever its own flag says.
    std::string inner;
    for (Widget k : children(tip_widget)) collect_texts(k, 0, inner);
    if (is_text(tip_widget)) inner = raw_text(tip_widget) + (inner.empty() ? "" : "\n" + inner);
    if (!inner.empty()) out += (out.empty() ? "" : "\n") + inner;
  }
  return out;
}

}  // namespace ck3::game
