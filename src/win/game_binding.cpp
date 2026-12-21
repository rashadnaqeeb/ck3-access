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
#include <intrin.h>
#include <shlobj.h>
#undef interface   // combaseapi.h makes it a macro; Rules has a member of that name

#include <cstring>
#include <fstream>
#include <functional>
#include <iterator>
#include <sstream>
#include <unordered_map>

#include "host.h"
#include "platform.h"

#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")

namespace ck3::game::binding {
namespace {

const Services* g_sv = nullptr;
Table g_table;
uintptr_t g_base = 0, g_size = 0;
// MSVC's type descriptor of each class the mod tells apart, by Class; found by name in the game's image at bind.
constexpr int kClassCount = 12;   // the ten of binding::Class, in its order, then two the mod asks about by themselves
constexpr int kTextGfx = 10, kGameDialog = 11;
const char* const kClassNames[kClassCount] = {
    ".?AVCPdxGuiWidget@@",     ".?AVCPdxGuiTextWidget@@", ".?AVCPdxGuiButtonBase@@", ".?AVCPdxGuiWindow@@",
    ".?AVCPdxGuiCheckButton@@", ".?AVCPdxGuiScrollBar@@",  ".?AVCPdxGuiScrollArea@@", ".?AVCPdxGuiDropdown@@",
    ".?AVCPdxGuiEditbox@@",    ".?AVCPdxGuiGridBox@@",
    ".?AVCPdxGuiGfxTypeTextWidget@@", ".?AVCGameDialog@@"};
uintptr_t g_descriptor[kClassCount] = {};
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
    for (int c = 0; c < kClassCount; c++) {
      const size_t n = std::strlen(kClassNames[c]) + 1;   // with the terminator: "CPdxGuiWindow" is not "CPdxGuiWindowX"
      for (size_t i = 16; i + n <= size; i++) {
        if (begin[i] != '.' || std::memcmp(begin + i, kClassNames[c], n) != 0) continue;
        g_descriptor[c] = reinterpret_cast<uintptr_t>(begin + i) - 16;
        break;
      }
    }
  }
}

// Which of those classes the class with this vtable is or derives from, as bits: read once per vtable from its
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
    for (int c = 0; c < kClassCount; c++)
      if (descriptor == g_descriptor[c]) bits |= 1u << c;
  }
  g_bases.emplace(vptr, bits);
  return bits;
}

// ---- the row set of 1.21.2 (Florin), Steam build 27406151: PE time stamp 6B20FA0C, image size 0701A000 -------------
// Each row was found by the method its line gives: the first ones on 2026-11-18 in 1.21.0, most on 2026-12-08 in
// 1.21.1.1 (with tools/win_match.py's names as the start), each carried to this build by tools/win_rows.py; what it
// could not carry, and the rows the Mac gained since, were read again in this build on 2026-12-20. The fuller evidence
// is in build/windows/found_27406151_A.md .. D.md and build/windows-27144411/ (found_A.md .. found_F.md), which are
// not in the repo (they quote the game's code): the lines here are what a rerun on the next build starts from.
//
// SEVERAL OF THE MAC'S FUNCTIONS DO NOT EXIST ON WINDOWS: the compiler put them inside their callers. For those the
// functions below do what the callers do, from the same members, and are bound in their place.
namespace rows {
constexpr uintptr_t kGuiContext = 0x6a92038;          // data: CPdxGuiContext*   [loaded by (anonymous namespace)::CreatePropertyList @0x40c6450, the function with "%s_categories"]
constexpr uintptr_t kLocalization = 0x6aefa30;        // data: CLocalizationManager::_pInstance   [CGraphicsSettings::UpdateGuiScalingDesc @0x3fac4a0, with "RECOMMENDED_GUI_SCALE"]
constexpr uintptr_t kApplication = 0x6a92008;         // data: the CInterfaceApplication instance   [CScopedGameStateLock::~CScopedGameStateLock @0x3e766b0; its getter, CApplication::AccessInstancePtr, is one instruction, too small to find by its bytes]
constexpr uintptr_t kTooltipHelper = 0x5d4a520;       // data: (anonymous namespace)::TooltipHelper, its array pointer first, the count at +0xc   [STooltipHelper::GetTooltipWidget @0xd54630, the function with "gui/shared/cooltip.gui"; its destructor @0x49270d0 returns at once when the pointer is null]
constexpr uintptr_t kIdler = 0x68e1658;               // data: g_CurrentJominiIdler (CJominiIdler*)   [IsManuallyPaused's delegate @0xbf0600, registered as "IsManuallyPaused"]
constexpr uintptr_t kAudio = 0x6a920b0;               // data: (anonymous namespace)::pAudioContext   [PlaySfxEvent @0xbe77b0, registered under that name]
constexpr uintptr_t kTooltipTag = 0x5d643c8;          // data: (anonymous namespace)::TooltipTag, a string of the game's holding "tooltip"   [its initializer @0x82ce80; CPdxGuiTextWidget::TooltipEvent]
constexpr uintptr_t kGfxMaster = 0x68e1af0;           // data: CGfxMasterContext::_pInstance   [NScreenshotHelper::AddScreenshotTask @0xc92200]
constexpr uintptr_t kCharacters = 0x68d6408;          // data: TPdxRef<CCharacter>::_pDatabase   [the lookup @0x91f9e0]
constexpr uintptr_t kNullCharacter = 0x68d6410;       // data: TPdxNullObject<CCharacter>::_pInstance, a pointer to it   [the lookup @0x91f9e0]
constexpr uintptr_t kGameState = 0x68dfba0;           // data: g_CurrentGameState (CGameState*)   [CProvinceGeographicalRegionTrigger::EvaluateDerived @0x30839e0, vtable slot 25]
constexpr uintptr_t kTitles = 0x6a94298;              // data: TPdxRef<CLandedTitle>::_pDatabase, laid out as the characters'   [CLandedTitle::GetDejureCenter @0x2711f10]
constexpr uintptr_t kArmySpeed = 0x68e0b38;           // data: NDefines::NArmy::MOVEMENT_SPEED   [its registry helper's AddTweakable @0x279f8b0, with the define's name]
constexpr uintptr_t kFleetSpeed = 0x68e0c38;          // data: NDefines::NFleet::FLEET_SPEED   [its AddTweakable @0x27a9430]
constexpr uintptr_t kEmbarkCost = 0x68e0490;          // data: NDefines::NPathFinding::EMBARK_COST   [its AddTweakable @0x27e4de0]
constexpr uintptr_t kDisembarkCost = 0x68e04b0;       // data: NDefines::NPathFinding::DISEMBARK_COST   [its AddTweakable @0x27e5180]
constexpr uintptr_t kRegions = 0x6a946c8;             // data: CAbstractGameDatabase<CGeographicalRegionDatabase>::_pInstance   [its getter @0xa88e30, with "Instance has not been created!"]
constexpr uintptr_t kZoomExtents = 0x5d498b8;         // data: NGraphics::NCamera::TITLE_ZOOM_LEVEL_EXTENTS, a CPdxArray<int>   [its registry helper's GetValueAsAny @0xb4bb80; PanCameraToTitle]
constexpr uintptr_t kZoomByExtent = 0x5d498e8;        // data: NGraphics::NCamera::TITLE_ZOOM_LEVEL_BY_EXTENT, a CPdxArray<int>   [its registry helper's GetValueAsAny @0xb4ba90; PanCameraToTitle]
constexpr uintptr_t kNullUnit = 0x6a946f8;            // data: TPdxNullObject<CUnit>::_pInstance, a pointer to it   [TPdxRef<CUnit>::Lookup @0xaf5090]
constexpr size_t kIdlerPaused = 0x20;                 // CJominiIdler: the player paused   [IsManuallyPaused's delegate @0xbf0600]
constexpr size_t kStateSpeed = 0x70;                  // CGameState: the speed, from 0   [GetCurrentGameSpeed's delegate @0xbf0520]
constexpr size_t kShortcutManager = 0x3e8;            // CPdxGuiContext: CPdxGuiShortcutManager*   [CPdxGuiContext::HandleKeyEvent @0x4084360]
constexpr size_t kRightClickModifiers = 0x6b8, kRightClickCallbacks = 0x478, kRightClickSound = 0x8c8;
                                                      // CPdxGuiButtonBase: what its OnRightClick runs   [CPdxGuiButtonBase::MouseButtonReleaseEvent @0x40ba720]
constexpr size_t kRenderThread = 0x10;                // CGfxMasterContext: its CGfxRenderThread, inside it   [NScreenshotHelper::AddScreenshotTask @0xc92200]
constexpr size_t kListTask = 0x8, kTaskState = 0x18, kStateDone = 0x60;
                                                      // CCharacterSelectionList: its building task; the task's state; how far it is   [the matchmaker's IsBuildingList @0x1501ca0]
constexpr size_t kPickRecipients = 0xd0;              // the title pick windows: the list BuildProvinceTooltip takes, inside them   [CGrantTitlesInteractionWindow's province tooltip, inlined in TooltipCallback @0xb00ed0]
constexpr size_t kAppAudio = 0x968;                   // CInterfaceApplication: CGameAudio*   [CIngameInterfaceHandler::OnRightMouseUp @0xb0a300]
constexpr size_t kAudioEvents = 0x28;                 // CGameAudio: its event descriptions, by EGameAudioEvent   [the same function @0xb0a300]
constexpr size_t kUnitArmy = 0x178, kUnitKind = 0x18; // CUnit: its army's ref; 0 for an army   [CIngameInterfaceHandler::OnRightMouseUp @0xb0a300]
constexpr size_t kCommandValidFor = 0x20, kCommandUnit = 0x24, kCommandProvince = 0x28, kCommandType = 0x2c, kCommandPathfind = 0x30, kCommandGathering = 0x34;
                                                      // CMoveUnitCommand   [its factory @0x2e84d10 and CIngameInterfaceHandler::OnRightMouseUp]
constexpr size_t kCurrentContexts = 0x728;            // the game's thread-local block: the thread's current data contexts   [PdxDataFetchLocalizedData @0x43da3a0, which sets and restores it]
constexpr size_t kWidgetContext = 0xd8;               // CPdxGuiWidget: its context   [CPdxGuiWidget::AdvanceFocus @0x40518e0, vtable slot 4]
constexpr size_t kAppGameRules = 0xa40;               // CInterfaceApplication: CJominiGameRulesGui*   [where the code that calls its constructor stores it: CInterfaceApplication::InitGameRules @0x8e0040]
constexpr size_t kRulesVisible = 0xd0;                // CJominiGameRulesGui: the visible settings array   [the getter @0xd002f0 that the delegate registered as "GetVisibleSettings" calls]
constexpr size_t kTagCallbacks = 0x238, kTagCallbackCount = 0x244, kTagCallbackSize = 0x50, kTagCallable = 0x40;
                                                      // CPdxGuiContext: the tag tooltip callbacks   [the loop inside CPdxGuiTextWidget::TooltipEvent]

void* (*set_focus_widget)(void* context, void* widget, int policy, int reason);   // CPdxGuiContext::SetFocusWidget
uint32_t (*key_hash)(uint32_t seed, const char* key, uint32_t length);            // PMurHash32: the seed unused (always 0); the hash in eax
const char* (*text_find)(const void* map, const uint32_t* hash);                   // the language's map from a key's hash: the entry's text at +0x10, or null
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
// LocalizeStringView is inlined on Windows, and since 1.21.2 so is the language's own lookup
// (SLanguageData::LocalizeStringView): its callers hash the key and look the hash up in the language's map at +0x38;
// the text is the 16 bytes at +0x10 of what the map finds, and not found is {null, 0, flag 1}
// [PdxLocalizeAndReplace @0x43de190, from 0x43de250].
StringView localize(const StringView* key) {
  StringView out{nullptr, 0, 1, {0, 0, 0}};
  const char* lang = static_cast<const char*>(language());
  if (!lang) return out;
  const uint32_t hash = key_hash(0, key->data, static_cast<uint32_t>(key->size));
  if (const char* found = text_find(lang + 0x38, &hash)) std::memcpy(&out, found + 0x10, sizeof out);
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

// ---- what the Mac has as functions and MSVC put inside their callers, or calls with its own register order ----
template <class T>
T member(const void* object, size_t offset) {
  T v{};
  std::memcpy(&v, static_cast<const char*>(object) + offset, sizeof v);
  return v;
}
void* global(uintptr_t rva) { return *reinterpret_cast<void**>(g_base + rva); }

// A free function's string (the room for it comes first).
template <class... P, class... A>
GameString free_string(void* (*fn)(void*, P...), A... args) {
  alignas(8) unsigned char room[32] = {};
  fn(room, args...);
  GameString out = live_string_of(room);
  string_destroy(room);
  return out;
}
TwoStrings two_strings(unsigned char (&room)[64]) {
  TwoStrings out{live_string_of(room), live_string_of(room + 32)};
  string_destroy(room);
  string_destroy(room + 32);
  return out;
}

// The session. The game reads both globals unchecked: it asks only in a game.
bool manually_paused() {
  const void* idler = global(kIdler);
  return idler && member<uint8_t>(idler, kIdlerPaused) != 0;
}
bool (*event_paused)();   // IsPausedByEvent: reads the game state and the application unchecked
bool paused_by_event() { return global(kGameState) && global(kApplication) && event_paused(); }
int game_speed() {
  const void *idler = global(kIdler), *state = global(kGameState);
  return idler && state && member<void*>(idler, 8) ? member<int>(state, kStateSpeed) + 1 : 0;
}

// The widgets' animations, by kind and by name; -1 for none, which the trigger answers with false.
int (*find_animation)(const void* widget, int type);                    // PdxGuiFindAnimation(CPdxGuiWidget const*, EPdxGuiAnimationType)
int (*find_animation_named)(const void* widget, const StringView* name);   // PdxGuiFindAnimation(CPdxGuiWidget const*, CPdxStringView const&)
bool (*trigger_animation)(int id, float speed);                         // PdxGuiTriggerAnimationImpl
bool trigger_state(void* widget, const StringView* name) { return trigger_animation(find_animation_named(widget, name), 1.0f); }

// CPdxGuiButtonBase::OnRightClick, as MouseButtonReleaseEvent has it: the right-click animation, the callbacks, the sound.
void (*mouse_action)(void* button, void* modifier_callbacks, void* callbacks, const uint32_t* modifiers);   // (anonymous namespace)::OnMouseAction
Vec2* (*normalized_position)(Vec2* out, const void* widget);
void (*sound_parameter)(void* sound, const char* name, float value);
void on_right_click(void* button, const uint32_t* modifiers) {
  char* b = static_cast<char*>(button);
  trigger_animation(find_animation(button, 8), 1.0f);
  mouse_action(button, b + kRightClickModifiers, b + kRightClickCallbacks, modifiers);
  void* description = member<void*>(button, kRightClickSound);
  if (!description) return;
  void* sound = (*reinterpret_cast<void* (***)(void*)>(description))[0](description);
  if (!sound) return;
  Vec2 at{};
  normalized_position(&at, button);
  sound_parameter(sound, "Position2D", at.x);
  sound_parameter(sound, "Position2DX", at.x);
  sound_parameter(sound, "Position2DY", at.y);
  (*reinterpret_cast<void (***)(void*)>(sound))[0](sound);   // start
  (*reinterpret_cast<void (***)(void*)>(sound))[2](sound);   // release
}

void* shortcut_manager(void* context) { return member<void*>(context, kShortcutManager); }
struct KeyPress { int key; unsigned modifiers; };
bool (*shortcuts_of)(void* manager, const void* focus, const KeyPress* key);   // what CheckKeyboardShortcuts calls
bool check_shortcuts(void* manager, const void* focus, int key, unsigned modifiers) {
  const KeyPress press{key, modifiers};
  return shortcuts_of(manager, focus, &press);
}

// GetTagForPosition, as CPdxGuiTextWidget::TooltipEvent has it: the tags at the position, the last first; "kind,rest".
Vec2* (*text_position)(const void* text_gfx, Vec2* out, const void* text_data, const Vec2* local);
const void* (*tags_at)(const void* text_data, const Vec2* at);   // a CPdxArray of the game's strings, never null
bool text_tag_at(const void* gfx, const Vec2* local, const GameString* kind, GameString* tag) {
  const char* data = static_cast<const char*>(gfx) + g_table.at.text_gfx_data;
  Vec2 at{};
  text_position(gfx, &at, data, local);
  const void* tags = tags_at(data, &at);
  const auto* strings = member<const unsigned char*>(tags, 0);
  const std::string want = live_string_of(reinterpret_cast<const unsigned char*>(kind));   // a string of the game's
  for (int i = member<int>(tags, 12) - 1; strings && i >= 0; i--) {
    const std::string one = live_string_of(strings + static_cast<size_t>(i) * 32);
    if (one.size() <= want.size() || one[want.size()] != ',' || _strnicmp(one.c_str(), want.c_str(), want.size()) != 0) continue;
    *tag = one.substr(want.size() + 1);
    return true;
  }
  return false;
}
Vec2* (*local_to_screen_raw)(const void* widget, Vec2* out, const Vec2* local);
Vec2 local_to_screen(const void* widget, const Vec2* local) {
  Vec2 out{};
  local_to_screen_raw(widget, &out, local);
  return out;
}

// CGfxMasterContext::QueueRenderTask: its callers hand the task to the render thread inside the context.
void* (*add_task)(void* thread, void* out, const std::function<void()>* task);   // CGfxRenderThread::AddTask
TaskPtr queue_render_task(const std::function<void()>* task) {
  TaskPtr out;
  if (void* master = global(kGfxMaster)) add_task(static_cast<char*>(master) + kRenderThread, &out, task);
  return out;
}

void* audio_instance() { return global(kAudio); }

// The text engine's and the lists' strings.
using LocalizeFn = void* (*)(void* out, const StringView* text, void* callback, const char* scope, const void* const* object);
LocalizeFn localize_character_raw, localize_title_raw, localize_province_raw;
GameString localize_character(const StringView* text, void*, const char* scope, const void* const* object) {
  return free_string(localize_character_raw, text, nullptr, scope, object);
}
GameString localize_title(const StringView* text, void*, const char* scope, const void* const* object) {
  return free_string(localize_title_raw, text, nullptr, scope, object);
}
GameString localize_province(const StringView* text, void*, const char* scope, const void* const* object) {
  return free_string(localize_province_raw, text, nullptr, scope, object);
}

// A widget's data contexts. FetchWidgetAndParentContexts takes its span by a pointer here (the Mac: in two registers).
struct ContextSpan { ContextAndType* data; int32_t size; };
void (*fetch_contexts_raw)(void* widget, const ContextSpan* span);
void fetch_contexts(void* widget, ContextAndType* entries, int count) {
  const ContextSpan span{entries, count};
  fetch_contexts_raw(widget, &span);
}
// SetCurrentContexts is inlined on Windows (DataModelJoinList @0x4222a90, PdxDataFetchLocalizedData): the slot in the
// game's thread-local block, which is the thread's first (the game's code reads entry 0 of the array at gs:[0x58]).
const void* set_current_contexts(const void* array) {
  char* const block = *reinterpret_cast<char**>(__readgsqword(0x58));
  const void** const slot = reinterpret_cast<const void**>(block + kCurrentContexts);
  const void* const previous = *slot;
  *slot = array;
  return previous;
}
void* (*parse_and_localize_raw)(void* out, const StringView* text, const void* pairs, int count, const void* container, void* callback);
GameString parse_and_localize(const StringView* text, const void* pairs, int count, const void* container, void* callback) {
  return free_string(parse_and_localize_raw, text, pairs, count, container, callback);
}
// CCharacterSelectionList::IsBuildingList: there is a task, and it is neither done nor cancelled.
bool is_building(const void* list) {
  const void* task = member<const void*>(list, kListTask);
  if (!task) return false;
  const void* state = member<const void*>(task, kTaskState);
  if (!state) return true;
  const uint32_t done = member<uint32_t>(state, kStateDone);
  return done != 2 && done != 3;
}
void* (*trait_name_raw)(const void* trait, void* out, const void* character);
GameString trait_name(const void* trait, const void* character) {
  alignas(8) unsigned char room[32] = {};
  trait_name_raw(trait, room, character);
  GameString out = live_string_of(room);
  string_destroy(room);
  return out;
}

// The map.
void* (*title_tooltip_raw)(void* out, const void* title);
GameString title_tooltip(const void* title) { return free_string(title_tooltip_raw, title); }
void* (*province_tooltip_raw)(void* out, const void* province, bool, bool, bool);
TwoStrings province_tooltip(const void* province, bool a, bool b, bool c) {
  alignas(8) unsigned char room[64] = {};
  province_tooltip_raw(room, province, a, b, c);
  return two_strings(room);
}
void* (*dejure_center_raw)(const void* title, void* out);
Pixel dejure_center(const void* title) {
  Pixel out;
  dejure_center_raw(title, &out);
  return out;
}
// CCharacter::GetCapitalLocationId: GetCapitalLocation's province (the null one for none), its id when it is real.
const void* (*capital_province)(const void* character);
int capital_location(const void* character) {
  const void* p = capital_province(character);
  return p && member<uint32_t>(p, g_table.at.province_tag) == g_table.at.province_tag_value ? member<int>(p, g_table.at.province_id) : 0;
}
void* (*region_name_raw)(const void* region, void* out);
GameString region_name(const void* region) { return returned_string(region_name_raw, region); }

// The orders. The command's constructor is inlined everywhere; the game's factory makes a whole one on the game's heap,
// so the mod's room holds only the pointer to it: `command` makes it and fills it in, `destroy` gives it back through
// its own deleting destructor.
void* (*new_move_command)();
void (*post_command)(const void* command, uint32_t flags, const char* label);   // NSession::PostCommand, one body for all
void make_command(void* self, int valid_for, uint32_t unit, int province, int type, int pathfind, int gathering) {
  char* c = static_cast<char*>(new_move_command());
  const auto set = [c](size_t offset, auto v) { std::memcpy(c + offset, &v, sizeof v); };
  set(kCommandValidFor, valid_for);
  set(kCommandUnit, unit);
  set(kCommandProvince, province);
  set(kCommandType, type);
  set(kCommandPathfind, pathfind);
  set(kCommandGathering, gathering);
  std::memcpy(self, &c, sizeof c);
}
void post(const void* self, uint32_t flags, const char* label) { post_command(member<const void*>(self, 0), flags, label); }
void destroy_command(void* self) {
  void* c = member<void*>(self, 0);
  (*reinterpret_cast<void* (***)(void*, unsigned)>(c))[0](c, 1);
}
// The order's sound: 4 for an embarked army, 3 for an army, 5 for none.
void* (*army_lookup)(const void* ref);       // TPdxRef<CArmy>::Lookup, never null
bool (*army_embarked)(const void* army);     // CArmy::IsEmbarked
int sound_of(const void* const* const* captures) {
  const void* unit = **captures;
  if (army_embarked(army_lookup(static_cast<const char*>(unit) + kUnitArmy))) return 4;
  return member<int>(unit, kUnitKind) == 0 ? 3 : 5;
}
void* game_audio(void* app) { return member<void*>(app, kAppAudio); }
void (*play_and_release)(void* description);   // NPdxAudio2::CEventDescription::PlayAndRelease
void play(void* audio, int event) {
  if (event == 5) return;
  void* const* descriptions = member<void* const*>(audio, kAudioEvents);
  if (descriptions && descriptions[event]) play_and_release(descriptions[event]);
}
void* (*movement_tooltip_raw)(const void* info, void* out);
TwoStrings movement_tooltip(const void* info) {
  alignas(8) unsigned char room[64] = {};
  movement_tooltip_raw(info, room);
  return two_strings(room);
}
// A CFixedPoint comes back through a pointer here, though it is 8 bytes.
int64_t* (*land_speed_raw)(const void* unit, int64_t* out);
int64_t* (*water_speed_raw)(const void* unit, int64_t* out);
int64_t land_speed(const void* unit) { int64_t v = 0; land_speed_raw(unit, &v); return v; }
int64_t water_speed(const void* unit) { int64_t v = 0; water_speed_raw(unit, &v); return v; }

// The title picks, as the map's hover and click do them: both windows through the same two functions.
const void* (*pick_recipient)(const void* confirmation);
void* (*pick_tooltip)(void* out, const void* province, const void* confirmation, const void* recipients, const void* recipient, bool grant);
                                             // CGrantTitlesInteractionWindow::BuildProvinceTooltip
void (*pick_select)(const void* title, void* confirmation);   // SelectTitleForConfirmationWindow
GameString title_pick(const void* window, const void* province, bool grant) {
  const void* confirmation = member<const void*>(window, g_table.at.pick_confirmation);
  if (!confirmation) return {};
  return free_string(pick_tooltip, province, confirmation, static_cast<const char*>(window) + kPickRecipients, pick_recipient(confirmation), grant);
}
GameString grant_tooltip(const void* window, const void* province) { return title_pick(window, province, true); }
GameString revoke_tooltip(const void* window, const void* province) { return title_pick(window, province, false); }
// The activity planner's destination. A member returning a string: `this`, then the room for it, then the province.
void* (*activity_tooltip_raw)(const void* planner, void* out, const void* province);
GameString activity_tooltip(const void* planner, const void* province) {
  alignas(8) unsigned char room[32] = {};
  activity_tooltip_raw(planner, room, province);
  GameString out = live_string_of(room);
  string_destroy(room);
  return out;
}
// The reason is a string of the game's, which it appends to: an empty one of its kind (nothing used, 15 bytes inline),
// copied out and given back.
bool (*can_select_destination_raw)(const void* planner, const void* province, void* reason);
bool can_select_destination(const void* planner, const void* province, GameString* reason) {
  if (!reason) return can_select_destination_raw(planner, province, nullptr);
  alignas(8) unsigned char room[32] = {};
  room[24] = 15;
  const bool can = can_select_destination_raw(planner, province, room);
  *reason = live_string_of(room);
  string_destroy(room);
  return can;
}
void select_title(void* window, const void* title) {
  if (void* confirmation = member<void*>(window, g_table.at.pick_confirmation)) pick_select(title, confirmation);
}

void* application() { return *reinterpret_cast<void**>(g_base + kApplication); }
void* rules_gui(void* app) { return *reinterpret_cast<void**>(static_cast<char*>(app) + kAppGameRules); }
void* rules_visible(void* gui) { return static_cast<char*>(gui) + kRulesVisible; }
}  // namespace rows

void fill_rows(Table& t) {
  Layout& at = t.at;
  Gui& gui = t.gui;
  gui.get_context = rows::context;
  // CPdxGuiContext
  at.context_root = 0xd0;          // [CPdxGuiContext::FindLayerByName @0x4087ae0, which CPdxGuiFactory::CreateWidget @0x4073550 calls before its
                                   //  "%s layer has not been defined.": it walks the children of what is here. NOT 0xc8, the
                                   //  member before it: that is the default layer, whose children also name it as parent]
  at.context_focus = 0x100;        // [CPdxGuiContext::SetFocusWidget @0x40833f0]
  at.context_data_manager = 0x3d0; // [CPdxGuiContext::UpdateDataProperties @0x408f0b0 and UpdateActiveTooltip]
  at.context_data_tick = 0x464;    // [the same]
  // CPdxGuiWidget
  at.widget_gfx = 0xc8;            // [CPdxGuiWidget::AccessGfxType @0x8dd780, vtable slot 19: a one-line getter]
  at.widget_flags = 0xd0;          // [CPdxGuiWidget::GetWidgetInfo @0x4059300, slot 20: "Enabled: %s" tests bit 2 here]
  at.widget_parent = 0xe8;         // [CPdxGuiWidget::SetParent @0x4058be0; and gui.cpp checks it live at start]
  at.widget_children = 0xf0;       // [CPdxGuiWidget::ParentMoveEvent @0x4053aa0, slot 30: the loop over the children]
  at.widget_child_count = 0xfc;    // [the same]
  at.widget_name = 0x1b8;          // [CPdxGuiWidget::GetWidgetInfo @0x4059300, slot 20: "Name: %s"]
  // A widget's data contexts. An SDataContext is 0x50 bytes here (std::function is 64), and its variant's index is one
  // signed byte, not an int (the visitor @0x409d6c0: movsx of the byte at +0x40).
  at.widget_data = 0xe0;           // [CPdxGuiDataManager::FetchWidgetAndParentContexts @0x409ffc0]
  at.data_contexts = 0xa8;         // [the same @0x409ffc0]
  at.data_context_count = 0xb4;    // [the same @0x409ffc0]
  at.data_parent_override = 0x120; // [the same @0x409ffc0]
  at.data_context_size = 0x50;     // [the same @0x409ffc0: add rcx, 0x50]
  at.data_context_variant = 0x40;  // [the variant's visitor @0x409d6c0]
  at.data_context_type = 0x48;     // [FetchWidgetAndParentContexts @0x409ffc0]
  at.data_context_enabled = 0x4c;  // [the same @0x409ffc0]
  // CPdxAnyDataContainer (0x1a8 bytes), read from its constructor, 0x8ddca0, which adds the two parts of the first
  // number up (+0x18, then +8)
  at.data_container_inline = 0x20;
  at.data_container_capacity = 8;
  at.flag_destroyed = 0x1;         // [ParentMoveEvent, slot 30: a child with this bit is skipped (the inlined SendEvent)]
  at.flag_disabled = 0x2;          // [GetWidgetInfo: "Enabled: %s"]
  at.flag_hidden = 0x8;            // [ParentMoveEvent and AdvanceFocus (slot 4): the hidden test]
  at.flag_mouse_through = 0x20;    // [CPdxGuiWidget::SetAlwaysTransparent @0x40515f0]
  at.slot_get_text = 74;           // [the vtable of CPdxGuiTextWidget beside the Mac's: tools/win_vtable.py]
  // The two drawing classes with a "pressed in" state
  at.toggle_gfx_down = 0x27c;      // [CPdxGuiGfxTypeTogglePushButton::SetProperty @0x8c3770, and its Render]
  at.updown_gfx_down = 0x270;      // [CPdxGuiGfxTypeUpDownFramedPushButton::SetProperty @0x8c35b0, and its Render]
  // A plain push button's picture and an icon's, each a CPdxGuiImageSprite their SetProperty hands what it does not keep
  // to, and the frame it draws (SetFrame is inlined on Windows; GetDebugInfo prints it with "Frame: %d/%d")
  at.push_gfx_sprite = 0x88;       // [CPdxGuiGfxTypePushButton::SetProperty @0x4040fb0]
  at.image_gfx_sprite = 0x50;      // [CPdxGuiGfxTypeImageSprite::SetProperty @0x404c0a0: all but the effects (0x59)]
  at.sprite_frame = 0x94;          // [CPdxGuiImageSprite::GetDebugInfo @0x4044dc0]
  // The constructor (read whole 2026-12-20) stores the textures' allocator, the global CPdxTypedNewDeleteAllocator at
  // 0x5d75380, at +0x10, as the Mac's does.
  at.sprite_allocator = 0x10;      // [CPdxGuiImageSprite's constructor @0x40428f0]
  // The controls
  at.check_checked = 0x918;        // [CPdxGuiCheckButton::SetChecked @0x40b7850]
  at.scroll_value = 0x418;         // [CPdxGuiScrollBar::SetValue @0x4130940]
  at.scroll_min = 0x41c;           // [CPdxGuiScrollBar::SetMinValue @0x4130a20]
  at.scroll_max = 0x420;           // [CPdxGuiScrollBar::SetMaxValue @0x4130a60]
  at.scroll_step = 0x424;          // [CPdxGuiScrollBar::SetStepSize @0x4130aa0]
  at.dropdown_expanded = 0x410;    // [CPdxGuiDropdown::ToggleExpand @0x4133b20]
  at.dropdown_selected = 0x42c;    // [CPdxGuiDropdown::SelectionChangedCallback @0x4133710, slot 71: the second int of the cell at +0x428]
  at.edit_caret = 0x440;           // [CPdxGuiEditbox::SetCursorIndex @0x412e510, slot 75]
  at.grid_columns = 0x424;         // [CPdxGuiGridBox::SetMaxHorizontalSlots @0x4122f60]
  at.grid_in_view_only = 0x41a;    // [CPdxGuiGridBox::GetVisibleSlots @0x4123420: every slot when 0; set only by the constructor's bool]
  // CPdxGuiTooltip (0x58 bytes), as a widget answering a tooltip event fills it in
  at.tooltip_size = 0x58;          // [CPdxGuiTooltipHandler::GetNextToolTip @0x41f1ca0]
  at.tooltip_text = 0x0;           // [the same]
  at.tooltip_text_strings[0] = 0x10;   // [CPdxGuiTooltipText's destructor: three strings of the game's, 32 bytes each]
  at.tooltip_text_strings[1] = 0x30;
  at.tooltip_text_strings[2] = 0x50;
  at.tooltip_widget = 0x18;        // [CPdxGuiTooltipHandler::GetNextToolTip @0x41f1ca0]
  at.tooltip_event_type = 30;      // [CPdxGuiWidget::Event: its jump table sends type 30 to slot 48, TooltipEvent]
  at.focus_reason = 6;             // [what the game's own inlined SetFocus sites pass]
  // The game rules
  at.array_count = 12;             // [CPdxArray<T, int>: seen in every array read here]
  at.pair_rule = 0;                // [CJominiGameRulesGui::CGuiGameRule::Next @0x25be150, and the "GetRule" delegate]
  at.pair_setting = 8;             // [the same, "GetSetting"]
  at.rule_key = 0x18;              // [CGameRule::GetName @0x3c8a0a0]
  at.rule_settings = 0x40;         // [CJominiGameRulesGui::CGuiGameRule::Next @0x25be150]
  at.setting_flags = 0x60;         // [CJominiGameRulesGui::HasRuleWithFlag @0x25be0a0, and HasSettingFlag]
  at.unknown_token = 12;           // [CStaticLexer::FindTok: what it loads for an unknown word]

  // The interface's functions. `this` in rcx, then rdx, r8, r9; a float after `this` in xmm1.
  at_rva(rows::set_focus_widget, 0x40833f0);   // CPdxGuiContext::SetFocusWidget   [the call at the end of CPdxGuiWidget::AdvanceFocus, slot 4]
  at_rva(gui.set_focus_widget, 0x40833f0);
  gui.set_focus = rows::set_focus;             // inlined on Windows: see above
  at_rva(gui.on_click, 0x407de70);              // CPdxGuiButtonBase::OnClick   [called by CPdxGuiButtonBase::Event, slot 13, for event type 0x1d]
  at_rva(gui.scroll_change_start, 0x4132550);   // CPdxGuiScrollBar::TriggerValueChangeStart   [first of the three calls in its MouseWheelEvent]
  at_rva(gui.scroll_set_value, 0x4130900);      // CPdxGuiScrollBar::SetValueInteract   [the second; it jumps to SetValue]
  at_rva(gui.scroll_change_finish, 0x41325f0);  // CPdxGuiScrollBar::TriggerValueChangeFinish   [the third]
  at_rva(gui.dropdown_toggle, 0x4133b20);       // CPdxGuiDropdown::ToggleExpand   [three callers, as on the Mac]
  at_rva(gui.dropdown_item_selected, 0x4133f40);   // CPdxGuiDropdown::ItemSelected   [its address is taken in SetDataModel, as on the Mac]
  at_rva(gui.scroll_to_widget, 0x4126440);      // CPdxGuiScrollArea::ScrollToWidget   [ends in ScrollToRect; two callers, as on the Mac]
  at_rva(gui.event_helper, 0x40834c0);          // CPdxGuiContext::EventHelper   [called by CPdxGuiTooltipHandler::GetNextToolTip with the event it builds]
  at_rva(gui.tooltip_destroy, 0x41f03f0);       // CPdxGuiTooltip::~CPdxGuiTooltip   [every caller of GetNextToolTip calls it on the tooltip]
  at_rva(gui.set_visible, 0x4051200);           // CPdxGuiWidget::SetVisible   [CPdxGuiWidget::TooltipEvent after SetParent; UpdateActiveTooltip]
  at_rva(gui.update_data, 0x409f720);           // CPdxGuiDataManager::UpdateDataProperties   [CPdxGuiContext::UpdateDataProperties, UpdateActiveTooltip]
  at_rva(gui.tooltip_event_vptr, 0x50f7b40);    // the vtable of CPdxGuiTooltipEvent (RTTI): what GetNextToolTip stores in its event
  gui.tag_tooltip = rows::tag_tooltip;         // inlined on Windows: see above
  gui.tooltip_helper = reinterpret_cast<void*>(g_base + rows::kTooltipHelper);
  at_rva(gui.game_atexit, 0x481b818);           // atexit of the C library inside ck3.exe   [what every initializer of a global with a destructor jumps to, the tooltip helper's among them (the two-instruction stub that passes it the destructor @0x49270d0); it calls _onexit and answers 0 or -1]
  at_rva(rows::key_hash, 0x450fb50);           // PMurHash32   [PdxLocalizeAndReplace @0x43de190: rdx the key, r8 its length; pure]
  at_rva(rows::text_find, 0x2f91560);          // the u32-keyed map's Find   [the same; rcx the map, rdx the hash's address; reads only]
  gui.localize = rows::localize;
  t.current_language = rows::current_language;
  t.gui_missing.clear();
  gui.on_right_click = rows::on_right_click;
  at_rva(rows::find_animation, 0x40a29b0);      // PdxGuiFindAnimation(CPdxGuiWidget const*, EPdxGuiAnimationType)   [CPdxGuiButtonBase::OnClick's first call]
  at_rva(rows::find_animation_named, 0x40a28f0);   // PdxGuiFindAnimation(CPdxGuiWidget const*, CPdxStringView const&)   [CPdxGuiDockableContainer::MouseButtonReleaseEvent, with "_mouse_leave"]
  at_rva(rows::trigger_animation, 0x40a2140);   // PdxGuiTriggerAnimationImpl   [CPdxGuiButtonBase::OnClick's second call]
  at_rva(rows::mouse_action, 0x407c150);        // (anonymous namespace)::OnMouseAction   [CPdxGuiButtonBase::OnClick's third call]
  at_rva(rows::normalized_position, 0x41f0250);   // where a widget is on the screen, for its sound   [CPdxGuiButtonBase::MouseButtonReleaseEvent, before "Position2D"]
  at_rva(rows::sound_parameter, 0x41f01b0);     // sets a sound's parameter by name   [the same, "Position2D"]
  gui.trigger_state = rows::trigger_state;
  at_rva(gui.click_tag, 0xd925f0);              // NClickableTag::ClickableTagCallback   [bound by address in CIngameInterfaceHandler::Setup; the view by value goes by pointer, as the compiler does it]
  gui.shortcut_manager = rows::shortcut_manager;
  at_rva(rows::shortcuts_of, 0x40995b0);        // CPdxGuiShortcutManager::CheckShortcuts   [CPdxGuiContext::HandleKeyEvent @0x4084360]
  gui.check_shortcuts = rows::check_shortcuts;
  at_rva(rows::text_position, 0x40ba0e0);       // a text widget's local position as its text's   [CPdxGuiTextWidget::TooltipEvent @0x415f4a0]
  at_rva(rows::tags_at, 0x41d9af0);             // CPdxGuiTextData::GetTagsAtPosition   [the call after it]
  gui.text_tag_at = rows::text_tag_at;
  at_rva(rows::local_to_screen_raw, 0x4050a40);   // CPdxGuiWidget::MapLocalPositionToScreenPosition   [member; the result's room in rdx]
  gui.local_to_screen = rows::local_to_screen;
  gui.map_to_screen = rows::local_to_screen;     // the same function: the Mac binds it twice
  gui.tooltip_tag_kind = reinterpret_cast<const GameString*>(g_base + rows::kTooltipTag);
  at_rva(gui.text_layout, 0x40b95d0);           // CPdxGuiGfxTypeTextWidget::UpdateTextRenderDataIfNeeded   [CPdxGuiGfxTypeTextWidget::Render @0x40b9340]
  // The screenshot (dev only)
  at_rva(rows::add_task, 0x440fb00);            // CGfxRenderThread::AddTask   [NScreenshotHelper::AddScreenshotTask @0xc92200]
  gui.queue_render_task = rows::queue_render_task;
  at_rva(gui.take_screenshot, 0xc92170);        // NScreenshotHelper::TakeScreenshotTask   ["Saved screenshot {}: "]
  at_rva(gui.task_ptr_destroy, 0x954290);       // CPdxPtr<CGfxTask>::~CPdxPtr   [called on AddTask's result @0x8dbe30]

  Rules& rules = t.rules;
  at_rva(rows::rule_name, 0x3c8a0a0);          // CGameRule::GetName   [the only user of "rule_%s"]
  at_rva(rows::setting_name, 0x3c89940);       // CGameRuleSetting::GetName   [the only user of "setting_%s"]
  at_rva(rows::setting_description, 0x3c89a30);   // CGameRuleSetting::GetDescription   [the only user of "setting_%s_desc"]
  at_rva(rows::string_destroy, 0x8a5010);      // the game's string destructor   [what the callers of the three above call on the result]
  rules.interface = rows::application;
  rules.rules_gui = rows::rules_gui;
  rules.visible = rows::rules_visible;
  rules.rule_name = rows::get_rule_name;
  rules.setting_name = rows::get_setting_name;
  rules.setting_description = rows::get_setting_description;
  at_rva(rules.next, 0x25be150);                // CJominiGameRulesGui::CGuiGameRule::Next   [registered under "Next"]
  at_rva(rules.find_token, 0x44e2a90);          // CStaticLexer::FindTok   [the first call of CJominiGameRulesGui::HasRuleWithFlag]
  t.rules_missing.clear();

  // The front end and the views (src/mac/game_binding.cpp says what each is and what was read for it)
  at.app_idler = 0x28;             // [CApplication::UpdateOneFrame @0x3f6aa00]
  at.frontend_idler_gfx = 0x10;    // [CFrontendInterfaceIdler::HandleMessage @0xc92a90]
  at.idler_gfx_handler = 0x8;      // [CFrontendInterfaceIdler::HandleMessage @0xc92a90]
  at.handler_load_view = 0x28;     // [CFrontEndMainView's Continue @0x1bcf440]
  at.load_view_listed = 0xb8;      // [CFrontEndLoadView::CanDoContinue @0x1bd8da0]
  at.view_widget = 0x60;           // [@0x1111a80; CPdxGuiReloadableWidgetBase is at 0 in every view, by RTTI]
  at.frontend_views = 0x10;        // [CFrontEndInterfaceHandler's constructor @0xf74f70: HideAll's loop, inlined]
  at.frontend_view_count = 9;      // [CFrontEndInterfaceHandler's constructor @0xf74f70]
  at.main_view_settings = 0x2f8;   // [CFrontEndMainView::Setup @0x1bceb20]
  at.main_view_account = 0x2f0;    // [CFrontEndMainView::Setup @0x1bceb20]
  at.account_login = 0x20;         // [CAccountStatusWidget's constructor @0x3cd74d0]
  at.pause_menu_settings = 0xe0;   // [CPauseMenu::Setup @0xe43c30]
  at.interface_game_rules = 0xa40;     // [CInterfaceApplication::InitGameRules @0x8e0040]
  at.interface_encyclopedia = 0xa38;   // [CInterfaceApplication::InitEncyclopedia @0x8e3890]
  at.interface_achievements = 0xa28;   // [InitAchievements, inlined @0x8e0040]
  at.achievements_window = 0x8;    // [CJominiAchievementUI's constructor @0x2553790]
  at.mp_view_server_browser = 0xc0;    // [CJominiFrontEndMultiplayerView's constructor, inlined @0xf74f70]
  at.council_potential = 0xf0;     // [CCouncilWindow's constructor @0x120b700: the CPotentialCouncillorWindow constructed there]
  at.handler_mp = 0x58;            // [CIngameInterfaceHandler's constructor @0xaf64f0: a base of the handler here]
  at.mp_lobby = 0x10;              // [CJominiMultiplayerIngameInterfaceHandler's constructor @0x252ddd0]
  at.handler_login = 0x16c10;      // [CIngameInterfaceHandler::Setup @0xaf7e10]
  at.ingame_idler_gfx = 0x10;      // [GetCurrentIngameInterfaceHandlerIfIngame @0xb3a6d0]
  at.ingame_gfx_popups = 0x28;     // [CIngameInterfaceIdlerGfx's constructor @0xb30f70]
  at.frontend_gfx_popups = 0x10;   // [CFrontendInterfaceIdlerGfx's pop-ups @0xcffd60]
  at.popups_events = 0x18;         // [CMessagePopupHandler::SpawnEventWindow @0xcffaa0; NPopups::AddToCurrentHandler @0xcffde0]
  at.popups_splash = 0x10;         // [CMessagePopupHandler::SpawnEventWindow @0xcffaa0]
  at.event_window_widget = 0x70;   // [CEventWindow's constructor @0x1b70d70; CSplashWindow the same, @0xcffaa0]
  at.dialog_widget = 0x70;         // [CGameDialog::Setup @0xd00400; CUpdateable is at 0 in every dialog, by RTTI]
  at.pdx_array_count = 0xc;        // [the pop-up handler's array @0xcffee0]
  // The in-game interface: each view's number read at its store in CIngameInterfaceHandler::Setup @0xaf7e10 (all 185,
  // in order: the Mac's numbers; read again on 1.21.2, each store's class from its own code). The Mac's list, the two
  // test windows left out, with the title picks' two windows.
  at.ingame_views = 0x98;          // (a base the code never spells out: the stores are at it plus the number times 8)
  static constexpr IngameView kWindowViews[] = {
      {"CIntrigueWindow", 0x0}, {"CMilitaryView", 0x1}, {"CMenAtArmsView", 0x2}, {"CMenAtArmsTypeView", 0x3},
      {"CSelectMAAOriginView", 0x4}, {"CSelectTitleTroopAssignmentView", 0x5}, {"CArmyWindow", 0x6},
      {"CHoldingView", 0x7}, {"CCharacterWindow", 0x8}, {"CCharacterFinderWindow", 0x9},
      {"CCharacterInteractionMenuWindow", 0xa}, {"CInteractionConfirmationWindow", 0xb},
      {"CCharacterInteractionNotificationWindow", 0xc}, {"CMarriageInteractionWindow", 0xd},
      {"CMarriageInteractionNotificationWindow", 0xe}, {"CGrantTitlesInteractionWindow", 0xf},
      {"CRevokeTitleInteractionWindow", 0x10}, {"CDeclareWarInteractionWindow", 0x11},
      {"CCallAllyInteractionWindow", 0x12}, {"CCallAllyInteractionNotificationWindow", 0x13},
      {"CInterfereInWarInteractionWindow", 0x14}, {"CInterfereInWarInteractionNotificationWindow", 0x15},
      {"CBlackmailInteractionWindow", 0x16}, {"CCreateClaimantFactionAgainstWindow", 0x17},
      {"CModifySubjectContractInteractionWindow", 0x18}, {"CCouncilTaskInteractionWindow", 0x19},
      {"CCombatWindow", 0x1a}, {"CBattleSummaryWindow", 0x1b}, {"CSiegeWindow", 0x1c}, {"CRaidWindow", 0x1d},
      {"CRallyPointWindow", 0x1e}, {"CPlaceRallyPointView", 0x1f}, {"CFindTitleView", 0x20},
      {"CCharacterChildhoodFocusWindow", 0x21}, {"CCharacterLifestyleWindow", 0x22}, {"CDecisionsView", 0x23},
      {"CDecisionDetailView", 0x24}, {"CTitleViewWindow", 0x25}, {"CWarOverviewWindow", 0x26},
      {"CStruggleWindow", 0x27}, {"CStruggleInvolvementWindow", 0x28}, {"CPauseMenu", 0x29},
      {"CLoadIngameWindow", 0x2a}, {"CSaveGameWindow", 0x2b}, {"CResignConfirmationWindow", 0x2c},
      {"CInFrontTopBar", 0x2d}, {"CSelectCommanderWindow", 0x2e}, {"CTutorialWindow", 0x2f},
      {"CCouncilWindow", 0x30}, {"CConfederationWindow", 0x31}, {"CDynastyHouseView", 0x32},
      {"CDynastyHouseCustomizationWindow", 0x33}, {"CDynastyTreeView", 0x34}, {"CDynastyLegacyWindow", 0x35},
      {"CDynastyCustomizationWindow", 0x36}, {"CDynastyHouseMembersWindow", 0x37}, {"CFactionsWindow", 0x38},
      {"CFaithWindow", 0x3b}, {"CRiteCreationWindow", 0x3c}, {"CFaithConversionWindow", 0x3d},
      {"CCultureWindow", 0x3e}, {"CCultureHybridizationWindow", 0x3f}, {"CCultureDivergenceWindow", 0x40},
      {"CCultureTraditionAdditionWindow", 0x41}, {"CCulturePillarReplacementWindow", 0x42},
      {"CGreatHolyWarWindow", 0x43}, {"CHiredTroopDetailView", 0x44}, {"CLeaseOutBaroniesWindow", 0x45},
      {"COutliner", 0x46}, {"CMyRealmWindow", 0x47}, {"CLawChangeWindow", 0x48},
      {"CWarDeclaredOverviewWindow", 0x49}, {"CWarResultsWindow", 0x4a}, {"CDesignateHeirWindow", 0x4b},
      {"CChangeGHWTargetWindow", 0x4c}, {"CBarbershopWindow", 0x4d}, {"CConcubineInteractionWindow", 0x4e},
      {"CTitleHistoryWindow", 0x4f}, {"CTitleAddLawWindow", 0x50}, {"CTitleCustomizationWindow", 0x51},
      {"CKillListWindow", 0x52}, {"CArtifactKillListWindow", 0x53}, {"CActionItemHandler", 0x54},
      {"CKnightsView", 0x55}, {"CLevyView", 0x56}, {"CTransferVassalInteractionWindow", 0x57},
      {"CSuccessionElectionWindow", 0x58}, {"CCourtWindow", 0x59}, {"CRulerDesignerWindow", 0x5a},
      {"CRoyalCourtWindow", 0x5b}, {"CInventoryView", 0x5c}, {"CReforgeArtifactWindow", 0x5d},
      {"CCourtPositionAppointView", 0x5e}, {"CArtifactDetailsView", 0x5f}, {"CLanguageWindow", 0x61},
      {"CMemoriesWindow", 0x62}, {"CRulerDesignerSaveWindow", 0x63}, {"CRulerDesignerLoadWindow", 0x64},
      {"CActivityPlanner", 0x65}, {"CActivityWindow", 0x66}, {"CActivityListWindow", 0x67},
      {"CActivityListDetailHostView", 0x68}, {"CActivityListDetailInviteView", 0x69},
      {"CActivityLocaleWindow", 0x6a}, {"CActivityGuestListWindow", 0x6b}, {"CActivityIntentSelectionWindow", 0x6c},
      {"CActivityLogWindow", 0x6d}, {"CTravelPlannerWindow", 0x6e}, {"CTravelOptionSelectionWindow", 0x6f},
      {"CTravelRouteEditWindow", 0x70}, {"CAccoladeView", 0x71}, {"CCreateAccoladeView", 0x72},
      {"CAccoladeAttributeSelectionView", 0x73}, {"CDiarchyWindow", 0x74}, {"CManageTaxSlotsWindow", 0x75},
      {"CTaxSlotAppointTaxCollectorWindow", 0x76}, {"CTaxSlotVassalsWindow", 0x77},
      {"CTaxSlotObligationsWindow", 0x78}, {"CTaxSlotAssignVassalWindow", 0x79}, {"CEpidemicsWindow", 0x7a},
      {"CHudTopBar", 0x7b}, {"CMessageFeedHandler", 0x7c}, {"CToastMessageHandler", 0x7d}, {"CMetaInfoWidget", 0x7e},
      {"CHudRulerObjective", 0x7f}, {"CHudBottomBar", 0x80}, {"CHudBottomWidget", 0x81},
      {"CHudSidebarsWidget", 0x82}, {"CLobbyHelperWindow", 0x83}, {"CTimelineWidget", 0x84},
      {"CLegendsWindow", 0x85}, {"CLegendChronicleWindow", 0x86}, {"CLegendCreationWindow", 0x87},
      {"CDomicileWindow", 0x88}, {"CMessageSettingsWindow", 0x89}, {"CMessagePopupWindow", 0x8a},
      {"CHouseAspirationWindow", 0x8b}, {"CHouseRelationHistoryWindow", 0x8c}, {"CTaskContractWindow", 0x8d},
      {"CGovernmentAdministrationWindow", 0x8e}, {"CMoveDomicileWindow", 0x8f},
      {"CSuccessionAppointmentWindow", 0x90}, {"CAdminVassalDetailView", 0x91}, {"CRaidIntentSelectionWindow", 0x93},
      {"CArmyAutomationOptionsView", 0x94}, {"CSituationListWindow", 0x95}, {"CSituationWindow", 0x96},
      {"CTheGreatSteppeWindow", 0x97}, {"CSituationParticipationWindow", 0x98},
      {"CCourtTaskInteractionWindow", 0x99}, {"CSelectRaiseTroopsAtLocationView", 0x9a},
      {"CGreatProjectWindow", 0x9b}, {"CSilkRoadWindow", 0x9c}, {"CPlanGreatProjectView", 0x9d},
      {"CSituationDynasticCycleWindow", 0x9e}, {"CSituationSubRegionWindow", 0x9f},
      {"CSelectGreatProjectLocationView", 0xa0}, {"CBarterWindow", 0xa1}, {"CTreasuryBudgetChangeWindow", 0xa2},
      {"CLedgerWindow", 0xa3}, {"CGeographicalRegionsWindow", 0xa4}, {"CCardinalsWindow", 0xa5},
      {"CTradeWindow", 0xa7}, {"CTradeRoutePlannerWindow", 0xa8}, {"CGovernmentRepublicWindow", 0xa9},
      {"CAssemblyWindow", 0xaa}, {"CTradeMarketWindow", 0xab}, {"CTradeGoodWindow", 0xac},
      {"CTitleSelectorWindow", 0xad}, {"CSituationChristianChurchWindow", 0xae}, {"CHolySiteWindow", 0xaf},
      {"CPersonalBeliefsWindow", 0xb0}, {"CDecsisionApprovalWindow", 0xb1}, {"CVotingSessionResultWindow", 0xb2},
      {"CBuildQueueWindow", 0xb3}, {"CHolySiteCreationWindow", 0xb5}, {"CSelectPuppetWindow", 0xb6},
      {"CLandlessRulerFilterWindow", 0xb7}, {"COrganizationWindow", 0xb8}};
  at.window_views = kWindowViews;
  at.window_view_count = std::size(kWindowViews);
  at.toast_view = 0x7d;
  at.memories_view = 0x62;
  at.toast_count = 0xd4;           // [CToastMessageHandler::DismissMessage @0xde8f30]
  at.memories_descending = 0x11d;  // [CMemoriesWindow's IsListOrderDescending @0x1869840]
  at.character_traits_limit = 0xb68;   // [CCharacterWindow::ToggleExpandedTraits @0x1151280]
  // Texts and grids
  at.widget_size = 0x128;          // [CPdxGuiGfxTypeTextWidget::Render @0x40b9340]
  at.text_gfx_data = 0x278;        // [CPdxGuiGfxTypeTextWidget::Render @0x40b9340]
  at.grid_items = 0x3f8;           // [CPdxGuiGridBox::AccessItem @0x4124180]
  at.grid_item_count = 0x404;      // [CPdxGuiGridBox::AccessItem @0x4124180]
  at.grid_flip = 0x419;            // [CPdxGuiGridBox::AccessItem @0x4124180]
  // The last slot the grid's list fills (read whole 2026-12-20, the Mac's twin): SetForcedMaxSlotsUsed stores it at
  // +0x410 as two ints, swapped when +0x419 is set, sets the byte +0x418, and clamps by the slot limits +0x424 and
  // +0x428; unforced it calls RecalcCurrentMaxSlotsUsed @0x4122c40 (auto-named RemoveAll), which rebuilds +0x410 from
  // the entries built unless +0x418 is set.
  at.grid_max_slot = 0x410;        // [CPdxGuiGridBox::SetForcedMaxSlotsUsed @0x41237f0]
  at.grid_model = 0x438;           // [CPdxGuiGridBox::GetDataModel @0x4123e10]
  // The lists of characters
  at.collection_array = 0xd8;      // [the collection's constructor @0x122dc70]
  at.list_item_list = 0x0;         // [SCharacterListItem::HasOpinionCharacter, the first member]
  at.list_item_character = 0x8;    // [SCharacterListItem::GetOpinionOfOtherCharacter @0x1a75140]
  at.list_item_traits = 0x78;      // [SCharacterListItem::GetTraits' user @0x1a860c0]
  at.list_sorted_items = 0x48;     // [@0x1a837e0]
  at.list_sort_options = 0x98;     // [CCharacterSelectionList::AddSortOption @0x1a76e40]
  at.sort_option_size = 0x28;      // [CCharacterSelectionList::AddSortOption @0x1a76e40]
  at.database_entries = 0x20;      // [TPdxRef<CCharacter>::Lookup @0x91f9e0]
  at.database_count = 0x2c;        // [TPdxRef<CCharacter>::Lookup @0x91f9e0]
  at.database_entry_size = 16;     // (the index scaled, in the same function)
  at.database_entry_object = 0x8;  // [TPdxRef<CCharacter>::Lookup @0x91f9e0]
  at.character_id = 0x18;          // [TPdxRef<CCharacter>::Lookup @0x91f9e0]
  // The map
  at.state_provinces = 0xa0;         // [CProvinceGeographicalRegionTrigger::EvaluateDerived @0x30839e0]
  at.provinces_holder_offset = 0x4118;   // [RunHistorySetup @0x268d3c0: what it adds before it calls VerifyThatProvincesHaveBaronies]
  at.provinces_array = 0x28;         // [CProvinceManager::VerifyThatProvincesHaveBaronies @0x2edab50]
  at.provinces_count = 0x34;         // [the same]
  at.province_tag = 0xb24;           // [CLandedTitle::GetDejureCenter @0x2711f10]
  at.province_tag_value = 0x50726f76;   // [CLandedTitle::GetDejureCenter @0x2711f10]
  at.province_template = 0x8;        // [CLandedTitle::GetDejureCenter @0x2711f10]
  at.province_barony = 0x9c0;        // [CLandedTitle::SetProvince @0x2711260: the inlined SetTitleOneWay]
  at.province_id = 0x10;             // [CProvinceGeographicalRegionTrigger::EvaluateDerived @0x30839e0]
  at.template_centre = 0x10;         // [CLandedTitle::GetDejureCenter @0x2711f10]
  at.template_lake = 0x19;           // [NProvince::GetSpecialProvinceTypeTooltip @0x318db30: "LAKE_PROVINCE_TOOLTIP"]
  at.template_impassable = 0x1c;     // [NProvince::GetSpecialProvinceTypeTooltip @0x318db30]
  at.template_sea = 0x1d;            // [NProvince::GetSpecialProvinceTypeTooltip @0x318db30; GetProvinceTooltip's "SEA_PROVINCE_TOOLTIP"]
  at.template_river = 0x1e;          // [NProvince::GetSpecialProvinceTypeTooltip @0x318db30: "RIVER_PROVINCE_TOOLTIP"]
  at.template_adjacencies = 0x50;    // [CMap::InitAdjacencies @0x26c54a0]
  at.template_adjacency_count = 0x5c;   // [CMap::InitAdjacencies @0x26c54a0]
  at.adjacency_size = 0x30;          // [CMap::InitAdjacencies @0x26c54a0]
  at.adjacency_type = 0x0;           // [-: the first member, written by CMap::InitAdjacencies: 1 for "sea", 3 for "river_large"]
  at.adjacency_province = 0x4;       // [CMap::InitAdjacencies @0x26c54a0]
  at.adjacency_cost = 0x10;          // [CProvinceTemplate::ProcessProvinceNeighbour @0x28ec5b0]
  at.fixed_one = 100000;             // [CProvinceTemplate::ProcessProvinceNeighbour @0x28ec5b0]
  at.title_id = 0x10;                // [CLandedTitle::GetDejureCenter @0x2711f10]
  at.title_tag = 0x14;               // [CLandedTitle::GetDejureCenter @0x2711f10]
  at.title_tag_value = 0x4c616e64;   // [CLandedTitle::GetDejureCenter @0x2711f10]
  at.title_type = 0x50;              // [CLandedTitle::GetProvince @0x2710a20]
  at.title_tier = 0x6c;              // [CLandedTitle::GetProvince @0x2710a20]
  at.title_liege = 0x148;            // [NLandedTitle::GetTitleDejureTooltipWithClickInfo @0x3134470: the title it names as "COA_DE_JURE_TOOLTIP_DE_JURE_TITLE"]
  at.title_vassals = 0x150;          // [CLandedTitle::GetProvince @0x2710a20]
  at.title_vassal_count = 0x15c;     // [CLandedTitle::GetProvince @0x2710a20]
  at.title_capital = 0x124;          // [CLandedTitle::GetDejureCenter @0x2711f10]
  at.title_province = 0x398;         // [CLandedTitle::GetProvince @0x2710a20]
  at.handler_camera = 0x6d0;         // [CIngameInterfaceHandler::PanCameraTo @0xafebf0]
  at.camera_step = 0x744;            // [CJominiCamera::ZoomToStep @0x3e7c000]
  at.regions_array = 0x50;           // [CGeographicalRegionsWindow::UpdateAllRegions @0x19ec2a0]
  at.regions_count = 0x5c;           // [CGeographicalRegionsWindow::UpdateAllRegions @0x19ec2a0]
  at.region_key = 0x18;              // [CGeographicalRegionsWindow::UpdateAllRegions @0x19ec2a0; GetNameNoTooltip @0x11000a0]
  at.region_tag = 0x38;              // [the region a trigger names, looked up @0x205ebc0]
  at.region_tag_value = 0x4744624f;  // [the region a trigger names, looked up @0x205ebc0]
  at.region_provinces = 0xe8;        // [CGeographicalRegion::PostSetup @0x3708fe0: the ids it hands to AddGeographicalRegion]
  at.region_province_count = 0xf4;   // [CGeographicalRegion::PostSetup @0x3708fe0]
  // The selection, the orders and the title picks
  at.handler_gui_mode = 0x60;      // [CIngameInterfaceHandler::OnRightMouseUp @0xb0a300]
  at.plain_map_mode = 3;           // [CGrantTitlesInteractionWindow::Hide @0x12359e0]
  at.handler_selection = 0x740;    // [CIngameInterfaceHandler::OnRightMouseUp @0xb0a300]
  at.selection_items = 0x58;       // [CIngameInterfaceHandler::OnRightMouseUp @0xb0a300]
  at.selection_item_size = 12;     // [CIngameInterfaceHandler::OnRightMouseUp @0xb0a300]
  at.selection_item_unit = 0x4;    // [CIngameInterfaceHandler::OnRightMouseUp @0xb0a300]
  at.unit_location = 0x20;         // [CMoveUnitCommand::CalculateUnitOrderType @0x2e724a0]
  at.handler_movement = 0x16c78;   // [CIngameInterfaceHandler::Update @0xafa8c0]
  at.handler_hovered = 0x70c;      // [CIngameInterfaceHandler::Update @0xafa8c0]
  at.grant_titles_view = 0xf;
  at.revoke_title_view = 0x10;
  at.grant_titles_mode = 6;        // [CGrantTitlesInteractionWindow::Show @0x1235840]
  at.revoke_title_mode = 7;        // [CRevokeTitleInteractionWindow::Show @0x123db30]
  at.pick_confirmation = 0xc8;     // [CGrantTitlesInteractionWindow::Show @0x1235840; CRevokeTitleInteractionWindow::Show @0x123db30]
  at.pick_items = 0x1018;          // [SelectTitleForConfirmationWindow @0x1233200]
  at.pick_item_count = 0x1024;     // [SelectTitleForConfirmationWindow @0x1233200]
  at.pick_item_size = 0x40;        // [SelectTitleForConfirmationWindow @0x1233200]
  at.pick_item_title = 0x24;       // [SelectTitleForConfirmationWindow @0x1233200]
  // The activity planner (read whole 2026-12-21, the Mac's twins; its notes say what each is)
  at.activity_planner_view = 0x65;   // (the views table above: its getter, 0xb1c790, reads the handler's +0x3c0)
  at.activity_planner_mode = 0x10;   // [CIngameInterfaceHandler::OnLeftMouseUp @0xb092c0: the GUI mode in which it asks the planner]
  at.planner_stage = 0x1b18;         // [CActivityPlanner::CanSelectDestination @0x126e1e0: 1 or 2 accepted]
  at.planner_place_stage = 2;        // (LIVE 2026-12-21: Destination Selection)
  at.planner_editing = 0x1b28;       // [CActivityPlanner::SelectDestination @0x126df00]
  at.planner_offered = 0x1ae0;       // [CActivityPlannerMapIcon::ShouldHave, inlined @0x1004820]
  at.planner_offered_count = 0x1aec; // [the same @0x1004820]

  Session& session = t.session;
  session.manually_paused = rows::manually_paused;
  at_rva(rows::event_paused, 0xbd3b20);         // IsPausedByEvent   [registered under that name]
  session.paused_by_event = rows::paused_by_event;
  session.game_speed = rows::game_speed;

  Toasts& toasts = t.toasts;
  at_rva(toasts.ingame_handler, 0xb3a6d0);      // GetCurrentIngameInterfaceHandlerIfIngame   [tests the application's state for 4; 0xb35bb0 is the one that does not]
  toasts.application = rows::application;
  at_rva(toasts.start_delaying, 0xde8ed0);      // CToastMessageHandler::StartDelayingMessage   [registered under that name]
  at_rva(toasts.stop_delaying, 0xde8ee0);       // CToastMessageHandler::StopDelayingMessage   [registered under that name]
  at_rva(toasts.dismiss, 0xde8f30);             // CToastMessageHandler::DismissMessage   [registered under that name]

  TextEngine& text = t.text;
  at_rva(text.lock, 0x3e76580);                 // CScopedGameStateLock::CScopedGameStateLock(EGameStateAccess, char const*)   [0x42 bytes written; NOT 0x3eb1f20, the locking alone]
  at_rva(text.unlock, 0x3e766b0);               // CScopedGameStateLock::~CScopedGameStateLock
  at_rva(rows::localize_character_raw, 0xb1feb0);   // PdxDataLocalizeEx<char const(&)[10], CCharacter const*&>   [the one whose scope name is an argument]
  at_rva(rows::localize_title_raw, 0xc15ae0);   // PdxDataLocalizeEx<char const(&)[6], CLandedTitle const*&>   [the same]
  at_rva(rows::localize_province_raw, 0x8d4480);   // PdxDataLocalizeEx<char const(&)[9], CProvince const*&>   [the same]
  text.localize_character = rows::localize_character;

  // An expression in a widget's data contexts (read whole 2026-12-21, the Mac's twins; its notes say how each is called).
  Contexts& contexts = t.contexts;
  at_rva(rows::fetch_contexts_raw, 0x409ffc0);      // CPdxGuiDataManager::FetchWidgetAndParentContexts   [rcx the widget, rdx the span; its three callers are the Mac's three, the drag and drop helpers]
  at_rva(rows::parse_and_localize_raw, 0x439cd60);  // PdxDataParseAndLocalize   [GetRaiseAllTooltip @0xd9b890 calls it with "TT_RAISE_ALL"; rcx the string's room]
  contexts.fetch = rows::fetch_contexts;
  contexts.set_current = rows::set_current_contexts;
  contexts.localize = rows::parse_and_localize;

  CharacterLists& lists = t.lists;
  at_rva(lists.collection_vtable, 0x4bbe9a0);   // the vtable of ?$CPdxGuiDataModelCollection@AEAV?$CPdxArray@PEAUSCharacterListItem@@H@@PEAUSCharacterListItem@@ (RTTI: the one over CPdxArray<SCharacterListItem*, int>&)
  at_rva(lists.database, rows::kCharacters);
  lists.null_character = reinterpret_cast<const void*>(g_base + rows::kNullCharacter);
  lists.is_building = rows::is_building;
  at_rva(lists.opinion, 0x1a75140);             // SCharacterListItem::GetOpinionOfOtherCharacter
  at_rva(lists.has_opinion, 0x1a75280);         // SCharacterListItem::HasOpinionCharacter
  at_rva(rows::trait_name_raw, 0x36b5880);      // CTrait::GetNameNoTooltip   [member; the result's room in rdx]
  lists.trait_name = rows::trait_name;

  t.audio.instance = rows::audio_instance;
  at_rva(t.audio.play_event, 0xbe77b0);         // PlaySfxEvent   [registered under that name]

  Map& map = t.map;
  at_rva(map.game_state, rows::kGameState);
  at_rva(map.title_database, rows::kTitles);
  at_rva(map.army_speed, rows::kArmySpeed);
  at_rva(map.fleet_speed, rows::kFleetSpeed);
  at_rva(map.embark_cost, rows::kEmbarkCost);
  at_rva(map.disembark_cost, rows::kDisembarkCost);
  map.localize_title = rows::localize_title;
  map.localize_province = rows::localize_province;
  at_rva(rows::title_tooltip_raw, 0x3134420);   // NLandedTitle::GetTitleDejureTooltip   [calls the one with "COA_DE_JURE_TOOLTIP_TITLE"]
  map.title_tooltip = rows::title_tooltip;
  at_rva(rows::province_tooltip_raw, 0xdee720);   // NProvinceInterface::GetProvinceTooltip   [TooltipCallback @0xb00ed0 and BuildMovementTooltip; NOT 0xdebe60, its land half]
  map.province_tooltip = rows::province_tooltip;
  at_rva(rows::dejure_center_raw, 0x2711f10);   // CLandedTitle::GetDejureCenter   [member; the result's room in rdx]
  map.dejure_center = rows::dejure_center;
  at_rva(map.local_player, 0x12faba0);          // (anonymous namespace)::GetLocalPlayer   [registered as "GetPlayer"]
  at_rva(rows::capital_province, 0x2db5480);    // CCharacter::GetCapitalLocation   [CCourtSceneManager::CalcDefaultSettings @0xc62e00]
  map.capital_location = rows::capital_location;
  at_rva(map.pan_to, 0xafebf0);                 // CIngameInterfaceHandler::PanCameraTo   [PanCameraToTitle ends in it]
  at_rva(map.pan_to_title, 0xafed50);           // CIngameInterfaceHandler::PanCameraToTitle   [CPanCameraToTitleEffect::ExecuteDerived @0xa72a30]
  at_rva(map.zoom_to_step, 0x3e7c000);          // CJominiCamera::ZoomToStep   [CIngameInterfaceHandler::Setup calls it]
  at_rva(map.region_database, rows::kRegions);
  at_rva(rows::region_name_raw, 0x11000a0);     // CGeographicalRegion::GetNameNoTooltip   [CGeographicalRegion::GetName @0x3739d90; one body for every class with its key at the same place]
  map.region_name = rows::region_name;
  map.zoom_extents = reinterpret_cast<const void*>(g_base + rows::kZoomExtents);
  map.zoom_by_extent = reinterpret_cast<const void*>(g_base + rows::kZoomByExtent);

  Orders& orders = t.orders;                    // all from CIngameInterfaceHandler::OnRightMouseUp @0xb0a300, read whole
  at_rva(orders.unit_lookup, 0xaf5090);         // TPdxRef<CUnit>::Lookup
  at_rva(orders.null_unit, rows::kNullUnit);
  at_rva(orders.companion_ai, 0x28a2f60);       // CUnit::IsControlledByCompanionAI   [OnRightMouseUp @0xb0a300; since 1.21.2 it asks CCharacter::HasCompanionAIModule, as the Mac's does]
  at_rva(orders.order_type, 0x2e724a0);         // CMoveUnitCommand::CalculateUnitOrderType
  at_rva(orders.can_move, 0x28a1270);           // CUnit::CanGetMoveOrder
  at_rva(rows::new_move_command, 0x2e84d10);    // the factory of CMoveUnitCommand: new, with its defaults
  orders.command = rows::make_command;
  at_rva(rows::post_command, 0xa53980);         // NSession::PostCommand, one body for every command (it clones the command through its vtable)
  orders.post = rows::post;
  orders.destroy = rows::destroy_command;
  at_rva(rows::army_lookup, 0xae3f30);          // TPdxRef<CArmy>::Lookup
  at_rva(rows::army_embarked, 0x2916e30);       // CArmy::IsEmbarked
  orders.sound_of = rows::sound_of;
  orders.game_audio = rows::game_audio;
  at_rva(rows::play_and_release, 0x4358070);    // NPdxAudio2::CEventDescription::PlayAndRelease
  orders.play = rows::play;
  at_rva(orders.calc_movement, 0xd3a8e0);       // SSelectedMovementInfo::CalcForProvince   [CIngameInterfaceHandler::Update @0xafa8c0]
  at_rva(rows::movement_tooltip_raw, 0xd3aff0);   // SSelectedMovementInfo::BuildMovementTooltip   [its strings; member, the result's room in rdx]
  orders.movement_tooltip = rows::movement_tooltip;
  at_rva(rows::land_speed_raw, 0x289f8b0);      // CUnit::GetLandSpeed   [CPathfinder's constructor @0x2a83570; the result's room in rdx]
  orders.land_speed = rows::land_speed;
  at_rva(rows::water_speed_raw, 0x289fc00);     // CUnit::GetWaterSpeed   [the same]
  orders.water_speed = rows::water_speed;

  TitlePicks& picks = t.picks;
  at_rva(rows::pick_recipient, 0x11cd7c0);      // the confirmation window's recipient   [TooltipCallback @0xb00ed0]
  at_rva(rows::pick_tooltip, 0x1234470);        // CGrantTitlesInteractionWindow::BuildProvinceTooltip   [its strings; static, the result's room in rcx]
  at_rva(rows::pick_select, 0x1233200);         // SelectTitleForConfirmationWindow   [static: the title, the confirmation window]
  at_rva(rows::activity_tooltip_raw, 0x126eba0);        // CActivityPlanner::GetProvinceTooltip   [its strings]
  at_rva(rows::can_select_destination_raw, 0x126e1e0);  // CActivityPlanner::CanSelectDestination   [its strings]
  at_rva(t.activity.select, 0x126df00);                 // CActivityPlanner::SelectDestination   [OnLeftMouseUp @0xb092c0, after CanSelectDestination]
  t.activity.tooltip = rows::activity_tooltip;
  t.activity.can_select = rows::can_select_destination;
  picks.grant_tooltip = rows::grant_tooltip;
  picks.revoke_tooltip = rows::revoke_tooltip;
  picks.grant_select = picks.revoke_select = rows::select_title;
  t.text_missing.clear();
  t.contexts_missing.clear();
  t.activity_missing.clear();
  t.toasts_missing.clear();
  t.lists_missing.clear();
  t.audio_missing.clear();
  t.map_missing.clear();
  t.orders_missing.clear();
  t.picks_missing.clear();

  // SDL 2.26.5, linked into the game: the functions' own bodies (SDL's dynamic-API layer is compiled in, and only
  // SDL_PushEvent kept its public stub).
  Sdl& sdl = t.sdl;
  at_rva(sdl.get_event_filter, 0x47233b0);      // SDL_GetEventFilter   [copies SDL_EventOK under the watchers lock]
  at_rva(sdl.set_event_filter, 0x4724e50);      // SDL_SetEventFilter   [writes SDL_EventOK, then SDL_FlushEvents]
  at_rva(sdl.push_event, 0x4724b10);            // SDL_PushEvent   [a caller of SDL_PeepEventsInternal, found by "Couldn't lock event queue"]
  at_rva(sdl.ticks, 0x4755170);                 // SDL_GetTicks   [the first call in SDL_PushEvent]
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

// The language on a build with no rows, for the one line the mod then says: the game's own settings file in the player's
// documents, `"language"={ version=0 value="l_english" }`. Read once; nothing of the running game is touched. Null when
// it cannot be read (the line is then in English).
const char* settings_language() {
  static const std::string language = [] {
    wchar_t* documents = nullptr;
    std::string text;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &documents))) {
      std::ifstream f(std::wstring(documents) + L"\\Paradox Interactive\\Crusader Kings III\\pdx_settings.txt");
      std::stringstream all;
      all << f.rdbuf();
      text = all.str();
    }
    CoTaskMemFree(documents);
    const size_t at = text.find("\"language\"");
    const size_t end = at == std::string::npos ? at : text.find('}', at);
    const size_t from = at == std::string::npos ? at : text.find("value=\"", at);
    if (from == std::string::npos || from > end) return std::string();
    const size_t open = from + 7, close = text.find('"', open);
    return close == std::string::npos ? std::string() : text.substr(open, close - open);
  }();
  return language.empty() ? nullptr : language.c_str();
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
  for (int c = 0; c < kClassCount; c++)
    if (!g_descriptor[c]) unnamed += std::string(unnamed.empty() ? "" : ", ") + kClassNames[c];
  g_table.gui_missing = g_table.rules_missing = g_table.sdl_missing = g_table.text_missing = g_table.contexts_missing = g_table.activity_missing = g_table.toasts_missing =
      g_table.lists_missing = g_table.audio_missing = g_table.map_missing = g_table.orders_missing = g_table.picks_missing = "no row set for this build of the game";
  g_table.current_language = settings_language;
  // (CK3ACCESS_TEST_UNKNOWN_BUILD, dev: what a build with no rows does)
  if (!platform::has_env("CK3ACCESS_TEST_UNKNOWN_BUILD") && nt->FileHeader.TimeDateStamp == 0x6B20FA0C && nt->OptionalHeader.SizeOfImage == 0x0701A000) fill_rows(g_table);
  if (!unnamed.empty()) g_table.gui_missing += (g_table.gui_missing.empty() ? "" : "; ") + ("classes not found by name: " + unnamed);
}

namespace {
bool has_base(const void* object, int c) {
  if (!object) return false;
  uintptr_t vptr;
  std::memcpy(&vptr, object, sizeof vptr);
  if (vptr < g_base || vptr >= g_base + g_size) return false;
  return (bases_of(vptr) >> c) & 1u;
}
}  // namespace

bool is_text_gfx(const void* gfx) { return has_base(gfx, kTextGfx); }
bool is_dialog(const void* updateable) { return has_base(updateable, kGameDialog); }
bool is_a(const void* widget, Class c) { return has_base(widget, static_cast<int>(c)); }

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

std::optional<size_t> gfx_sprite(const void* gfx) {
  const char* key = class_key(gfx);
  if (!key) return std::nullopt;
  if (!std::strcmp(key, ".?AVCPdxGuiGfxTypePushButton@@")) return g_table.at.push_gfx_sprite;
  if (!std::strcmp(key, ".?AVCPdxGuiGfxTypeImageSprite@@")) return g_table.at.image_gfx_sprite;
  return std::nullopt;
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
// The position (two floats at +0x18) is what CPdxGuiTextWidget::TooltipEvent @0x415f4a0 looks for a link at.
void make_tooltip_event(unsigned char* event, unsigned char* tooltip, float x, float y) {
  struct TooltipEvent {
    void* vptr;
    uint32_t zero, pad;
    uint32_t type;
    uint8_t flag, pad2[3];  // 1
    float x, y;
    void* tooltip;
  };
  static_assert(sizeof(TooltipEvent) == 0x28 && sizeof(TooltipEvent) <= kTooltipEventRoom);
  const TooltipEvent e{g_table.gui.tooltip_event_vptr, 0, 0, static_cast<uint32_t>(g_table.at.tooltip_event_type), 1, {}, x, y, tooltip};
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
