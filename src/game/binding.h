#pragma once
// THE GAME BINDING: every fact about the game's insides that differs by platform or by game build, in one table.
//
// docs/platforms.md sorts what the mod knows about the game into three kinds, and this header is where they part:
//   1. A NAME ("the function CPdxGuiContext::SetFocusWidget", "the member that holds a widget's children"): the
//      same on every platform and across patches. The rest of src/game is written against the names below and
//      holds no address, no offset and no symbol spelling.
//   2. A RESOLVED LOCATION (that function's address, that member's offset, a vtable slot's number): per platform
//      AND per game build. Filled in by bind(), which one file per platform implements: src/mac/game_binding.cpp
//      resolves functions from the Mac binary's own symbol table and carries the arm64 1.21.0 offsets, each with
//      the game function it was read from (tools/layout_check.py checks them against the binary); the Windows
//      file will carry one row set per supported build.
//   3. A LAYOUT CONVENTION (how the game stores a string, how a class is told from another): per platform,
//      constant across patches. The functions at the bottom.
//
// Adding something the mod needs from the game: a field here, a line in each platform's file, and for a Mac-only
// addition an item in docs/windows-todo.md. Game thread only, like everything in src/game.
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

struct Services;

namespace ck3::game::binding {

// The game's own string class (CString, CUTF8String) is the standard library's string of the compiler the game
// was built with, and the mod is built with that same compiler and library on each platform (clang and libc++ on
// the Mac, MSVC on Windows): a game function that takes or returns one can be called with std::string.
using GameString = std::string;

// CPdxStringView: a pointer, a 32-bit length and a flag byte   [CGameRuleSetting::GetName builds one for a key]
struct StringView { const char* data; int32_t size; uint8_t flag; uint8_t pad[3]; };

// CPdxPtr<CGfxTask>, returned BY VALUE by QueueRenderTask: a class with a destructor comes back through a buffer
// of the caller's on both platforms, so the type must have one. The destructor is the game's own.
struct TaskPtr {
  void* task = nullptr;
  TaskPtr() = default;
  TaskPtr(const TaskPtr&) = delete;
  TaskPtr(TaskPtr&& from) noexcept : task(from.task) { from.task = nullptr; }
  ~TaskPtr();
};

// CVector<float, 2>: two floats; returned by value in s0 and s1 on arm64 (a homogeneous float aggregate).
struct Vec2 { float x, y; };

// ---- 1 and 2: the game's functions, by what they are --------------------------------------------------------------
// The interface. `get_context` or the GUI layer is off; each of the others that is null takes one ability away and
// nothing else (no click, no tooltip, no typing ...): gui.cpp checks before every call. The Mac's binding treats
// any of them missing as the whole layer missing; the Windows one is filled in as its functions are found.
struct Gui {
  void* (*get_context)() = nullptr;                                       // PdxTools::GetGuiContext()
  void (*on_click)(void* button, const uint32_t* modifiers) = nullptr;    // CPdxGuiButtonBase::OnClick(SKeyModifiers const&)
  // May be null: no right-click then.
  void (*on_right_click)(void* button, const uint32_t* modifiers) = nullptr;   // CPdxGuiButtonBase::OnRightClick
  Vec2 (*map_to_screen)(const void* widget, const Vec2* local) = nullptr;     // CPdxGuiWidget::MapLocalPositionToScreenPosition
  void (*set_focus)(void* widget, int reason) = nullptr;                  // CPdxGuiWidget::SetFocus(EFocusReason)
  void (*set_focus_widget)(void* context, void* widget, int policy, int reason) = nullptr;   // CPdxGuiContext::SetFocusWidget
  StringView (*localize)(const StringView* key) = nullptr;                // LocalizeStringView(CPdxStringView const&)
  void (*scroll_change_start)(void* bar) = nullptr;                       // CPdxGuiScrollBar::TriggerValueChangeStart()
  void (*scroll_set_value)(void* bar, float value) = nullptr;             // CPdxGuiScrollBar::SetValueInteract(float)
  void (*scroll_change_finish)(void* bar) = nullptr;                      // CPdxGuiScrollBar::TriggerValueChangeFinish()
  void (*dropdown_toggle)(void* dropdown) = nullptr;                      // CPdxGuiDropdown::ToggleExpand()
  void (*dropdown_item_selected)(void* dropdown, const void* row, const int* cell) = nullptr;   // CPdxGuiDropdown::ItemSelected
  void (*scroll_to_widget)(void* area, const void* target, const float* margin) = nullptr;      // CPdxGuiScrollArea::ScrollToWidget
  bool (*tag_tooltip)(void* context, void* text_widget, void* event, const GameString* tag) = nullptr;   // CPdxGuiContext::CallTagTooltipCallbacks
  void (*set_visible)(void* widget, bool visible, bool animate) = nullptr;    // CPdxGuiWidget::SetVisible(bool, bool)
  void (*update_data)(void* manager, void* widget, unsigned short tick) = nullptr;   // CPdxGuiDataManager::UpdateDataProperties
  void (*tooltip_destroy)(void* tooltip) = nullptr;                       // CPdxGuiTooltip::~CPdxGuiTooltip()
  void* (*event_helper)(void* context, void* from, void* at, void* event) = nullptr;   // CPdxGuiContext::EventHelper
  void* tooltip_event_vptr = nullptr;       // what a CPdxGuiTooltipEvent's first word must be
  // The game's keyboard shortcuts run by the mod (game::run_shortcut). May be null: the mod then cannot.
  void* (*shortcut_manager)(void* context) = nullptr;                     // PdxGuiAccessShortcutManager(GuiContextGUI*)
  bool (*check_shortcuts)(void* manager, const void* focus, int key_code, unsigned modifiers) = nullptr;
                                            // CPdxGuiShortcutManager::CheckKeyboardShortcuts(CPdxGuiWidget const*, EPdxKeyCode, unsigned)
  // The links of a text's own format (`#tooltip:KEY ...#!`), which only a tooltip asked AT THE WORD answers
  // (game::format_link_tooltip). May be null: those links are then not followed.
  bool (*text_tag_at)(const void* text_gfx, const Vec2* local, const GameString* kind, GameString* tag) = nullptr;
                                            // CPdxGuiGfxTypeTextWidget::GetTagForPosition(CVector<float,2> const&, CString const&, CString&) const
  Vec2 (*local_to_screen)(const void* widget, const Vec2* local) = nullptr;   // CPdxGuiWidget::MapLocalPositionToScreenPosition
  const GameString* tooltip_tag_kind = nullptr;   // (anonymous namespace)::TooltipTag: the kind of tag a tooltip asks for
  // Lays a text out as drawing it would (a text filled in but not drawn yet has no layout to find a link in).
  void (*text_layout)(void* text_gfx, void* text_data, const void* text, const Vec2* size) = nullptr;
                                            // CPdxGuiGfxTypeTextWidget::UpdateTextRenderDataIfNeeded
  // The global whose destructor hangs the game on exit (gui.cpp, init): `(anonymous namespace)::TooltipHelper`.
  // Null where it was not found; the exit then is the game's own.
  void* tooltip_helper = nullptr;
  // A widget's named state run as the game runs it (`state = { name = _mouse_hierarchy_enter ... }`), its on_finish
  // included: what the mouse does to a part the game shows only on hover. May be null: such parts stay hidden.
  bool (*trigger_state)(void* widget, const StringView* name) = nullptr;   // CPdxGuiWidget::TriggerAnimation
  // NClickableTag::ClickableTagCallback(CPdxGuiTextWidget*, CPdxGuiMouseEvent*, CPdxStringView): what a click on a
  // text's `ONCLICK:` words does (in a game only); the view passed by value
  bool (*click_tag)(void* text, void* mouse_event, StringView tag) = nullptr;
  void* game_atexit = nullptr;       // Windows: the game's own `atexit` (host.h, zero_at_exit); null on the Mac
  // Dev only, may be null: the game's own screenshot.
  TaskPtr (*queue_render_task)(const std::function<void()>* task) = nullptr;   // CGfxMasterContext::QueueRenderTask
  void (*take_screenshot)(const GameString* path) = nullptr;              // NScreenshotHelper::TakeScreenshotTask
  void (*task_ptr_destroy)(void* task_ptr) = nullptr;                     // CPdxPtr<CGfxTask>::~CPdxPtr()
};

// The Game Rules window's data. All of these or game/rules.h is off (the fallback reads the window).
struct Rules {
  void* (*interface)() = nullptr;                          // CInterfaceApplication::AccessInterfaceInstancePtr()
  void* (*rules_gui)(void* interface) = nullptr;           // CInterfaceApplication::AccessGameRules()
  void* (*visible)(void* rules_gui) = nullptr;             // CJominiGameRulesGui::AccessVisibleSettings()
  GameString (*rule_name)(const void* rule) = nullptr;     // CGameRule::GetName() const
  GameString (*setting_name)(const void* setting) = nullptr;          // CGameRuleSetting::GetName() const
  GameString (*setting_description)(const void* setting) = nullptr;   // CGameRuleSetting::GetDescription() const
  void (*next)(void* pair) = nullptr;                      // CJominiGameRulesGui::CGuiGameRule::Next()
  int (*find_token)(const StringView* word) = nullptr;     // CStaticLexer::FindTok(CPdxStringView const&)
};

// The game being played, as its interface asks it. Each may be null: that one reading is then not made.
struct Session {
  bool (*manually_paused)() = nullptr;    // IsManuallyPaused(): the player paused
  bool (*paused_by_event)() = nullptr;    // IsPausedByEvent(): an event (or a message set to) paused
  int (*game_speed)() = nullptr;          // GetCurrentGameSpeed(): 1 (slowest) to 5, 0 with no game
};

// The toasts: the in-game interface's toast handler, held and dismissed the way its own toast does. All of these or
// game/toasts.h is off (the toast then hides itself after the game's 11 seconds).
struct Toasts {
  void* (*ingame_handler)() = nullptr;          // GetCurrentIngameInterfaceHandlerIfIngame(): call through ingame_handler()
  void* (*application)() = nullptr;             // CApplication::AccessInstancePtr()
  void (*start_delaying)(void* toasts) = nullptr;   // CToastMessageHandler::StartDelayingMessage()
  void (*stop_delaying)(void* toasts) = nullptr;    // CToastMessageHandler::StopDelayingMessage()
  void (*dismiss)(void* toasts) = nullptr;          // CToastMessageHandler::DismissMessage()
};

// The lists of characters the game's windows show (a court, a marriage's candidates, Find Character): the data behind
// a grid whose data model is the list's sorted entries (CCharacterSelectionList::GetList), read whole while the grid
// builds widgets only for the few in view. All of these or game/character_list.h answers nothing.
struct CharacterLists {
  const void* collection_vtable = nullptr;    // vtable for CPdxGuiDataModelCollection<CPdxArray<SCharacterListItem*, int>&,
                                              //   SCharacterListItem*>: the one data model read
  const void* const* database = nullptr;      // TPdxRef<CCharacter>::_pDatabase: where a character's id leads
  const void* null_character = nullptr;       // TPdxNullObject<CCharacter>::_pInstance (a pointer to it)
  bool (*is_building)(const void* list) = nullptr;               // CCharacterSelectionList::IsBuildingList() const
  int (*opinion)(const void* item) = nullptr;                    // SCharacterListItem::GetOpinionOfOtherCharacter() const
  bool (*has_opinion)(const void* item) = nullptr;               // SCharacterListItem::HasOpinionCharacter() const
  GameString (*trait_name)(const void* trait, const void* character) = nullptr;   // CTrait::GetNameNoTooltip(CCharacter const*) const
};

// The game's text engine (the .gui language: "[GetPlayer.GetFullNameNoTooltip]"), run under the game-state lock.
// All three or game/text.h answers nothing.
struct TextEngine {
  void (*lock)(void* self, int access, const char* label) = nullptr;   // CScopedGameStateLock C1(EGameStateAccess, char const*)
  void (*unlock)(void* self) = nullptr;                                // CScopedGameStateLock D1
  // PdxDataLocalizeEx<char const(&)[10], CCharacter const*&>: `text` evaluated with CHARACTER bound to *character
  GameString (*localize_character)(const StringView* text, void* callback, const char* scope,
                                   const void* const* character) = nullptr;
};
inline constexpr size_t kGameStateLockRoom = 0x48;

// An expression evaluated in ONE WIDGET'S data contexts (game/text.h evaluate_in): the contexts the widget and its
// ancestors hold, resolved by the engine, made the thread's "current contexts" for one localization, as the engine's
// own DataModelJoinList does. Under the game-state lock, main thread. All three or evaluate_in answers nothing.
struct ContextAndType {   // SPdxDataContextAndType
  const void* object;
  int32_t type;           // the data type's index
  uint8_t is_const;
  uint8_t pad[3];
};
struct ContextArray {     // CPdxArray<SPdxDataContextAndType, int>, as the readers of the current contexts read it
  ContextAndType* data;
  int32_t capacity;
  int32_t size;
  void* allocator;
};
struct Contexts {
  // CPdxGuiDataManager::FetchWidgetAndParentContexts(CPdxGuiWidget*, CPdxSpan<SPdxDataContextAndType>): static, x0
  // the widget, x1 and w2 the span; fills each entry whose object is null from the nearest widget up the chain with
  // an enabled context of that type (getters called); returns nothing
  void (*fetch)(void* widget, ContextAndType* entries, int count) = nullptr;
  // SetCurrentContexts(CPdxArray<SPdxDataContextAndType, int> const*): static; the thread's current contexts set,
  // the previous returned
  const void* (*set_current)(const void* array) = nullptr;
  // PdxDataParseAndLocalize(CPdxStringView const&, CPdxDataLocalizeKeyValuePair const*, int, CPdxAnyDataContainer
  // const&, CPdxDataFactoryMissingStatementCallback*): static; the CString through x8; merges the current contexts
  GameString (*localize)(const StringView* text, const void* pairs, int count, const void* container,
                         void* callback) = nullptr;
};
// An empty CPdxAnyDataContainer, as the game makes one on its stack (GetRaiseAllTooltip): room for it (the Mac's is
// 0x168 bytes, Windows' 0x1a8: the larger serves both), its data pointer at +0 pointing at its inline room
// (at.data_container_inline), its capacity at +8, its size (0) at +0xc
inline constexpr size_t kDataContainerRoom = 0x1a8;

// The game's sounds, played as the .gui's own `PlaySfxEvent( 'event:/...' )` plays one. Both or game/audio.h plays
// nothing.
struct Audio {
  void* (*instance)() = nullptr;                      // NPdxAudio2::CPdxAudio2::AccessInstance(): null before audio exists
  void (*play_event)(const GameString* path) = nullptr;   // PlaySfxEvent(CString const&) (a static function of the game's)
};

// The map: provinces, the de jure tree, the camera (game/map.h). Under the game-state lock (TextEngine's), main
// thread. All of these or game/map.h answers nothing.
// A CPixel as these functions take and give it: two ints, a class the game copies by hand, so it travels by pointer
// and comes back through the caller's buffer (the destructor makes the compiler call it that way too).
struct Pixel {
  int32_t x = 0, y = 0;
  Pixel() = default;
  Pixel(int32_t px, int32_t py) : x(px), y(py) {}
  Pixel(const Pixel&) = default;
  ~Pixel() {}
};
struct TwoStrings { GameString text, hint; };
struct Map {
  void* const* game_state = nullptr;          // g_CurrentGameState (CGameState*)
  const void* const* title_database = nullptr;   // TPdxRef<CLandedTitle>::_pDatabase
  const int64_t* army_speed = nullptr;        // NDefines::NArmy::MOVEMENT_SPEED (CFixedPoint)
  const int64_t* fleet_speed = nullptr;       // NDefines::NFleet::FLEET_SPEED
  const int64_t* embark_cost = nullptr;       // NDefines::NPathFinding::EMBARK_COST
  const int64_t* disembark_cost = nullptr;    // NDefines::NPathFinding::DISEMBARK_COST
  // PdxDataLocalizeEx<char const(&)[6], CLandedTitle const*&> and <char const(&)[9], CProvince const*&>
  GameString (*localize_title)(const StringView* text, void* callback, const char* scope, const void* const* title) = nullptr;
  GameString (*localize_province)(const StringView* text, void* callback, const char* scope, const void* const* province) = nullptr;
  GameString (*title_tooltip)(const void* title) = nullptr;           // NLandedTitle::GetTitleDejureTooltip
  TwoStrings (*province_tooltip)(const void* province, bool, bool, bool) = nullptr;   // NProvinceInterface::GetProvinceTooltip
  Pixel (*dejure_center)(const void* title) = nullptr;                // CLandedTitle::GetDejureCenter() const
  const void* (*local_player)() = nullptr;                            // (anonymous namespace)::GetLocalPlayer()
  int (*capital_location)(const void* character) = nullptr;           // CCharacter::GetCapitalLocationId() const
  void (*pan_to)(void* handler, const Pixel* at, int step, bool force) = nullptr;   // CIngameInterfaceHandler::PanCameraTo
  void (*pan_to_title)(void* handler, const void* title, bool force) = nullptr;     // CIngameInterfaceHandler::PanCameraToTitle
  void (*zoom_to_step)(void* camera, int step) = nullptr;             // CJominiCamera::ZoomToStep(int)
  const void* const* region_database = nullptr;   // CAbstractGameDatabase<CGeographicalRegionDatabase>::_pInstance
  GameString (*region_name)(const void* region) = nullptr;            // CGeographicalRegion::GetNameNoTooltip() const
  const void* zoom_extents = nullptr;         // NGraphics::NCamera::TITLE_ZOOM_LEVEL_EXTENTS (CPdxArray<int>)
  const void* zoom_by_extent = nullptr;       // NGraphics::NCamera::TITLE_ZOOM_LEVEL_BY_EXTENT (CPdxArray<int>)
};

// An order to the selected armies, as the map's right-click gives it (CIngameInterfaceHandler::OnRightMouseUp), and
// the game's readout of the march (the text its hover shows). Under the game-state lock, main thread. All of these
// or game/map.h gives no order.
struct Orders {
  void* (*unit_lookup)(const uint32_t* ref) = nullptr;                // TPdxRef<CUnit>::Lookup() const
  const void* const* null_unit = nullptr;                             // TPdxNullObject<CUnit>::_pInstance
  bool (*companion_ai)(const void* unit) = nullptr;                   // CUnit::IsControlledByCompanionAI() const
  int (*order_type)(const void* unit, const void* province, int option) = nullptr;   // CMoveUnitCommand::CalculateUnitOrderType
  bool (*can_move)(const void* unit, int type) = nullptr;             // CUnit::CanGetMoveOrder(EUnitOrderType) const
  void (*command)(void* self, int valid_for, uint32_t unit, int province, int type, int pathfind, int gathering) = nullptr;
                                                                      // CMoveUnitCommand C1
  void (*post)(const void* command, uint32_t flags, const char* label) = nullptr;   // NSession::PostCommand<CMoveUnitCommand>
  void (*destroy)(void* self) = nullptr;                              // CMoveUnitCommand D1
  // OnRightMouseUp's $_0: the order's sound; its one capture is the address of the CUnit* (so: a pointer to that)
  int (*sound_of)(const void* const* const* captures) = nullptr;
  void* (*game_audio)(void* interface) = nullptr;                     // CInterfaceApplication::AccessGameAudio()
  void (*play)(void* game_audio, int event) = nullptr;                // CGameAudio::PlayGameAudioEvent
  void (*calc_movement)(void* info, const void* province) = nullptr;  // SSelectedMovementInfo::CalcForProvince
  TwoStrings (*movement_tooltip)(const void* info) = nullptr;         // SSelectedMovementInfo::BuildMovementTooltip() const
  int64_t (*land_speed)(const void* unit) = nullptr;                  // CUnit::GetLandSpeed() const (CFixedPoint)
  int64_t (*water_speed)(const void* unit) = nullptr;                 // CUnit::GetWaterSpeed() const (CFixedPoint)
};
inline constexpr size_t kMoveCommandRoom = 0x170;

// The title picks on the map: Grant Titles and Revoke Title (the interaction windows whose map picks a title by a
// click, CGrantTitlesInteractionWindow and CRevokeTitleInteractionWindow, views of the in-game handler). What a
// click on a province calls, and the window's own tooltip for a province. Under the game-state lock, main thread.
struct TitlePicks {
  // GetProvinceTooltip(CProvince const&) const: member, x1 the province, the CString through x8
  GameString (*grant_tooltip)(const void* window, const void* province) = nullptr;
  GameString (*revoke_tooltip)(const void* window, const void* province) = nullptr;
  // SelectTitle(CLandedTitle const&): member, x1 the title; toggles its list item
  void (*grant_select)(void* window, const void* title) = nullptr;
  void (*revoke_select)(void* window, const void* title) = nullptr;
};

// The activity planner's destination (CActivityPlanner, a view of the in-game handler): what a click on the map
// calls while it picks a place (game/map.h). Under the game-state lock, main thread.
struct ActivityPicks {
  // GetProvinceTooltip(CProvince const&) const: member, x1 the province, the CString through x8
  GameString (*tooltip)(const void* planner, const void* province) = nullptr;
  // CanSelectDestination(CProvince const&, CString*) const: member, x2 the reason or null; a bool
  bool (*can_select)(const void* planner, const void* province, GameString* reason) = nullptr;
  // SelectDestination(CProvince const&): member, x1 the province; returns nothing
  void (*select)(void* planner, const void* province) = nullptr;
};

// SDL, which the game links statically. All but `ticks` or the keyboard layer is off.
struct Sdl {
  int (*get_event_filter)(int (**filter)(void*, void*), void** userdata) = nullptr;
  void (*set_event_filter)(int (*filter)(void*, void*), void* userdata) = nullptr;
  int (*push_event)(void* event) = nullptr;
  uint32_t (*ticks)() = nullptr;
};

// ---- 2: where members sit, and the numbers the game's code uses ---------------------------------------------------
// A member whose place in this build of the game is not known yet. Nothing is read through one: the reader says
// "no" or "nothing" instead (a check box whose flag cannot be found is read as a plain button, never as "off").
inline constexpr size_t kUnknown = ~size_t{0};
inline bool known(size_t offset) { return offset != kUnknown; }

// An in-game view by its class and the EIngameView the interface handler keeps it under (Layout::ingame_views).
struct IngameView {
  const char* cls;   // "CCharacterWindow"
  int view;
};

struct Layout {
  // CPdxGuiContext
  size_t context_root = kUnknown;           // CPdxGuiWidget*: its children are the layers
  size_t context_focus = kUnknown;          // CPdxGuiWidget*: who has the keyboard
  size_t context_data_manager = kUnknown;   // CPdxGuiDataManager*
  size_t context_data_tick = kUnknown;      // u16, one per frame
  // CPdxGuiWidget
  size_t widget_gfx = kUnknown;             // CPdxGuiGfxType*: what draws the widget
  size_t widget_flags = kUnknown;           // u16: the flag bits below
  size_t widget_parent = kUnknown;          // CPdxGuiWidget*
  size_t widget_children = kUnknown;        // CPdxGuiWidget**
  size_t widget_child_count = kUnknown;     // int
  size_t widget_name = kUnknown;            // the game's string
  size_t widget_size = kUnknown;            // two floats, the widget's own (local) width and height
  size_t text_gfx_data = kUnknown;          // CPdxGuiTextData, inside a CPdxGuiGfxTypeTextWidget
  uint16_t flag_destroyed = 0, flag_disabled = 0, flag_hidden = 0, flag_mouse_through = 0;
  // A widget's data contexts (game/text.h evaluate_in)
  size_t widget_data = kUnknown;            // SPdxGuiWidgetDataProperties*, null for a widget with none
  size_t data_contexts = kUnknown;          // its SDataContext array (pointer)
  size_t data_context_count = kUnknown;     // int
  size_t data_parent_override = kUnknown;   // CPdxGuiWidget*: where the walk up goes instead of the parent
  size_t data_context_size = 0;             // bytes per SDataContext
  size_t data_context_variant = kUnknown;   // int: 0..3 a pointer or a getter, -1 none
  size_t data_context_type = kUnknown;      // int: the data type's index
  size_t data_context_enabled = kUnknown;   // byte: 1 when it counts
  size_t data_container_inline = kUnknown;  // CPdxAnyDataContainer's inline room
  int data_container_capacity = 0;          // and how many items it holds
  size_t slot_get_text = kUnknown;          // CPdxGuiTextWidget's virtual `const CUTF8String& GetText() const`: its slot
  // The classes that draw a button with a pressed-in state: where each keeps the flag
  size_t toggle_gfx_down = kUnknown;        // bool, CPdxGuiGfxTypeTogglePushButton
  size_t updown_gfx_down = kUnknown;        // bool, CPdxGuiGfxTypeUpDownFramedPushButton
  // A plain push button's picture (CPdxGuiImageSprite, inside CPdxGuiGfxTypePushButton), an icon's (inside
  // CPdxGuiGfxTypeImageSprite), and the frame it draws
  size_t push_gfx_sprite = kUnknown;
  size_t image_gfx_sprite = kUnknown;
  size_t sprite_frame = kUnknown;           // int, CPdxGuiImageSprite
  size_t sprite_allocator = kUnknown;       // pointer to the game's one textures allocator (an object with a class),
                                            // CPdxGuiImageSprite: only the binding self-check reads it (game/rowcheck)
  // The controls
  size_t check_checked = kUnknown;          // bool, CPdxGuiCheckButton
  size_t scroll_value = kUnknown, scroll_min = kUnknown, scroll_max = kUnknown, scroll_step = kUnknown;   // floats, CPdxGuiScrollBar
  size_t dropdown_expanded = kUnknown;      // bool, CPdxGuiDropdown
  size_t dropdown_selected = kUnknown;      // int
  size_t edit_caret = kUnknown;             // u32, CPdxGuiEditbox: the caret, in characters
  size_t grid_columns = kUnknown;           // int, CPdxGuiGridBox: `maxhorizontalslots`
  size_t grid_in_view_only = kUnknown;      // bool, CPdxGuiGridBox: builds only the entries in view (a fixedgridbox)
  size_t grid_items = kUnknown;             // CPdxGuiGridBox: the entries it has built, 16 bytes each: a slot, a widget
  size_t grid_item_count = kUnknown;        // int
  size_t grid_flip = kUnknown;              // bool: `flipdirection`, the slot's two numbers stored the other way round
  size_t grid_max_slot = kUnknown;          // CVector<int, 2>: the last slot its whole list fills (stored as the items' slots)
  // CPdxGuiTooltip, as a widget answering a tooltip event fills it in
  size_t tooltip_size = kUnknown;           // room to give one on the stack
  size_t tooltip_text = kUnknown;           // pointer to the text object
  size_t tooltip_text_strings[3] = {0, 0, 0};   // the game's strings inside that object
  size_t tooltip_widget = 0;         // CPdxGuiWidget* of a tooltip that is a widget of its own, or null
  int tooltip_event_type = 0;        // CPdxGuiTooltipEvent's type number
  int focus_reason = 0;              // PdxGui::EFocusReason as the game passes it for a field it focuses itself
  // The game rules
  size_t array_count = 0;            // CPdxArray<T, int>: the data pointer first, the count here
  size_t pair_rule = 0, pair_setting = 0;   // CGuiGameRule: the rule, the chosen setting
  size_t rule_key = 0;               // the game's string: CGameRule's name in the files
  size_t rule_settings = 0;          // CPdxArray<CGameRuleSetting const*>
  size_t setting_flags = 0;          // CPdxArray<int>: lexer tokens
  int unknown_token = 0;             // what CStaticLexer::FindTok answers for a word it does not know
  // The front end, from the application (Rules::interface): its views are objects of the game's, not widgets
  size_t app_idler = kUnknown;             // CIdler*, CApplication: the current idler
  size_t frontend_idler_gfx = kUnknown;    // CFrontendInterfaceIdlerGfx*, CFrontendInterfaceIdler
  size_t idler_gfx_handler = kUnknown;     // CFrontEndInterfaceHandler*, CFrontendInterfaceIdlerGfx
  size_t handler_load_view = kUnknown;     // CFrontEndLoadView*, CFrontEndInterfaceHandler
  size_t load_view_listed = kUnknown;      // bool, CFrontEndLoadView: the list of saves has been read
  // The in-game interface (CIngameInterfaceHandler) and its toasts
  size_t ingame_views = kUnknown;          // its views by EIngameView, an array of pointers
  int toast_view = -1;                     // the EIngameView of the toasts (CToastMessageHandler)
  size_t toast_count = kUnknown;           // int, CToastMessageHandler: the toasts queued, the one shown first
  int memories_view = -1;                  // the EIngameView of the memories window (CMemoriesWindow)
  // The views' windows (game/views.h): every in-game and front-end view is a CPdxGuiReloadableWidgetBase, which keeps
  // the root widget of its .gui file
  size_t view_widget = kUnknown;           // CPdxGuiWidget*, CPdxGuiReloadableWidgetBase
  size_t frontend_views = kUnknown;        // the first of the front end's views, CFrontEndInterfaceHandler (pointers)
  int frontend_view_count = 0;             // how many follow it
  size_t character_traits_limit = kUnknown;   // int, CCharacterWindow: how many traits it shows, 0 for all
  // Windows the game keeps elsewhere than in its handlers' lists (game/views.h)
  size_t main_view_settings = kUnknown;      // CJominiSettingsWindow*, CFrontEndMainView
  size_t pause_menu_settings = kUnknown;     // CJominiSettingsWindow*, CPauseMenu
  size_t interface_game_rules = kUnknown;    // CJominiGameRulesGui*, CInterfaceApplication
  size_t interface_encyclopedia = kUnknown;  // CJominiEncyclopedia*, CInterfaceApplication
  size_t interface_achievements = kUnknown;  // CJominiAchievementUI*, CInterfaceApplication
  size_t achievements_window = kUnknown;     // CJominiAchievementWindow*, CJominiAchievementUI
  size_t mp_view_server_browser = kUnknown;  // a CJominiServerBrowserGui inside CJominiFrontEndMultiplayerView
  size_t council_potential = kUnknown;       // a CPotentialCouncillorWindow inside CCouncilWindow (a seat's candidates)
  size_t handler_mp = kUnknown;              // a CJominiMultiplayerIngameInterfaceHandler inside CIngameInterfaceHandler
  size_t mp_lobby = kUnknown;                // CJominiMultiplayerLobbyView*, CJominiMultiplayerIngameInterfaceHandler
  size_t main_view_account = kUnknown;       // CAccountStatusWidget*, CFrontEndMainView
  size_t account_login = kUnknown;           // CLoginView*, CAccountStatusWidget
  size_t handler_login = kUnknown;           // CLoginView*, CIngameInterfaceHandler
  size_t ingame_idler_gfx = kUnknown;        // CIngameInterfaceIdlerGfx*, the in-game idler (the application's idler)
  size_t ingame_gfx_popups = kUnknown;       // CMessagePopupHandler*, CIngameInterfaceIdlerGfx
  size_t popups_events = kUnknown;           // CPdxArray<CUpdateable*>, CMessagePopupHandler (inside it): every pop-up
                                             // open, the event windows and the small dialogs (NPopups::AddToCurrentHandler)
  size_t popups_splash = kUnknown;           // CSplashWindow*, CMessagePopupHandler: a full-screen event
  size_t event_window_widget = kUnknown;     // CPdxGuiWidget*, CEventWindow and CSplashWindow (their base's view_widget)
  size_t frontend_gfx_popups = kUnknown;     // CMessagePopupHandler*, CFrontendInterfaceIdlerGfx: the front end's pop-ups
  size_t dialog_widget = kUnknown;           // CPdxGuiWidget*, CGameDialog (its base's view_widget); unknown when the
                                             // dialogs cannot be told from the other pop-ups (is_dialog)
  size_t pdx_array_count = kUnknown;         // int, a CPdxArray: its count, after the data pointer and the capacity
  const IngameView* window_views = nullptr;   // the in-game views of the modelled windows
  size_t window_view_count = 0;
  size_t memories_descending = kUnknown;   // bool, CMemoriesWindow: the list is in descending order (newest first)
  // The data behind a grid, and the lists of characters
  size_t grid_model = kUnknown;            // CPdxGuiGridBox: a holder whose first member is its CPdxGuiDataModel*
  size_t collection_array = kUnknown;      // CPdxGuiDataModelCollection<CPdxArray<T*, int>&, T*>: the CPdxArray*
  size_t list_item_list = kUnknown;        // SCharacterListItem: its CCharacterSelectionList*
  size_t list_item_character = kUnknown;   // u32, SCharacterListItem: the character's id
  size_t list_item_traits = kUnknown;      // CPdxArray<CTrait const*, int>, SCharacterListItem: the traits it shows
  size_t list_sorted_items = kUnknown;     // CCharacterSelectionList: its sorted entries (what the grid's model holds)
  size_t list_sort_options = kUnknown;     // CPdxArray<SCharacterListSortItem>: the sort dropdown's options
  size_t sort_option_size = 0;             // bytes per option; its key (the game's string) first
  size_t database_entries = kUnknown;      // TPdxRef<CCharacter>'s database: entries of 16 bytes, by the id's low 24 bits
  size_t database_count = kUnknown;        // u32, how many entries
  size_t database_entry_size = 0;          // bytes per entry
  size_t database_entry_object = kUnknown; // the entry's CCharacter*
  size_t character_id = kUnknown;          // u32, CCharacter: its id (equal to the id asked for, or the entry is stale)
  // The map (game/map.h)
  size_t state_provinces = kUnknown;       // CGameState: the holder at +x, the province manager at +y inside it
  size_t provinces_holder_offset = kUnknown;
  size_t provinces_array = kUnknown;       // CProvinceManager: CProvince* by id
  size_t provinces_count = kUnknown;       // int
  size_t province_tag = kUnknown;          // u32 'Prov', CProvince
  uint32_t province_tag_value = 0;
  size_t province_template = kUnknown;     // CJominiProvinceTemplate*, CProvince
  size_t province_barony = kUnknown;       // u32 title id, CProvince: the barony standing on it
  size_t province_id = kUnknown;           // int, CProvince
  size_t template_centre = kUnknown;       // two ints, CJominiProvinceTemplate
  size_t template_lake = kUnknown, template_impassable = kUnknown, template_sea = kUnknown, template_river = kUnknown;   // bytes
  size_t template_adjacencies = kUnknown;  // SAdjacency array
  size_t template_adjacency_count = kUnknown;
  size_t adjacency_size = 0;
  size_t adjacency_type = kUnknown;        // int EAdjacencyType
  size_t adjacency_province = kUnknown;    // int
  size_t adjacency_cost = kUnknown;        // CFixedPoint int64
  int64_t fixed_one = 0;                   // CFixedPoint's 1.0
  size_t title_id = kUnknown;              // u32, CLandedTitle
  size_t title_tag = kUnknown;             // u32 'Land'
  uint32_t title_tag_value = 0;
  size_t title_type = kUnknown;            // pointer, CLandedTitle: its tier at +title_tier
  size_t title_tier = kUnknown;            // int
  size_t title_liege = kUnknown;           // u32 de jure liege id
  size_t title_vassals = kUnknown;         // u32 ids, de jure vassals
  size_t title_vassal_count = kUnknown;    // int
  size_t title_capital = kUnknown;         // u32 preferred capital county id
  size_t title_province = kUnknown;        // CProvince*, a barony's
  size_t handler_camera = kUnknown;        // CJominiCamera*, CIngameInterfaceHandler
  size_t camera_step = kUnknown;           // int, CJominiCamera: the zoom step
  size_t regions_array = kUnknown;         // CGeographicalRegion*, the region database
  size_t regions_count = kUnknown;         // int
  size_t region_key = kUnknown;            // the game's string, CGeographicalRegion
  size_t region_tag = kUnknown;            // u32 'GDbO'
  uint32_t region_tag_value = 0;
  size_t region_provinces = kUnknown;      // int province ids
  size_t region_province_count = kUnknown; // int
  // The selection and the orders (game/map.h)
  size_t handler_gui_mode = kUnknown;      // int, CIngameInterfaceHandler: 3 the plain map
  int plain_map_mode = -1;
  size_t handler_selection = kUnknown;     // pointer, CIngameInterfaceHandler: the selection's holder
  size_t selection_items = kUnknown;       // CPdxArray of CSelectionItem inside it (count at +array_count)
  size_t selection_item_size = 0;
  size_t selection_item_unit = kUnknown;   // u32 unit id of an item of type 0
  size_t unit_location = kUnknown;         // CProvince*, CUnit
  size_t handler_movement = kUnknown;      // SSelectedMovementInfo, CIngameInterfaceHandler (inside it, not a pointer)
  size_t handler_hovered = kUnknown;       // int province id under the mouse, CIngameInterfaceHandler
  // The title picks (game/map.h): the two windows' views (EIngameView, at ingame_views + v*8), the GUI modes their
  // Show sets, and the interaction's confirmation window both keep (null before the first Show)
  int grant_titles_view = -1, revoke_title_view = -1;
  int grant_titles_mode = -1, revoke_title_mode = -1;
  size_t pick_confirmation = kUnknown;     // CInteractionConfirmationWindow*, the pick windows
  size_t pick_items = kUnknown;            // SInteractionTitleListItem array (by value), CInteractionConfirmationWindow
  size_t pick_item_count = kUnknown;       // int
  size_t pick_item_size = 0;
  size_t pick_item_title = kUnknown;       // u32 title id, SInteractionTitleListItem
  // The activity planner (game/map.h): its view, the GUI mode its Show sets, the phase being edited (null when no
  // place is being picked) and the places the map's pins offer (province ids)
  int activity_planner_view = -1;
  int activity_planner_mode = -1;
  size_t planner_stage = kUnknown;         // int EPlanningStage, CActivityPlanner
  int planner_place_stage = -1;            // the stage whose page picks a place
  size_t planner_editing = kUnknown;       // NActivity::SPlannedPhase*, CActivityPlanner
  size_t planner_offered = kUnknown;       // int array (pointer), CActivityPlanner
  size_t planner_offered_count = kUnknown; // int
};

struct Table {
  Gui gui;
  Rules rules;
  Session session;
  TextEngine text;
  Contexts contexts;
  Toasts toasts;
  CharacterLists lists;
  Audio audio;
  Map map;
  Orders orders;
  TitlePicks picks;
  ActivityPicks activity;
  Sdl sdl;
  Layout at;
  // The game's current language as a C string, or null before its localization exists; null when not found.
  const char* (*current_language)() = nullptr;   // LocalizeGetCurrentLanguage()
  // What bind() could not find, by group; empty = that group is whole.
  std::string gui_missing, rules_missing, sdl_missing, text_missing, contexts_missing, toasts_missing, lists_missing,
      audio_missing, map_missing, orders_missing, picks_missing, activity_missing;
  // What the GUI layer runs WITHOUT on this platform and build: abilities not found yet. For the log.
  std::string gui_unavailable;
};

// Fills the table for this platform and this build of the game. Call once per core start. It only looks things up:
// nothing of the game is read or called. The locations belong to verified builds only (game/build.h), and the
// layers that use them are not started on any other. A group that is not whole says what is missing, and the
// layer that needs it stays off.
void bind(const Services* sv);
const Table& table();
// The in-game interface's handler (GetCurrentIngameInterfaceHandlerIfIngame), asked only once the application
// exists: the game's function reads it unchecked and faults before. Null outside a game, or where not bound.
inline void* ingame_handler() {
  const Toasts& t = table().toasts;
  if (!t.ingame_handler || !t.application || !t.application()) return nullptr;
  return t.ingame_handler();
}

// ---- 3: the platform's conventions --------------------------------------------------------------------------------
// The classes the mod tells apart.
enum class Class { Widget, Text, Button, Window, CheckButton, ScrollBar, ScrollArea, Dropdown, Editbox, GridBox };
// Whether `widget` (a live CPdxGuiWidget) is of that class or one below it: the platform's own dynamic cast.
bool is_a(const void* widget, Class c);
// Whether one of the pop-up handler's objects (a live CUpdateable) is one of the game's small dialogs (CGameDialog or
// a class below it): the platform's own dynamic cast. Asked only where Layout::dialog_widget is known.
bool is_dialog(const void* updateable);
// What kind of object this is, for an object whose memory is the game's own and live: a key that is the same
// pointer for every object of one class (compare keys, not texts), or null for memory that is no object the game
// knows. `class_name` is its readable name ("CPdxGuiTextbox").
const char* class_key(const void* object);
std::string class_name(const void* object);
// Where a drawing object (CPdxGuiGfxType) keeps its "pressed in" flag, for the two classes that have one.
std::optional<size_t> down_flag(const void* gfx);
// Where a drawing object keeps its picture (a CPdxGuiImageSprite), for the two classes whose picture's place is
// known: a plain push button's (CPdxGuiGfxTypePushButton, no class below it: Layout::push_gfx_sprite) and an
// icon's (CPdxGuiGfxTypeImageSprite: Layout::image_gfx_sprite). Nothing for any other.
std::optional<size_t> gfx_sprite(const void* gfx);
// The event the mod hands a widget to ask it for its tooltip, as the game itself builds one when the mouse rests
// (CPdxGuiTooltipHandler::GetNextToolTip): `event` is kTooltipEventRoom zeroed bytes to be made into a
// CPdxGuiTooltipEvent that points at `tooltip`; `tooltip` is zeroed room to be made into an empty CPdxGuiTooltip.
// The two classes are laid out differently on the two platforms.
// `x`, `y`: the screen position the mouse would rest at (a text widget answers the link under it); where the platform
// does not know where the event keeps it, the position is left out (no format link is followed there).
inline constexpr size_t kTooltipEventRoom = 0x40;
void make_tooltip_event(unsigned char* event, unsigned char* tooltip, float x = 0, float y = 0);
// Whether a drawing object (a widget's CPdxGuiGfxType) is a text's (CPdxGuiGfxTypeTextWidget or below).
bool is_text_gfx(const void* gfx);
// A string of the game's that is a member of a live object, read directly. Empty for a nonsense length.
std::string live_string(const void* game_string);
// A string of the game's at an address that may be stale, read through the kernel. Empty when unreadable.
std::string guarded_string(const void* game_string);

}  // namespace ck3::game::binding
