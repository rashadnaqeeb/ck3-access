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

std::string live_string_of(const unsigned char* b);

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
// Found 2026-11-18, each by the method its line gives; the fuller evidence (the anchors, what in the Windows body
// matched the Mac's) was written to build/windows/found_A.md .. found_D.md at the time, which are not in the repo
// (they quote the game's code): the lines here are what a rerun on the next build starts from.
//
// SEVERAL OF THE MAC'S FUNCTIONS DO NOT EXIST ON WINDOWS: the compiler put them inside their callers. For those the
// functions below do what the callers do, from the same members, and are bound in their place.
namespace b1210 {
constexpr uintptr_t kGuiContext = 0x6a65328;          // data: CPdxGuiContext*   [loaded by (anonymous namespace)::CreatePropertyList @0x40b84d0, the function with "%s_categories"]
constexpr uintptr_t kLocalization = 0x6ac2cf0;        // data: CLocalizationManager::_pInstance   [CGraphicsSettings::UpdateGuiScalingDesc @0x3f9d1f0, with "RECOMMENDED_GUI_SCALE"]
constexpr uintptr_t kApplication = 0x6a652f8;         // data: the CInterfaceApplication instance   [CApplication::AccessInstancePtr @0x3ea1f00, a getter of one instruction; the only store is in CApplication's constructor]
constexpr uintptr_t kTooltipHelper = 0x5d2b4e0;       // data: (anonymous namespace)::TooltipHelper, its array pointer first, the count at +0xc   [STooltipHelper::GetTooltipWidget @0xd479e0, the function with "gui/shared/cooltip.gui"; its destructor @0x491bb60 returns at once when the pointer is null]
constexpr size_t kWidgetContext = 0xd8;               // CPdxGuiWidget: its context   [CPdxGuiWidget::AdvanceFocus @0x40428d0, vtable slot 4]
constexpr size_t kAppGameRules = 0xa40;               // CInterfaceApplication: CJominiGameRulesGui*   [where the code that calls its constructor stores it: CInterfaceApplication::InitGameRules @0x8d23e0]
constexpr size_t kRulesVisible = 0xd0;                // CJominiGameRulesGui: the visible settings array   [the getter @0xcf31f0 that the delegate registered as "GetVisibleSettings" calls]
constexpr size_t kTagCallbacks = 0x238, kTagCallbackCount = 0x244, kTagCallbackSize = 0x50, kTagCallable = 0x40;
                                                      // CPdxGuiContext: the tag tooltip callbacks   [the loop inside CPdxGuiTextWidget::TooltipEvent]

void* (*set_focus_widget)(void* context, void* widget, int policy, int reason);   // CPdxGuiContext::SetFocusWidget
void* (*localize_in)(void* language, StringView* out, const StringView* key);     // SLanguageData::LocalizeStringView: this, the result's room, the key
void* (*rule_name)(const void* rule, void* out);                                   // CGameRule::GetName: this, then the room for the string it returns
void* (*setting_name)(const void* setting, void* out);                             // CGameRuleSetting::GetName
void* (*setting_description)(const void* setting, void* out);                      // CGameRuleSetting::GetDescription
void (*string_destroy)(void* game_string);                                         // the game's own destructor for its string

void* context() { return *reinterpret_cast<void**>(g_base + kGuiContext); }

// CPdxGuiWidget::SetFocus(reason) is inlined on Windows: its callers call SetFocusWidget on the widget's own context
// with policy 0.
void set_focus(void* widget, int reason) {
  void* ctx = *reinterpret_cast<void**>(static_cast<char*>(widget) + kWidgetContext);
  if (ctx) set_focus_widget(ctx, widget, 0, reason);
}

// The current language's data: the manager's first member, null before the game has its localization.
void* language() {
  void* manager = *reinterpret_cast<void**>(g_base + kLocalization);
  return manager ? *reinterpret_cast<void**>(manager) : nullptr;
}
// LocalizeGetCurrentLanguage is inlined on Windows: the language's data begins with its name, a string of the game's.
const char* current_language() {
  const char* lang = static_cast<const char*>(language());
  if (!lang) return nullptr;
  uint64_t capacity;
  std::memcpy(&capacity, lang + 24, 8);
  return capacity > 15 ? *reinterpret_cast<const char* const*>(lang) : lang;
}
// LocalizeStringView is inlined on Windows: its callers call the language's own lookup.
StringView localize(const StringView* key) {
  StringView out{nullptr, 0, 0, {0, 0, 0}};
  if (void* lang = language()) localize_in(lang, &out, key);
  return out;
}

// CPdxGuiContext::CallTagTooltipCallbacks is inlined on Windows, into CPdxGuiTextWidget::TooltipEvent: a loop over the
// context's callbacks, each a std::function called through the second word past its vtable's start with the text
// widget, the event and the tag; the first that answers true ends it.
bool tag_tooltip(void* ctx, void* text_widget, void* event, const GameString* tag) {
  const char* c = static_cast<const char*>(ctx);
  const int count = *reinterpret_cast<const int32_t*>(c + kTagCallbackCount);
  const char* array = *reinterpret_cast<const char* const*>(c + kTagCallbacks);
  if (!array || count <= 0 || count > 1000) return false;
  for (int i = 0; i < count; i++) {
    void* callable = *reinterpret_cast<void* const*>(array + static_cast<size_t>(i) * kTagCallbackSize + kTagCallable);
    if (!callable) continue;     // the game throws on an empty one; the mod passes it by
    auto call = reinterpret_cast<bool (*)(void*, void**, void**, const GameString*)>((*reinterpret_cast<void***>(callable))[2]);
    if (call(callable, &text_widget, &event, tag)) return true;
  }
  return false;
}

// A member function that returns a string of the game's: `this` first, then the room for the result (the order
// MSVC gives a MEMBER function; a pointer to a free function returning std::string would pass them the other way
// round). The string is the game's allocation: copied out, then given back to the game's own destructor.
GameString returned_string(void* (*fn)(const void*, void*), const void* self) {
  alignas(8) unsigned char room[32] = {};
  fn(self, room);
  GameString out = live_string_of(room);
  string_destroy(room);
  return out;
}
GameString get_rule_name(const void* rule) { return returned_string(rule_name, rule); }
GameString get_setting_name(const void* setting) { return returned_string(setting_name, setting); }
GameString get_setting_description(const void* setting) { return returned_string(setting_description, setting); }
void* application() { return *reinterpret_cast<void**>(g_base + kApplication); }
void* rules_gui(void* app) { return *reinterpret_cast<void**>(static_cast<char*>(app) + kAppGameRules); }
void* rules_visible(void* gui) { return static_cast<char*>(gui) + kRulesVisible; }
}  // namespace b1210

void rows_1_21_0(Table& t) {
  Layout& at = t.at;
  Gui& gui = t.gui;
  gui.get_context = b1210::context;
  // CPdxGuiContext
  at.context_root = 0xd0;          // [CPdxGuiContext::FindLayerByName @0x4078b80, which CPdxGuiFactory::CreateWidget @0x4064530 calls before its
                                   //  "%s layer has not been defined.": it walks the children of what is here. NOT 0xc8, the
                                   //  member before it: that is the default layer, whose children also name it as parent]
  at.context_focus = 0x100;        // [CPdxGuiContext::SetFocusWidget @0x4074490]
  at.context_data_manager = 0x3d0; // [CPdxGuiContext::UpdateDataProperties @0x4080140 and UpdateActiveTooltip]
  at.context_data_tick = 0x464;    // [the same]
  // CPdxGuiWidget
  at.widget_gfx = 0xc8;            // [CPdxGuiWidget::AccessGfxType @0x8cfb20, vtable slot 19: a one-line getter]
  at.widget_flags = 0xd0;          // [CPdxGuiWidget::GetWidgetInfo @0x404a2e0, slot 20: "Enabled: %s" tests bit 2 here]
  at.widget_parent = 0xe8;         // [CPdxGuiWidget::SetParent @0x4049bc0; and gui.cpp checks it live at start]
  at.widget_children = 0xf0;       // [CPdxGuiWidget::ParentMoveEvent @0x4044a90, slot 30: the loop over the children]
  at.widget_child_count = 0xfc;    // [the same]
  at.widget_name = 0x1b8;          // [CPdxGuiWidget::GetWidgetInfo @0x404a2e0, slot 20: "Name: %s"]
  at.flag_destroyed = 0x1;         // [ParentMoveEvent, slot 30: a child with this bit is skipped (the inlined SendEvent)]
  at.flag_disabled = 0x2;          // [GetWidgetInfo: "Enabled: %s"]
  at.flag_hidden = 0x8;            // [ParentMoveEvent and AdvanceFocus (slot 4): the hidden test]
  at.flag_mouse_through = 0x20;    // [CPdxGuiWidget::SetAlwaysTransparent @0x40425e0]
  at.slot_get_text = 74;           // [the vtable of CPdxGuiTextWidget beside the Mac's: tools/win_vtable.py]
  // The two drawing classes with a "pressed in" state
  at.toggle_gfx_down = 0x27c;      // [CPdxGuiGfxTypeTogglePushButton::SetProperty @0x8b5ba0, and its Render]
  at.updown_gfx_down = 0x270;      // [CPdxGuiGfxTypeUpDownFramedPushButton::SetProperty @0x8b59e0, and its Render]
  // The controls
  at.check_checked = 0x918;        // [CPdxGuiCheckButton::SetChecked @0x40a8f80]
  at.scroll_value = 0x418;         // [CPdxGuiScrollBar::SetValue @0x4122bd0]
  at.scroll_min = 0x41c;           // [CPdxGuiScrollBar::SetMinValue @0x4122cb0]
  at.scroll_max = 0x420;           // [CPdxGuiScrollBar::SetMaxValue @0x4122cf0]
  at.scroll_step = 0x424;          // [CPdxGuiScrollBar::SetStepSize @0x4122d30]
  at.dropdown_expanded = 0x410;    // [CPdxGuiDropdown::ToggleExpand @0x4125da0]
  at.dropdown_selected = 0x42c;    // [CPdxGuiDropdown::SelectionChangedCallback @0x4125990, slot 71: the second int of the cell at +0x428]
  at.edit_caret = 0x440;           // [CPdxGuiEditbox::SetCursorIndex @0x41207a0, slot 75]
  at.grid_columns = 0x424;         // [CPdxGuiGridBox::SetMaxHorizontalSlots @0x4115150]
  // CPdxGuiTooltip (0x58 bytes), as a widget answering a tooltip event fills it in
  at.tooltip_size = 0x58;          // [CPdxGuiTooltipHandler::GetNextToolTip @0x41e4c10]
  at.tooltip_text = 0x0;           // [the same]
  at.tooltip_text_strings[0] = 0x10;   // [CPdxGuiTooltipText's destructor: three strings of the game's, 32 bytes each]
  at.tooltip_text_strings[1] = 0x30;
  at.tooltip_text_strings[2] = 0x50;
  at.tooltip_widget = 0x18;        // [CPdxGuiTooltipHandler::GetNextToolTip @0x41e4c10]
  at.tooltip_event_type = 30;      // [CPdxGuiWidget::Event: its jump table sends type 30 to slot 48, TooltipEvent]
  at.focus_reason = 6;             // [what the game's own inlined SetFocus sites pass]
  // The game rules
  at.array_count = 12;             // [CPdxArray<T, int>: seen in every array read here]
  at.pair_rule = 0;                // [CJominiGameRulesGui::CGuiGameRule::Next @0x25a8cc0, and the "GetRule" delegate]
  at.pair_setting = 8;             // [the same, "GetSetting"]
  at.rule_key = 0x18;              // [CGameRule::GetName @0x3c74b90]
  at.rule_settings = 0x40;         // [CJominiGameRulesGui::CGuiGameRule::Next @0x25a8cc0]
  at.setting_flags = 0x60;         // [CJominiGameRulesGui::HasRuleWithFlag @0x25a8c10, and HasSettingFlag]
  at.unknown_token = 12;           // [CStaticLexer::FindTok: what it loads for an unknown word]

  // The interface's functions. `this` in rcx, then rdx, r8, r9; a float after `this` in xmm1.
  at_rva(b1210::set_focus_widget, 0x4074490);   // CPdxGuiContext::SetFocusWidget   [the call at the end of CPdxGuiWidget::AdvanceFocus, slot 4]
  at_rva(gui.set_focus_widget, 0x4074490);
  gui.set_focus = b1210::set_focus;             // inlined on Windows: see above
  at_rva(gui.on_click, 0x406ee30);              // CPdxGuiButtonBase::OnClick   [called by CPdxGuiButtonBase::Event, slot 13, for event type 0x1d]
  at_rva(gui.scroll_change_start, 0x41247e0);   // CPdxGuiScrollBar::TriggerValueChangeStart   [first of the three calls in its MouseWheelEvent]
  at_rva(gui.scroll_set_value, 0x4122b90);      // CPdxGuiScrollBar::SetValueInteract   [the second; it jumps to SetValue]
  at_rva(gui.scroll_change_finish, 0x4124880);  // CPdxGuiScrollBar::TriggerValueChangeFinish   [the third]
  at_rva(gui.dropdown_toggle, 0x4125da0);       // CPdxGuiDropdown::ToggleExpand   [three callers, as on the Mac]
  at_rva(gui.dropdown_item_selected, 0x41261c0);   // CPdxGuiDropdown::ItemSelected   [its address is taken in SetDataModel, as on the Mac]
  at_rva(gui.scroll_to_widget, 0x4118630);      // CPdxGuiScrollArea::ScrollToWidget   [ends in ScrollToRect; two callers, as on the Mac]
  at_rva(gui.event_helper, 0x4074560);          // CPdxGuiContext::EventHelper   [called by CPdxGuiTooltipHandler::GetNextToolTip with the event it builds]
  at_rva(gui.tooltip_destroy, 0x41e3360);       // CPdxGuiTooltip::~CPdxGuiTooltip   [every caller of GetNextToolTip calls it on the tooltip]
  at_rva(gui.set_visible, 0x40421f0);           // CPdxGuiWidget::SetVisible   [CPdxGuiWidget::TooltipEvent after SetParent; UpdateActiveTooltip]
  at_rva(gui.update_data, 0x4090bb0);           // CPdxGuiDataManager::UpdateDataProperties   [CPdxGuiContext::UpdateDataProperties, UpdateActiveTooltip]
  at_rva(gui.tooltip_event_vptr, 0x50e2ee0);    // the vtable of CPdxGuiTooltipEvent (RTTI): what GetNextToolTip stores in its event
  gui.tag_tooltip = b1210::tag_tooltip;         // inlined on Windows: see above
  gui.tooltip_helper = reinterpret_cast<void*>(g_base + b1210::kTooltipHelper);
  at_rva(gui.game_atexit, 0x4811058);           // atexit of the C library inside ck3.exe   [what every initializer of a global with a destructor jumps to, the tooltip helper's among them (the two-instruction stub that passes it the destructor @0x491bb60); it calls _onexit and answers 0 or -1]
  at_rva(b1210::localize_in, 0x43d6aa0);        // SLanguageData::LocalizeStringView   [inside PdxLocalizeAndReplace and CDynastyTemplate::InitPostRead, the Mac's two callers]
  gui.localize = b1210::localize;
  t.current_language = b1210::current_language;
  t.gui_missing.clear();
  t.gui_unavailable = "the game's own screenshot (dev only)";

  Rules& rules = t.rules;
  at_rva(b1210::rule_name, 0x3c74b90);          // CGameRule::GetName   [the only user of "rule_%s"]
  at_rva(b1210::setting_name, 0x3c74360);       // CGameRuleSetting::GetName   [the only user of "setting_%s"]
  at_rva(b1210::setting_description, 0x3c74450);   // CGameRuleSetting::GetDescription   [the only user of "setting_%s_desc"]
  at_rva(b1210::string_destroy, 0x897460);      // the game's string destructor   [what the callers of the three above call on the result]
  rules.interface = b1210::application;
  rules.rules_gui = b1210::rules_gui;
  rules.visible = b1210::rules_visible;
  rules.rule_name = b1210::get_rule_name;
  rules.setting_name = b1210::get_setting_name;
  rules.setting_description = b1210::get_setting_description;
  at_rva(rules.next, 0x25a8cc0);                // CJominiGameRulesGui::CGuiGameRule::Next   [registered under "Next"]
  at_rva(rules.find_token, 0x44d7670);          // CStaticLexer::FindTok   [the first call of CJominiGameRulesGui::HasRuleWithFlag]
  t.rules_missing.clear();

  // SDL 2.26.5, linked into the game: the functions' own bodies (SDL's dynamic-API layer is compiled in, and only
  // SDL_PushEvent kept its public stub).
  Sdl& sdl = t.sdl;
  at_rva(sdl.get_event_filter, 0x4718bf0);      // SDL_GetEventFilter   [copies SDL_EventOK under the watchers lock]
  at_rva(sdl.set_event_filter, 0x471a690);      // SDL_SetEventFilter   [writes SDL_EventOK, then SDL_FlushEvents]
  at_rva(sdl.push_event, 0x471a350);            // SDL_PushEvent   [a caller of SDL_PeepEventsInternal, found by "Couldn't lock event queue"]
  at_rva(sdl.ticks, 0x474a9b0);                 // SDL_GetTicks   [the first call in SDL_PushEvent]
  t.sdl_missing.clear();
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
  if (nt->FileHeader.TimeDateStamp == 0x6AFD91F8 && nt->OptionalHeader.SizeOfImage == 0x06FE6000) rows_1_21_0(g_table);
  if (!unnamed.empty()) g_table.gui_missing += (g_table.gui_missing.empty() ? "" : "; ") + ("classes not found by name: " + unnamed);
}

bool is_text_gfx(const void*) { return false; }
bool is_dialog(const void*) { return false; }   // not found yet on Windows (Layout::dialog_widget is unknown there)   // not found yet on Windows: format links are not followed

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

// CPdxGuiTooltipEvent on Windows (0x28 bytes): the type, the flag and the position each sit 4 bytes later than on the
// Mac   [CPdxGuiTooltipHandler::GetNextToolTip]. An empty CPdxGuiTooltip is zeroes but for the capacity of the
// string at +0x30, which an empty string of MSVC's has as 15.
// The position is left out: where the Windows event keeps it is not known yet (docs/windows-todo.md).
void make_tooltip_event(unsigned char* event, unsigned char* tooltip, float, float) {
  struct TooltipEvent {
    void* vptr;
    uint32_t zero, pad;
    uint32_t type;
    uint8_t flag, pad2[3];  // 1
    float x, y;
    void* tooltip;
  };
  static_assert(sizeof(TooltipEvent) == 0x28 && sizeof(TooltipEvent) <= kTooltipEventRoom);
  const TooltipEvent e{g_table.gui.tooltip_event_vptr, 0, 0, static_cast<uint32_t>(g_table.at.tooltip_event_type), 1, {}, 0, 0, tooltip};
  std::memcpy(event, &e, sizeof e);
  const uint64_t empty_capacity = 15;
  std::memcpy(tooltip + 0x48, &empty_capacity, sizeof empty_capacity);
}

namespace {
std::string live_string_of(const unsigned char* b) {
  return parse_string(b, [](const char* data, size_t size) { return std::string(data, size); });
}
}  // namespace

std::string live_string(const void* s) {
  if (!s) return {};
  unsigned char b[32];
  std::memcpy(b, s, sizeof b);
  return live_string_of(b);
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
