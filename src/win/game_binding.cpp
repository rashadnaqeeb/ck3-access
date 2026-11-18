// game/binding.h for Windows. Everything here is the Windows build's own: MSVC's string, MSVC's run-time type
// information in place of the Mac's dynamic cast and symbol names, and, per build of the game, the address of
// every function and the offset of every member the mod uses.
//
// The Windows build carries NO NAMES for functions or members. Each row below was found in `ck3.exe` with the Mac
// build as the guide (docs/platforms.md says how: vtable walks side by side, the strings a function mentions,
// offsets read from a matched function's code), and each says how, in square brackets, so that the next build's
// rows are a rerun and not a rediscovery. An address is an RVA: an offset from where the game's image is loaded.
// A build with no row set leaves every group "missing", and the layers that need them stay off.
//
// CLASSES need no rows. An object's class comes from its vtable's type information, by name, on any build.
#include "game/binding.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <cstring>
#include <unordered_map>

#include "host.h"

namespace ck3::game::binding {
namespace {

const Services* g_sv = nullptr;
Table g_table;
uintptr_t g_base = 0, g_size = 0;
// MSVC's type descriptor of each class the mod tells apart, by Class; found by name in the game's image at bind.
const char* const kClassNames[10] = {
    ".?AVCPdxGuiWidget@@",     ".?AVCPdxGuiTextWidget@@", ".?AVCPdxGuiButtonBase@@", ".?AVCPdxGuiWindow@@",
    ".?AVCPdxGuiCheckButton@@", ".?AVCPdxGuiScrollBar@@",  ".?AVCPdxGuiScrollArea@@", ".?AVCPdxGuiDropdown@@",
    ".?AVCPdxGuiEditbox@@",    ".?AVCPdxGuiGridBox@@"};
uintptr_t g_descriptor[10] = {};
std::unordered_map<uintptr_t, const char*> g_known_vptrs;     // vtable pointer -> the type's name in the image
std::unordered_map<uintptr_t, uint32_t> g_bases;              // vtable pointer -> which of the classes above it is
std::unordered_map<const char*, std::string> g_class_names;   // that name -> "CPdxGuiTextbox"

// An RVA as a pointer of the member it is stored in.
template <class T>
void at_rva(T& into, uintptr_t rva) { into = reinterpret_cast<T>(g_base + rva); }

// The type descriptors: each is 16 bytes of header and then its name. They sit in the image's data; the names are
// unique, so the first hit is the one.
void find_descriptors() {
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base);
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + dos->e_lfanew);
  const IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(nt);
  for (int s = 0; s < nt->FileHeader.NumberOfSections; s++, section++) {
    if (std::memcmp(section->Name, ".data", 6) != 0) continue;
    const char* begin = reinterpret_cast<const char*>(g_base + section->VirtualAddress);
    const size_t size = section->Misc.VirtualSize;
    for (int c = 0; c < 10; c++) {
      const size_t n = std::strlen(kClassNames[c]) + 1;   // with the terminator: "CPdxGuiWindow" is not "CPdxGuiWindowX"
      for (size_t i = 16; i + n <= size; i++) {
        if (begin[i] != '.' || std::memcmp(begin + i, kClassNames[c], n) != 0) continue;
        g_descriptor[c] = reinterpret_cast<uintptr_t>(begin + i) - 16;
        break;
      }
    }
  }
}

// Which of the ten classes the class with this vtable is or derives from, as bits: read once per vtable from its
// class hierarchy (MSVC lists every base of a class, at any depth, in one array).
uint32_t bases_of(uintptr_t vptr) {
  const auto it = g_bases.find(vptr);
  if (it != g_bases.end()) return it->second;
  struct Locator { uint32_t signature, offset, cd_offset; int32_t type_descriptor, class_descriptor, self; };
  struct Hierarchy { uint32_t signature, attributes, count; int32_t bases; };
  uint32_t bits = 0;
  const auto* locator = *reinterpret_cast<const Locator* const*>(vptr - 8);
  const auto* hierarchy = reinterpret_cast<const Hierarchy*>(g_base + static_cast<uint32_t>(locator->class_descriptor));
  const auto* bases = reinterpret_cast<const int32_t*>(g_base + static_cast<uint32_t>(hierarchy->bases));
  for (uint32_t i = 0; i < hierarchy->count && i < 64; i++) {
    const uintptr_t descriptor = g_base + static_cast<uint32_t>(*reinterpret_cast<const int32_t*>(g_base + static_cast<uint32_t>(bases[i])));
    for (int c = 0; c < 10; c++)
      if (descriptor == g_descriptor[c]) bits |= 1u << c;
  }
  g_bases.emplace(vptr, bits);
  return bits;
}

// ---- the row set of 1.21.0 (Florin), Steam build 26622941: PE time stamp 6AF5E8D0, image size 06FE5000 ------------
// The context: the global that `(anonymous namespace)::CreatePropertyList` loads, which is the function holding
// the string "%s_categories" on both platforms (Mac: it loads `(anonymous namespace)::GuiContext`, the global
// PdxTools::GetGuiContext returns).
constexpr uintptr_t kGuiContextGlobal_1_21_0 = 0x6a640e8;
void* context_1_21_0() { return *reinterpret_cast<void**>(g_base + kGuiContextGlobal_1_21_0); }

void rows_1_21_0(Table& t) {
  Layout& at = t.at;
  Gui& gui = t.gui;
  gui.get_context = context_1_21_0;
  // CPdxGuiContext
  at.context_root = 0xd0;          // [CPdxGuiContext::FindLayerByName, which CPdxGuiFactory::CreateWidget calls before its
                                   //  "%s layer has not been defined.": it walks the children of what is here. NOT 0xc8, the
                                   //  member before it: that is the default layer, whose children also name it as parent]
  // CPdxGuiWidget
  at.widget_gfx = 0xc8;            // [CPdxGuiWidget::AccessGfxType, vtable slot 19: a one-line getter]
  at.widget_flags = 0xd0;          // [CPdxGuiWidget::GetWidgetInfo, slot 20: "Enabled: %s" tests bit 2 here]
  at.widget_parent = 0xe8;         // [NOT READ FROM CODE: the Mac's offset, between two that are the same on Windows; gui.cpp checks it live at start]
  at.widget_children = 0xf0;       // [CPdxGuiWidget::ParentMoveEvent, slot 30: the loop over the children]
  at.widget_child_count = 0xfc;    // [the same]
  at.widget_name = 0x1b8;          // [CPdxGuiWidget::GetWidgetInfo, slot 20: "Name: %s"]
  at.flag_destroyed = 0x1;         // [ParentMoveEvent, slot 30: a child with this bit is skipped (the inlined SendEvent)]
  at.flag_disabled = 0x2;          // [GetWidgetInfo: "Enabled: %s"]
  at.flag_hidden = 0x8;            // [ParentMoveEvent and AdvanceFocus (slot 4): the hidden test]
  at.flag_mouse_through = 0x20;    // [NOT READ FROM WINDOWS CODE: a flag bit of the source, the same number as the Mac's]
  at.slot_get_text = 74;           // [the vtable of CPdxGuiTextWidget beside the Mac's: tools/win_vtable.py]
  at.tooltip_event_type = 30;      // [a number of the source: the Mac's]
  at.focus_reason = 6;             // [a number of the source: the Mac's]
  at.array_count = 12;             // [CPdxArray<T, int>: ParentMoveEvent reads the count 12 bytes after the data pointer]
  // CPdxGuiContext::SetFocusWidget(widget, policy, reason): the call at the end of CPdxGuiWidget::AdvanceFocus
  // (slot 4), with the same arguments as on the Mac.
  at_rva(gui.set_focus_widget, 0x4073810);
  t.gui_missing.clear();
  t.gui_unavailable = "clicking, tooltips, sliders, dropdowns, typing into fields, the game's own words (localize), "
                      "check box and tab states: their functions and members are not found in the Windows program yet";
}

// MSVC's std::string, which the game's CString and CUTF8String are on Windows: 32 bytes; 16 of buffer or a pointer,
// the size at 16, the capacity at 24; a capacity above 15 means the text is behind the pointer.
template <class Read>
std::string parse_string(const unsigned char* b, Read read_heap) {
  uint64_t size, capacity;
  std::memcpy(&size, b + 16, 8);
  std::memcpy(&capacity, b + 24, 8);
  if (size == 0 || size > (1u << 20) || capacity < size) return {};
  if (capacity <= 15) return std::string(reinterpret_cast<const char*>(b), static_cast<size_t>(size));
  const char* data;
  std::memcpy(&data, b, 8);
  return data ? read_heap(data, static_cast<size_t>(size)) : std::string();
}

}  // namespace

TaskPtr::~TaskPtr() {
  if (task && g_table.gui.task_ptr_destroy) g_table.gui.task_ptr_destroy(this);
}

const Table& table() { return g_table; }

void bind(const Services* sv) {
  g_sv = sv;
  g_table = Table{};
  g_known_vptrs.clear();
  g_bases.clear();
  g_class_names.clear();
  g_base = static_cast<uintptr_t>(sv->slide);
  const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base);
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + dos->e_lfanew);
  g_size = nt->OptionalHeader.SizeOfImage;
  find_descriptors();
  std::string unnamed;
  for (int c = 0; c < 10; c++)
    if (!g_descriptor[c]) unnamed += std::string(unnamed.empty() ? "" : ", ") + kClassNames[c];
  g_table.gui_missing = g_table.rules_missing = g_table.sdl_missing = "no row set for this build of the game";
  if (nt->FileHeader.TimeDateStamp == 0x6AF5E8D0 && nt->OptionalHeader.SizeOfImage == 0x06FE5000) rows_1_21_0(g_table);
  if (!unnamed.empty()) g_table.gui_missing += (g_table.gui_missing.empty() ? "" : "; ") + ("classes not found by name: " + unnamed);
}

bool is_a(const void* widget, Class c) {
  if (!widget) return false;
  uintptr_t vptr;
  std::memcpy(&vptr, widget, sizeof vptr);
  if (vptr < g_base || vptr >= g_base + g_size) return false;
  return (bases_of(vptr) >> static_cast<int>(c)) & 1u;
}

// The loader names an object by its vtable's type information, reading through the kernel; the answer is kept per
// vtable pointer, so a walk over thousands of live widgets asks once per class.
const char* class_key(const void* object) {
  if (!object || !g_sv) return nullptr;
  uintptr_t vptr;
  std::memcpy(&vptr, object, sizeof vptr);
  const auto it = g_known_vptrs.find(vptr);
  if (it != g_known_vptrs.end()) return it->second;
  const char* name = g_sv->vtable_name(object);
  if (name) g_known_vptrs.emplace(vptr, name);
  return name;
}

// ".?AVCPdxGuiTextbox@@" is CPdxGuiTextbox; ".?AVName@Outer@@" is Outer::Name. A template's name is left as it is.
std::string class_name(const void* object) {
  const char* raw = class_key(object);
  if (!raw) return {};
  auto it = g_class_names.find(raw);
  if (it != g_class_names.end()) return it->second;
  std::string s = raw;
  std::string out = s;
  if (s.size() > 6 && s.compare(0, 3, ".?A") == 0 && s.compare(s.size() - 2, 2, "@@") == 0 && s.find('?', 3) == std::string::npos) {
    s = s.substr(4, s.size() - 6);
    out.clear();
    for (size_t from = 0; from <= s.size();) {
      const size_t to = s.find('@', from);
      const std::string part = s.substr(from, to == std::string::npos ? std::string::npos : to - from);
      out = out.empty() ? part : part + "::" + out;
      if (to == std::string::npos) break;
      from = to + 1;
    }
  }
  return g_class_names.emplace(raw, out).first->second;
}

std::optional<size_t> down_flag(const void* gfx) {
  const char* key = class_key(gfx);
  if (!key) return std::nullopt;
  if (!std::strcmp(key, ".?AVCPdxGuiGfxTypeTogglePushButton@@")) return g_table.at.toggle_gfx_down;
  if (!std::strcmp(key, ".?AVCPdxGuiGfxTypeUpDownFramedPushButton@@")) return g_table.at.updown_gfx_down;
  return std::nullopt;
}

std::string live_string(const void* s) {
  if (!s) return {};
  unsigned char b[32];
  std::memcpy(b, s, sizeof b);
  return parse_string(b, [](const char* data, size_t size) { return std::string(data, size); });
}

std::string guarded_string(const void* s) {
  unsigned char b[32];
  if (!s || !g_sv || !g_sv->read(s, b, sizeof b)) return {};
  return parse_string(b, [](const char* data, size_t size) {
    std::string out(size, '\0');
    return g_sv->read(data, out.data(), size) ? out : std::string();
  });
}

}  // namespace ck3::game::binding
