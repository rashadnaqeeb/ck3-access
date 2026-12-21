// game/binding.h for the Mac. Everything here is the Mac build's own: the symbol spellings (the Itanium C++ ABI, with
// Mach-O's leading underscore), the offsets (arm64, game 1.21.0 ONLY), libc++'s string, and the compiler's dynamic
// cast. The Windows build gets a file of its own beside this one (docs/platforms.md, docs/windows-todo.md).
//
// FUNCTIONS are looked up by name in the game's own symbol table when the core starts: a game patch that only moves
// code costs nothing here. `tools/bindings.py` checks every name below against the binary and says how each
// function must be called.
// OFFSETS are not in any symbol table: each was read out of the code of a named function of the game, and each line
// below says which, in square brackets. `tools/layout_check.py` reads this file, disassembles those functions and
// fails when an offset no longer appears in its function: run it after a game patch, before adding the new build
// to src/mac/game_build.cpp. Its format: `at.<member> = <value>;   // [Function; Function]`, the functions named
// as tools/disasm.py takes them; `[-: why]` for a number that cannot be checked that way.
#include "game/binding.h"

#include <cstring>
#include <cxxabi.h>
#include <typeinfo>
#include <unordered_map>

#include "host.h"

extern "C" void* __dynamic_cast(const void* object, const void* src_type, const void* dst_type, std::ptrdiff_t hint);

namespace ck3::game::binding {
namespace {

const Services* g_sv = nullptr;
Table g_table;
const void* g_typeinfo[10] = {};   // by Class
const void* g_gfx_typeinfo = nullptr;        // CPdxGuiGfxType
const void* g_text_gfx_typeinfo = nullptr;   // CPdxGuiGfxTypeTextWidget
const void* g_updateable_typeinfo = nullptr;  // CUpdateable: what the pop-up handler keeps
const void* g_dialog_typeinfo = nullptr;      // CGameDialog: the small dialogs' base
const char* g_toggle_gfx = nullptr;   // the class keys of the two drawing classes with a "pressed in" flag,
const char* g_updown_gfx = nullptr;   //   learned the first time one is met
std::unordered_map<uintptr_t, const char*> g_known_vptrs;    // vtable pointer -> the loader's name pointer for it
std::unordered_map<const char*, std::string> g_class_names;  // that name pointer -> "CPdxGuiTextbox"

// Typed lookup: the address of a symbol as a pointer of the member it is stored in; missing names are collected.
struct Lookup {
  const Services* sv;
  std::string* missing;
  template <class T>
  void operator()(T& into, const char* mangled) const {
    void* p = sv->sym(mangled);
    if (!p && missing) *missing += std::string(missing->empty() ? "" : ", ") + mangled;
    into = reinterpret_cast<T>(p);
  }
};

void layout(Layout& at) {
  // CPdxGuiContext
  at.context_root = 0xb0;            // [CPdxGuiContext::FindLayerByName]
  at.context_focus = 0xe0;           // [CPdxGuiContext::SetFocusWidget]
  at.context_data_manager = 0x3a0;   // [CPdxGuiContext::UpdateDataProperties]
  at.context_data_tick = 0x434;      // [CPdxGuiContext::UpdateDataProperties]
  // CPdxGuiWidget
  at.widget_gfx = 0xc8;              // [CPdxGuiWidget::AccessGfxType]
  at.widget_flags = 0xd0;            // [CPdxGuiWidget::SetDisabledInternal; CPdxGuiWidget::SetHiddenInternal]
  at.widget_parent = 0xe8;           // [CPdxGuiWidget::AccessParent]
  at.widget_children = 0xf0;         // [CPdxGuiWidget::CountVisibleChildren]
  at.widget_child_count = 0xfc;      // [CPdxGuiWidget::GetChildrenCount]
  at.widget_name = 0x1b0;            // [CPdxGuiWidget::GetWidgetInfo]
  // A widget's data contexts (read whole 2026-12-21: FetchWidgetAndParentContexts; the rest in
  //   build/research/widget_context_expression.md). The properties object at +0xe0 (created lazily by
  //   AccessOrCreateWidgetDataProperties: null for a widget with none); in it the SDataContext array at +0xa8, its
  //   count at +0xb4, and at +0x100 the widget the walk up goes to instead of the parent (+0xe8) when set. Each
  //   SDataContext is 0x30 bytes: a std::variant of a const or mutable pointer or getter, its index at +0x20, the
  //   data type's index at +0x28, an enabled byte at +0x2c. LIVE 2026-12-21 (the ctx probe on Construct New
  //   District's kinds): the kind's button holds its DistrictType, the model's item one widget up, HoldingView at
  //   the window.
  at.widget_data = 0xe0;             // [CPdxGuiDataManager::FetchWidgetAndParentContexts]
  at.data_contexts = 0xa8;           // [CPdxGuiDataManager::FetchWidgetAndParentContexts]
  at.data_context_count = 0xb4;      // [CPdxGuiDataManager::FetchWidgetAndParentContexts]
  at.data_parent_override = 0x100;   // [CPdxGuiDataManager::FetchWidgetAndParentContexts]
  at.data_context_size = 0x30;       // [-: the stride FetchWidgetAndParentContexts walks (add #0x30)]
  at.data_context_variant = 0x20;    // [CPdxGuiDataManager::FetchWidgetAndParentContexts]
  at.data_context_type = 0x28;       // [CPdxGuiDataManager::FetchWidgetAndParentContexts]
  at.data_context_enabled = 0x2c;    // [CPdxGuiDataManager::FetchWidgetAndParentContexts]
  // An empty CPdxAnyDataContainer as GetRaiseAllTooltip makes one on its stack for PdxDataParseAndLocalize: its
  //   data pointer at +0 is its own +0x20, its capacity at +8 is 8, its size at +0xc is 0.
  at.data_container_inline = 0x20;   // [NCharacterInterfaceUtil::NDataFactoryHooks::GetRaiseAllTooltip]
  at.data_container_capacity = 8;    // [-: w21 stored at +8 in NCharacterInterfaceUtil::NDataFactoryHooks::GetRaiseAllTooltip]
  at.widget_size = 0x128;            // [CPdxGuiWidget::CalculateWidgetScreenRect() const]
  at.text_gfx_data = 0x250;          // [CPdxGuiGfxTypeTextWidget::Render(SPdxGuiWidgetRenderData const&, CVector<float, 2> const&)]
  at.flag_destroyed = 0x1;           // [-: the bit CPdxGuiWidget::DestroyWidgetInternal sets last, read whole]
  at.flag_disabled = 0x2;            // [-: the bit CPdxGuiWidget::SetDisabledInternal sets]
  at.flag_hidden = 0x8;              // [-: the bit CPdxGuiWidget::SetHiddenInternal sets]
  at.flag_mouse_through = 0x20;      // [-: the bit CPdxGuiWidget::SetAlwaysTransparent sets, read whole]
  at.slot_get_text = 75;             // [-: the vtable of CPdxGuiTextWidget, tools/vtable.py]
  // The two drawing classes with a "pressed in" state
  at.toggle_gfx_down = 0x254;        // [CPdxGuiGfxTypeTogglePushButton::DetermineFrame]
  at.updown_gfx_down = 0x248;        // [CPdxGuiGfxTypeUpDownFramedPushButton::SetProperty]
  // A plain push button's frame (read whole 2026-12-20; LIVE: a radio button's 2 for chosen, 1 for not): SetProperty
  // hands every property it does not keep to the sprite at +0x80; SetFrame stores the frame there at +0x94.
  at.push_gfx_sprite = 0x80;         // [CPdxGuiGfxTypePushButton::SetProperty]
  at.sprite_frame = 0x94;            // [CPdxGuiImageSprite::SetFrame]
  // The constructor (read whole 2026-12-20) stores the textures' allocator, one global object with a vtable, at +0x10.
  at.sprite_allocator = 0x10;        // [CPdxGuiImageSprite::CPdxGuiImageSprite()]
  // An icon's (read whole 2026-12-20): the constructor builds the sprite at +0x48, and SetProperty and ReadProperty
  // hand it every property but the effects (0x59).
  at.image_gfx_sprite = 0x48;        // [CPdxGuiGfxTypeImageSprite::SetProperty]
  // The controls
  at.check_checked = 0x8e8;          // [CPdxGuiCheckButton::SetChecked]
  at.scroll_value = 0x3f0;           // [CPdxGuiScrollBar::SetValue]
  at.scroll_min = 0x3f4;             // [CPdxGuiScrollBar::SetMinValue]
  at.scroll_max = 0x3f8;             // [CPdxGuiScrollBar::SetMaxValue]
  at.scroll_step = 0x3fc;            // [CPdxGuiScrollBar::SetStepSize]
  at.dropdown_expanded = 0x3e8;      // [CPdxGuiDropdown::ToggleExpand]
  at.dropdown_selected = 0x404;      // [CPdxGuiDropdown::GetSelectedIndex]
  at.edit_caret = 0x418;             // [CPdxGuiEditbox::SetCursorIndex]
  at.grid_columns = 0x3fc;           // [CPdxGuiGridBox::SetMaxHorizontalSlots]
  // Set only by the constructor (its bool: a fixedgridbox's 1); read by GetVisibleSlots (read whole 2026-12-20: every
  // slot when 0) and SGridBoxDataHandler::Update. LIVE: cleared on the decision groups, each built all its entries.
  at.grid_in_view_only = 0x3f2;      // [CPdxGuiGridBox::GetVisibleSlots]
  // GetItem / ItemAtSlot (read whole 2026-11-20): walk the array at +0x3d0 (count +0x3dc) of {CVector<int, 2> slot,
  // CPdxGuiWidget*} from the end for the slot asked, its two numbers swapped first when the byte +0x3f1 is set.
  at.grid_items = 0x3d0;             // [CPdxGuiGridBox::GetItem(CVector<int, 2> const&) const]
  at.grid_item_count = 0x3dc;        // [CPdxGuiGridBox::GetItem(CVector<int, 2> const&) const]
  at.grid_flip = 0x3f1;              // [CPdxGuiGridBox::ItemAtSlot(CVector<int, 2> const&) const]
  // The last slot the grid's list fills, whether or not it has built it: SetForcedMaxSlotsUsed (read whole 2026-12-20;
  // called by SGridBoxDataHandler::Update with the data model's size less one, each number) stores it at +0x3e8 as
  // two ints, swapped as the items' slots are when +0x3f1 is set, and sets the byte +0x3f0; with no data model,
  // RecalcCurrentMaxSlotsUsed (read whole) keeps there the largest slot of the entries built. {-1, -1}: none.
  at.grid_max_slot = 0x3e8;          // [CPdxGuiGridBox::SetForcedMaxSlotsUsed(CVector<int, 2> const&)]
  // The front end, read whole 2026-11-19. Nothing here is called: five members read through the fault guard, the
  // idler's class checked by its type information before anything is read through it. The current idler: the one
  // UpdateOneFrame updates each frame, and the queued one (+0x68, SetIdler) moves here; CInterfaceApplication hands
  // `this` to SetIdler unadjusted (CreateAndSetFrontendIdler), so the CApplication base is at 0. The idler's gfx
  // object and the handler in it are what its constructor makes (at 0x1003acdc8 in this build); the handler's load
  // view is what the handler's constructor makes; the flag is CanDoContinue's first test (the count at 0xdc next).
  at.app_idler = 0x28;               // [CApplication::UpdateOneFrame(bool); CApplication::ShutdownIdlers()]
  at.frontend_idler_gfx = 0x10;      // [CFrontendInterfaceIdler::HandleMessage(int, unsigned int, void const*)]
  at.idler_gfx_handler = 0x8;        // [CFrontendInterfaceIdler::HandleMessage(int, unsigned int, void const*); CFrontendInterfaceIdlerGfx::UpdateOneFrame()]
  at.handler_load_view = 0x28;       // [CFrontEndMainView::AccessLoadView()]
  at.load_view_listed = 0xb0;        // [CFrontEndLoadView::CanDoContinue() const]
  // The in-game interface's views (read whole 2026-11-20): StoreManageableView<T>(EIngameView v) stores the new view
  // at +0x90 + v*8 of the CIngameInterfaceHandler; Setup stores the toasts with v = 0x7d. CToastMessageHandler
  // keeps its queue at +0xc0 (items of 0xfb8 bytes) and its count at +0xcc.
  at.ingame_views = 0x90;            // [void CIngameInterfaceHandler::StoreManageableView<CToastMessageHandler>(EIngameView)]
  at.toast_view = 0x7d;              // [CIngameInterfaceHandler::Setup()]
  at.toast_count = 0xcc;             // [CToastMessageHandler::HasMessage() const; CToastMessageHandler::DismissMessage()]
  // The memories window (read whole 2026-11-20): Setup stores it with v = 0x62 (StoreManageableView<CMemoriesWindow>,
  //   the same +0x90 + v*8). IsListOrderDescending returns the byte +0x10d; ToggleListOrder flips it and reloads.
  at.memories_view = 0x62;           // [CIngameInterfaceHandler::Setup()]
  at.memories_descending = 0x10d;    // [CMemoriesWindow::IsListOrderDescending() const; CMemoriesWindow::ToggleListOrder()]
  // The views' windows (read whole 2026-12-01): CPdxGuiReloadableWidgetBase::Clear destroys the widget at +0x60 and
  //   clears it; CJominiReloadableView::IsShown (the in-game views') and CJominiFrontEndView::IsShown (the front
  //   end's) read it as a CPdxGuiWidget* and test its flags +0xd0 bit 3 (hidden). The front end's handler keeps its
  //   views at +0x10 to +0x50, nine pointers (HideAll hides each that is not null; the constructor makes the main
  //   view at +0x10, the multiplayer view at +0x20, the load view at +0x28, the game setup view at +0x30, the
  //   Ironman save window at +0x50). The in-game views: each EIngameView below is w1 at its StoreManageableView<T>
  //   call in CIngameInterfaceHandler::Setup(); the class is checked before the view is read.
  at.view_widget = 0x60;             // [CPdxGuiReloadableWidgetBase::Clear(); CJominiReloadableView::IsShown() const]
  at.frontend_views = 0x10;          // [CFrontEndInterfaceHandler::HideAll()]
  at.frontend_view_count = 9;        // [-: +0x10 to +0x50 in CFrontEndInterfaceHandler::HideAll()]
  // Every view Setup stores (read whole 2026-12-20, build 27406151: each `mov w1, #N` right before its call), the two
  //   test windows left out. A view is read only after its class is checked, so a wrong number is no view at all.
  static constexpr IngameView kWindowViews[] = {
      {"CIntrigueWindow", 0x0}, {"CMilitaryView", 0x1}, {"CMenAtArmsView", 0x2}, {"CMenAtArmsTypeView", 0x3},
      {"CSelectMAAOriginView", 0x4}, {"CSelectTitleTroopAssignmentView", 0x5}, {"CArmyWindow", 0x6},
      {"CHoldingView", 0x7}, {"CCharacterWindow", 0x8}, {"CCharacterFinderWindow", 0x9},
      {"CCharacterInteractionMenuWindow", 0xa}, {"CInteractionConfirmationWindow", 0xb},
      {"CCharacterInteractionNotificationWindow", 0xc}, {"CMarriageInteractionWindow", 0xd},
      {"CMarriageInteractionNotificationWindow", 0xe}, {"CDeclareWarInteractionWindow", 0x11},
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
  // CCharacterWindow::ToggleExpandedTraits flips the int +0xb28 between 5 and 0 (all); Show sets it to 5 when the
  // window was not shown already (read whole 2026-12-01).
  at.character_traits_limit = 0xb28; // [CCharacterWindow::ToggleExpandedTraits(); CCharacterWindow::Show()]
  // Windows kept elsewhere (read whole 2026-12-01; each class is the one RTTI names at the end of the path):
  //   the settings window, made by CFrontEndMainView::Setup and by CPauseMenu::Setup (new, stored at +0x2c0 and
  //   +0xd8); the interface application keeps the game rules (AccessGameRules returns +0x980), the encyclopedia
  //   (InitEncyclopedia stores +0x978) and the achievements' UI (InitAchievements stores +0x968), whose constructor
  //   keeps its window at +8; the multiplayer view constructs its server browser's gui in place at +0xb0; the in-game
  //   handler constructs its multiplayer handler in place at +0x50, whose constructor keeps the lobby view at +0x10;
  //   the main view's account status widget at +0x2b8 keeps its login view at +0x20, and the in-game handler's Setup
  //   keeps another at +0x16a00 (x21 is `this`: add #0x16, lsl #12; add #0x970; then [x28, #0x90]). The in-game
  //   idler gfx is the idler's +0x10 (GetCurrentIngameInterfaceHandlerIfIngame), whose constructor keeps the
  //   message pop-up handler at +0x28; SpawnEventWindow appends each CEventWindow to the array at +0x18 and keeps a
  //   full-screen event's CSplashWindow at +0x10; an array's count is +0xc from it (the same function's array at
  //   +0x68 has its count read at +0x74). CEventWindow::Clear and CSplashWindow::Clear clear their
  //   CPdxGuiReloadableWidgetBase at +0x10, whose window is its +0x60: +0x70.
  at.main_view_settings = 0x2c0;     // [CFrontEndMainView::Setup()]
  at.pause_menu_settings = 0xd8;     // [CPauseMenu::Setup()]
  at.interface_game_rules = 0x980;   // [CInterfaceApplication::AccessGameRules()]
  at.interface_encyclopedia = 0x978; // [CInterfaceApplication::InitEncyclopedia()]
  at.interface_achievements = 0x968; // [CInterfaceApplication::InitAchievements()]
  at.achievements_window = 0x8;      // [CJominiAchievementUI::CJominiAchievementUI(GuiContextGUI*)]
  at.mp_view_server_browser = 0xb0;  // [CJominiFrontEndMultiplayerView::CJominiFrontEndMultiplayerView(CJominiFrontEndInterfaceHandler&, char const*)]
  at.council_potential = 0xe8;       // [CCouncilWindow::CCouncilWindow(CJominiIdler&, CIngameInterfaceHandler&)]: constructed in place there
  at.handler_mp = 0x50;              // [CIngameInterfaceHandler::CIngameInterfaceHandler(CJominiIdler&, CGameGraphics*)]
  at.mp_lobby = 0x10;                // [CJominiMultiplayerIngameInterfaceHandler::CJominiMultiplayerIngameInterfaceHandler(CJominiIdler&)]
  at.main_view_account = 0x2b8;      // [CFrontEndMainView::Setup()]
  at.account_login = 0x20;           // [CAccountStatusWidget::CAccountStatusWidget(CPdxGuiWidget*, CPdxAccount&)]
  at.handler_login = 0x16a00;        // [-: add #0x16, lsl #12; add #0x970; [x28, #0x90] in CIngameInterfaceHandler::Setup()]
  at.ingame_idler_gfx = 0x10;        // [GetCurrentIngameInterfaceHandlerIfIngame()]
  at.ingame_gfx_popups = 0x28;       // [CIngameInterfaceIdlerGfx::CIngameInterfaceIdlerGfx(CJominiIdler*, CInterfaceApplication&)]
  at.popups_events = 0x18;           // [CMessagePopupHandler::SpawnEventWindow(SPlayerEventData const&); NPopups::AddToCurrentHandler(CPdxScopedPtrImpl<CUpdateable, false>)]
  at.popups_splash = 0x10;           // [CMessagePopupHandler::SpawnEventWindow(SPlayerEventData const&)]
  at.event_window_widget = 0x70;     // [-: CEventWindow::Clear() clears its base at +0x10; that base's window is its +0x60]
  at.frontend_gfx_popups = 0x10;     // [CFrontendInterfaceIdlerGfx::CFrontendInterfaceIdlerGfx(CJominiIdler&, CInterfaceApplication&)]
  at.dialog_widget = 0x70;           // [CGameDialog::IsShown() const]
  at.pdx_array_count = 0xc;          // [-: CMessagePopupHandler::SpawnEventWindow(SPlayerEventData const&) reads the count of its array at +0x68 at +0x74]
  at.window_views = kWindowViews;    // [-: w1 at each StoreManageableView<T> call in CIngameInterfaceHandler::Setup()]
  at.window_view_count = std::size(kWindowViews);
  // The data behind a grid (read whole 2026-11-20, probe `grid`): CPdxGuiGridBox::GetDataModel returns the first member
  // of the holder at +0x410; the collection's constructor and its two lambdas keep the CPdxArray& at +0x78 (the
  // count lambda reads its +0xc). SCharacterListItem::GetCharacter looks its id (+8) up in TPdxRef<CCharacter>'s
  // database: entries at +0x20, count +0x2c, 16 bytes each, the object at +8, its id at +0x18 compared;
  // HasOpinionCharacter reads the list (+0) and its opinion character there.
  at.grid_model = 0x410;             // [CPdxGuiGridBox::GetDataModel()]
  at.collection_array = 0x78;        // [std::__1::__function::__func<CPdxGuiDataModelCollection<CPdxArray<SCharacterListItem*, int>&, SCharacterListItem*>::CPdxGuiDataModelCollection(CPdxArray<SCharacterListItem*, int>&, bool)::'lambda'(), std::__1::allocator<CPdxGuiDataModelCollection<CPdxArray<SCharacterListItem*, int>&, SCharacterListItem*>::CPdxGuiDataModelCollection(CPdxArray<SCharacterListItem*, int>&, bool)::'lambda'()>, CVector<int, 2> ()>::operator()()]
  at.list_item_list = 0x0;           // [-: the first member; SCharacterListItem::HasOpinionCharacter() const]
  at.list_item_character = 0x8;      // [SCharacterListItem::GetCharacter() const]
  at.list_item_traits = 0x70;        // [SCharacterListItem::GetTraits() const]
  // The sort options (read whole 2026-11-20): AddSortOption appends {CString key, ESort byte +0x18, int +0x1c} of 32
  // bytes to the array at +0x98; SCharacterListSortItem::GetName localizes the key (+0) through the text engine.
  at.list_sorted_items = 0x48;       // [CCharacterSelectionList::AccessSortedItems()]
  at.list_sort_options = 0x98;       // [CCharacterSelectionList::AddSortOption(CString const&, CCharacterSelectionList::ESort)]
  at.sort_option_size = 32;          // [-: the shift by 5 in CPdxArray<SCharacterListSortItem>::AppendEmplace]
  at.database_entries = 0x20;        // [SCharacterListItem::GetCharacter() const]
  at.database_count = 0x2c;          // [SCharacterListItem::GetCharacter() const]
  at.database_entry_size = 16;       // [-: the shift by 4 in SCharacterListItem::GetCharacter() const]
  at.database_entry_object = 0x8;    // [SCharacterListItem::GetCharacter() const]
  at.character_id = 0x18;            // [SCharacterListItem::GetCharacter() const]
  // The map (read whole 2026-11-21 for game/map.h; docs/game-facts.md, "The map's tree for the title-tree view").
  // GetProvinceManager is g_CurrentGameState's +0x88 plus 0x4118; GetProvince(int) reads its array (+0x28) by id,
  // ids 1 to the count (+0x34) less one. PanCameraToProvince checks a province by its tag and takes its template
  // (+8) and the template's centre (+0x10, two ints); SetTitleOneWay stores the barony's id at +0x998.
  at.state_provinces = 0x88;         // [CGameState::GetProvinceManager() const]
  at.provinces_holder_offset = 0x4118;   // [CGameState::GetProvinceManager() const]
  at.provinces_array = 0x28;         // [CProvinceManager::GetProvince(int) const]
  at.provinces_count = 0x34;         // [CProvinceManager::GetProvince(int) const]
  at.province_tag = 0xafc;           // [CIngameInterfaceHandler::PanCameraToProvince(CProvince const&, bool)]
  at.province_tag_value = 0x50726f76;   // [-: 'Prov', the two halves PanCameraToProvince compares with]
  at.province_template = 0x8;        // [CIngameInterfaceHandler::PanCameraToProvince(CProvince const&, bool)]
  at.province_barony = 0x998;        // [CProvince::SetTitleOneWay(CLandedTitle const*)]
  at.province_id = 0x10;             // [-: the CJominiProvince at +8 (CCharacter::GetCapitalLocationId adds 8), its id at +8 (CJominiProvince::GetProvinceId)]
  at.template_centre = 0x10;         // [CIngameInterfaceHandler::PanCameraToProvince(CProvince const&, bool)]
  // GetSpecialProvinceTypeTooltip tests impassable (+0x1c; with +0x1d a sea it is an impassable sea), a lake
  // (+0x19), a major river (+0x1e). IsMoveAdjacent walks the adjacencies (+0x48, count +0x54, 0x30 bytes each:
  // the type at +0, 4 impassable; the neighbour's id at +4); ProcessProvinceNeighbour writes the cost at +0x10.
  at.template_lake = 0x19;           // [NProvince::GetSpecialProvinceTypeTooltip(CProvince const&)]
  at.template_impassable = 0x1c;     // [NProvince::GetSpecialProvinceTypeTooltip(CProvince const&)]
  at.template_sea = 0x1d;            // [NProvince::GetSpecialProvinceTypeTooltip(CProvince const&)]
  at.template_river = 0x1e;          // [NProvince::GetSpecialProvinceTypeTooltip(CProvince const&)]
  at.template_adjacencies = 0x48;    // [CJominiProvinceTemplate::IsMoveAdjacent(int) const]
  at.template_adjacency_count = 0x54;   // [CJominiProvinceTemplate::IsMoveAdjacent(int) const]
  at.adjacency_size = 0x30;          // [CJominiProvinceTemplate::IsMoveAdjacent(int) const]
  at.adjacency_type = 0x0;           // [-: the first member; CJominiProvinceTemplate::IsMoveAdjacent(int) const reads it at -4 from the id]
  at.adjacency_province = 0x4;       // [CJominiProvinceTemplate::IsMoveAdjacent(int) const]
  at.adjacency_cost = 0x10;          // [CProvinceTemplate::ProcessProvinceNeighbour(CProvinceTemplate*, CProvinceTemplate*, SAdjacency&, CMap const*)]
  at.fixed_one = 100000;             // [-: CFixedPoint's 1.0, the 0x186a0 CPathfinder::GetMovementCost multiplies by]
  // A title (GetDeJureLiegeOfTier, read whole): its id +0x10 and tag 'Land' +0x14, its tier [+0x50]+0x5c, its de jure
  // liege's id +0x148, looked up in TPdxRef<CLandedTitle>'s database (laid out as the characters'); GetProvince
  // follows a county's first de jure vassal (+0x150, count +0x15c) down and returns a barony's +0x390.
  at.title_id = 0x10;                // [CLandedTitle::GetDeJureLiegeOfTier(ELandedTitleTier) const]
  at.title_tag = 0x14;               // [CLandedTitle::GetDeJureLiegeOfTier(ELandedTitleTier) const]
  at.title_tag_value = 0x4c616e64;   // [-: 'Land', the two halves GetDeJureLiegeOfTier compares with]
  at.title_type = 0x50;              // [CLandedTitle::GetTier() const]
  at.title_tier = 0x5c;              // [CLandedTitle::GetTier() const]
  at.title_liege = 0x148;            // [CLandedTitle::GetDeJureLiegeOfTier(ELandedTitleTier) const]
  at.title_vassals = 0x150;          // [CLandedTitle::GetProvince() const]
  at.title_vassal_count = 0x15c;     // [CLandedTitle::GetProvince() const]
  at.title_capital = 0x124;          // [CLandedTitle::GetPreferredCapitalCounty() const]
  at.title_province = 0x390;         // [CLandedTitle::GetProvince() const]
  // PanCameraTo takes the camera at +0x6c8; ZoomToStep writes the step at +0x744.
  at.handler_camera = 0x6c8;         // [CIngameInterfaceHandler::PanCameraTo(CPixel, int, bool)]
  at.camera_step = 0x744;            // [CJominiCamera::ZoomToStep(int)]
  // The regions (read whole 2026-11-21): the database's array of CGeographicalRegion* at +0x88, count +0x94
  // (UpdateAllRegions walks it); a region's key +0x10 (GetNameNoTooltip localizes it), its tag 'GDbO' +0x28; PostSetup
  // leaves its province ids at +0xd8 (u32, count +0xe4) and adds the region to each province's template.
  at.regions_array = 0x88;           // [CGeographicalRegionsWindow::UpdateAllRegions()]
  at.regions_count = 0x94;           // [CGeographicalRegionsWindow::UpdateAllRegions()]
  at.region_key = 0x10;              // [CGeographicalRegion::GetNameNoTooltip() const]
  at.region_tag = 0x28;              // [CProvinceGeographicalRegionTrigger::EvaluateDerived(SJominiScriptScopes const&) const]
  at.region_tag_value = 0x4744624f;  // [-: 'GDbO', the two halves EvaluateDerived compares with]
  at.region_provinces = 0xd8;        // [CGeographicalRegion::PostSetup(int)]
  at.region_province_count = 0xe4;   // [CGeographicalRegion::PostSetup(int)]
  // The selection and the orders (OnRightMouseUp, read whole 2026-11-21): the GUI mode at +0x58 (3 the plain map; the
  // order path runs only outside the picks), the selection's holder at +0x738 with the CPdxArray of CSelectionItem at
  // its +0x58 (12 bytes each: type byte 0 for a unit, its id at +4); a unit's province at +0x20.
  at.handler_gui_mode = 0x58;        // [CIngameInterfaceHandler::OnRightMouseUp()]
  at.plain_map_mode = 3;             // [-: the GUI mode of the plain map, seen live]
  at.handler_selection = 0x738;      // [CIngameInterfaceHandler::OnRightMouseUp()]
  at.selection_items = 0x58;         // [CIngameInterfaceHandler::OnRightMouseUp()]
  at.selection_item_size = 12;       // [-: the stride CSelection::IsAnyUnitSelected walks, 0xc]
  at.selection_item_unit = 0x4;      // [CSelectionItem::GetUnit() const]
  at.unit_location = 0x20;           // [CUnit::GetLocation() const]
  // The game's readout of a march (read whole 2026-11-21 by a research agent): SSelectedMovementInfo is a member at
  // +0x16a60, which the code always builds as two adds (0x16 lsl 12, then 0xa60); Update() and UpdateSelected() run
  // CalcForProvince every frame for the province under the mouse (+0x704) while anything is selected.
  // CalcForProvince: member, x1 the province; writes only the struct and a static path result; runs a path search
  // per selected army; reads the real Shift (the append preview). BuildMovementTooltip: member, two CStrings through
  // x8, the second always empty here; the first is the province's own tooltip (GetProvinceTooltip(p, true, false,
  // true)) followed by the march: the armies, advantage, supply, the click hints, the arrival (the first army's).
  // Both read the simulation: under the game-state lock; main thread; costly (path searches): never per frame.
  at.handler_movement = 0x16a60;     // [-: SSelectedMovementInfo, built as add #0x16, lsl #12 then add #0xa60 in CIngameInterfaceHandler::UpdateSelected()]
  at.handler_hovered = 0x704;        // [CIngameInterfaceHandler::UpdateSelected()]
  // The title picks (read whole 2026-11-21): Setup stores CGrantTitlesInteractionWindow with v = 0xf and
  // CRevokeTitleInteractionWindow with v = 0x10 (StoreManageableView, +0x90 + v*8); their Show sets the GUI mode 6
  // and 7 (Hide sets 3) and keeps the interaction's CInteractionConfirmationWindow at +0xc0, which SelectTitle and
  // GetProvinceTooltip read without checking.
  at.grant_titles_view = 0xf;        // [-: w1 at the StoreManageableView<CGrantTitlesInteractionWindow> call in CIngameInterfaceHandler::Setup()]
  at.revoke_title_view = 0x10;       // [-: w1 at the StoreManageableView<CRevokeTitleInteractionWindow> call in CIngameInterfaceHandler::Setup()]
  at.grant_titles_mode = 6;          // [-: w1 of SetGUIMode in CGrantTitlesInteractionWindow::Show(), seen live]
  at.revoke_title_mode = 7;          // [-: w1 of SetGUIMode in CRevokeTitleInteractionWindow::Show()]
  at.pick_confirmation = 0xc0;       // [CGrantTitlesInteractionWindow::SelectTitle(CLandedTitle const&); CRevokeTitleInteractionWindow::SelectTitle(CLandedTitle const&)]
  // The window's list of titles (CInteractionTitleList at +0xf58 of the confirmation window): its items by value at
  //   +0xf60, count +0xf6c, 0x40 bytes each, the title's id at +0x24, as SelectTitleForConfirmationWindow walks it.
  at.pick_items = 0xf60;             // [CGrantTitlesInteractionWindow::SelectTitleForConfirmationWindow(CLandedTitle const&, CInteractionConfirmationWindow&)]
  at.pick_item_count = 0xf6c;        // [CGrantTitlesInteractionWindow::SelectTitleForConfirmationWindow(CLandedTitle const&, CInteractionConfirmationWindow&)]
  at.pick_item_size = 0x40;          // [-: the stride SelectTitleForConfirmationWindow walks (lsl #6, add #0x40)]
  // The activity planner (read whole 2026-12-21; build/research/activity_destinations.md): Setup stores it as view
  //   0x65 (the views table above); its Show calls the handler's SetGUIMode (vtable +0x78) with 0x10, Hide with 3.
  //   IsEditingPhase is +0x1990 not null (the SPlannedPhase whose place is being picked). The places the map's pins
  //   are limited to, the best `max_province_icons` by score: an int array at +0x1948, its count at +0x1954, inside
  //   the SProvincePlanningPhaseData at +0x1918 (ShouldHave asks Contains on it).
  at.activity_planner_view = 0x65;   // [-: CActivityPlanner's EIngameView, as the views table above has it]
  at.activity_planner_mode = 0x10;   // [-: w1 of the handler's SetGUIMode in CActivityPlanner::Show()]
  // The stage at +0x1980 (CanSelectDestination accepts 1 and 2): LIVE 2026-12-21 (the planner probe, a feast) 1 on
  //   the page choosing the feast's kind, 2 on Destination Selection; the phase at +0x1990 is set on both.
  at.planner_stage = 0x1980;         // [CActivityPlanner::CanSelectDestination(CProvince const&, CString*) const]
  at.planner_place_stage = 2;        // [-: seen live on Destination Selection]
  at.planner_editing = 0x1990;       // [CActivityPlanner::IsEditingPhase() const]
  at.planner_offered = 0x1948;       // [-: the list CActivityPlannerMapIcon::ShouldHave(CProvince const&, CCharacter const&) asks Contains of]
  at.planner_offered_count = 0x1954; // [-: its count, beside it]
  at.pick_item_title = 0x24;         // [CGrantTitlesInteractionWindow::SelectTitleForConfirmationWindow(CLandedTitle const&, CInteractionConfirmationWindow&)]
  // CPdxGuiTooltip
  at.tooltip_size = 0x100;           // [-: room given on the stack, more than CPdxGuiTooltipHandler::GetNextToolTip uses]
  at.tooltip_text = 0x0;             // [-: the first member; CPdxGuiTooltipHandler::GetNextToolTip]
  at.tooltip_text_strings[0] = 0x10; // [CPdxGuiTooltipHandler::GetNextToolTip]
  at.tooltip_text_strings[1] = 0x28; // [CPdxGuiTooltipHandler::GetNextToolTip]
  at.tooltip_text_strings[2] = 0x40; // [CPdxGuiTooltipHandler::GetNextToolTip]
  at.tooltip_widget = 0x18;          // [CPdxGuiTooltipHandler::GetNextToolTip]
  at.tooltip_event_type = 30;        // [-: the type CPdxGuiTooltipHandler::GetNextToolTip gives its event]
  at.focus_reason = 6;               // [-: what CSaveGameWindowBase<CFrontEndView>::Show passes to SetFocus]
  // The game rules
  at.array_count = 12;               // [-: CPdxArray<T, int>, seen in every function that walks one]
  at.pair_rule = 0;                  // [-: the first member; CJominiGameRulesGui::CGuiGameRule::GetRule]
  at.pair_setting = 8;               // [CJominiGameRulesGui::CGuiGameRule::GetSetting]
  at.rule_key = 0x10;                // [CGameRule::GetName]
  at.rule_settings = 0x30;           // [CJominiGameRulesGui::CGuiGameRule::Next]
  at.setting_flags = 0x50;           // [CJominiGameRulesGui::HasRuleWithFlag]
  at.unknown_token = 12;             // [-: what CStaticLexer::FindTok answers for an unknown word, read whole and seen live]
}

// libc++'s std::string, which the game's CString and CUTF8String are on the Mac: 24 bytes; the top bit of byte 23
// set = on the heap (pointer +0, size +8), else the bytes are in place and byte 23 is the length.
template <class Read>
std::string parse_string(const unsigned char* b, Read read_heap) {
  if (b[23] & 0x80) {
    const char* data;
    uint64_t size;
    std::memcpy(&data, b, 8);
    std::memcpy(&size, b + 8, 8);
    if (!data || size == 0 || size > (1u << 20)) return {};
    return read_heap(data, static_cast<size_t>(size));
  }
  return b[23] <= 22 ? std::string(reinterpret_cast<const char*>(b), b[23]) : std::string();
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
  g_class_names.clear();
  g_toggle_gfx = g_updown_gfx = nullptr;
  layout(g_table.at);

  Gui& gui = g_table.gui;
  const Lookup need{sv, &g_table.gui_missing};
  const Lookup maybe{sv, nullptr};
  need(gui.get_context, "__ZN8PdxTools13GetGuiContextEv");
  need(gui.on_click, "__ZN17CPdxGuiButtonBase7OnClickERK13SKeyModifiers");
  need(gui.set_focus, "__ZN13CPdxGuiWidget8SetFocusEN6PdxGui12EFocusReasonE");
  need(gui.set_focus_widget, "__ZN14CPdxGuiContext14SetFocusWidgetEP13CPdxGuiWidgetN6PdxGui12EFocusPolicyENS2_12EFocusReasonE");
  need(gui.localize, "__Z18LocalizeStringViewRK14CPdxStringView");
  need(gui.scroll_change_start, "__ZN16CPdxGuiScrollBar23TriggerValueChangeStartEv");
  need(gui.scroll_set_value, "__ZN16CPdxGuiScrollBar16SetValueInteractEf");
  need(gui.scroll_change_finish, "__ZN16CPdxGuiScrollBar24TriggerValueChangeFinishEv");
  need(gui.dropdown_toggle, "__ZN15CPdxGuiDropdown12ToggleExpandEv");
  need(gui.dropdown_item_selected, "__ZN15CPdxGuiDropdown12ItemSelectedEPK13CPdxGuiWidgetRK7CVectorIiLi2EE");
  need(gui.scroll_to_widget, "__ZN17CPdxGuiScrollArea14ScrollToWidgetEPK13CPdxGuiWidgetRK13SPdxGuiMargin");
  need(gui.tag_tooltip, "__ZNK14CPdxGuiContext23CallTagTooltipCallbacksEP17CPdxGuiTextWidgetP19CPdxGuiTooltipEventRK7CString");
  need(gui.set_visible, "__ZN13CPdxGuiWidget10SetVisibleEbb");
  need(gui.update_data, "__ZN18CPdxGuiDataManager20UpdateDataPropertiesEP13CPdxGuiWidgett");
  need(gui.tooltip_destroy, "__ZN14CPdxGuiTooltipD1Ev");
  need(gui.event_helper, "__ZN14CPdxGuiContext11EventHelperEP13CPdxGuiWidgetS1_P12CPdxGuiEvent");
  // An object's first word points 16 bytes into its class's vtable symbol (the Itanium ABI: two words come first).
  char* event_vtable = nullptr;
  need(event_vtable, "__ZTV19CPdxGuiTooltipEvent");
  gui.tooltip_event_vptr = event_vtable ? event_vtable + 16 : nullptr;
  // The classes: their type information, for the compiler's own dynamic cast.
  static const char* const kTypeinfo[10] = {
      "__ZTI13CPdxGuiWidget",     "__ZTI17CPdxGuiTextWidget", "__ZTI17CPdxGuiButtonBase", "__ZTI13CPdxGuiWindow",
      "__ZTI18CPdxGuiCheckButton", "__ZTI16CPdxGuiScrollBar",  "__ZTI17CPdxGuiScrollArea", "__ZTI15CPdxGuiDropdown",
      "__ZTI14CPdxGuiEditbox",    "__ZTI14CPdxGuiGridBox"};
  for (int i = 0; i < 10; i++) need(g_typeinfo[i], kTypeinfo[i]);
  // The drawing class of a tab must exist for pressed_in() to mean anything.
  void* toggle_vtable = nullptr;
  need(toggle_vtable, "__ZTV30CPdxGuiGfxTypeTogglePushButton");
  // OnRightClick (read whole 2026-11-20): member, x0 the button, x1 the modifiers; the button's right-click animation,
  // (anonymous namespace)::OnMouseAction with the right-click callbacks (+0x690, +0x450: OnClick's twin, which uses
  // +0x490 and +0x3d0), then the right-click sound at +0x8a0 when there is one. Returns nothing. Main thread.
  maybe(gui.on_right_click, "__ZN17CPdxGuiButtonBase12OnRightClickERK13SKeyModifiers");
  // MapLocalPositionToScreenPosition (read whole 2026-12-20, with CalculateWidgetPositionScaled and the two it calls,
  // CalculateMovePosition and CalculateWidgetPosition: arithmetic only, no store, no other call): member, x0 the
  // widget, x1 a CVector<float, 2> in the widget's own space; walks the parents (+0xe8) adding each one's scaled
  // position; returns the screen position in s0, s1 (two floats: a homogeneous aggregate, returned in registers).
  // Writes nothing. Main thread (the widgets').
  maybe(gui.map_to_screen, "__ZNK13CPdxGuiWidget32MapLocalPositionToScreenPositionERK7CVectorIfLi2EE");
  maybe(gui.tooltip_helper, "__ZN12_GLOBAL__N_113TooltipHelperE");
  // TriggerAnimation (read whole 2026-11-20, with the two it runs): member, x0 the widget (passed through), x1 a
  // CPdxStringView of the state's name; PdxGuiFindAnimation looks the name up in the widget's animation map (under
  // the map's read lock; -1 when it has none), then PdxGuiTriggerAnimationImpl(id, 1.0) queues the trigger in the
  // runtime state (the state's on_finish callbacks run when it ends, a frame or so later). Returns in w0 whether
  // anything was queued. Main thread.
  maybe(gui.trigger_state, "__ZN13CPdxGuiWidget16TriggerAnimationERK14CPdxStringView");
  // A text's clickable words (read whole 2026-11-20): CPdxGuiTextWidget::MouseButtonReleaseEvent finds the `ONCLICK:`
  //   tag under the pointer and hands it to CPdxGuiContext::CallTagOnClickCallbacks, whose one callback (registered
  //   by CIngameInterfaceHandler::Setup) is NClickableTag::ClickableTagCallback: static; x0 the text widget, x1 the
  //   mouse event (both only passed on), x2/x3 a CPdxStringView by value (data; size in the low 32 bits, its flag
  //   byte above). It returns false outside a game (the in-game handler's +0x58 below 2) or for a tag no entry of
  //   its table (`TooltipCallbacks`, 20: CHARACTER, TITLE, FAITH, CULTURE, PROVINCE...) starts, else calls that
  //   entry's handler with the rest of the tag and returns true. Every handler reads only the tag (x2/x3): it finds
  //   the object, opens its view (CIngameInterfaceHandler::OpenViewData) and plays the link's sound. Main thread.
  maybe(gui.click_tag, "__ZN13NClickableTag20ClickableTagCallbackEP17CPdxGuiTextWidgetP17CPdxGuiMouseEvent14CPdxStringView");
  // A text's format links (read whole 2026-11-20; docs/game-facts.md, "Lower-case tooltip: format links"):
  // CPdxGuiTextWidget::TooltipEvent maps the event's screen position (+0x14) to the widget's local position and asks
  //   its drawing object's GetTagForPosition(local, TooltipTag, out): member of the CPdxGuiGfxTypeTextWidget, x1 the
  //   position, x2 the kind of tag (the CString global TooltipTag), x3 the CString it writes the tag into; returns in
  //   w0 whether there is one. It reads the text's layout and writes only `out`.
  // MapLocalPositionToScreenPosition: member, x0 the widget, x1 the local position; returns the screen position in
  //   s0, s1; adds each ancestor's scaled position, writes nothing.
  maybe(gui.text_tag_at, "__ZNK24CPdxGuiGfxTypeTextWidget17GetTagForPositionERK7CVectorIfLi2EERK7CStringRS4_");
  maybe(gui.local_to_screen, "__ZNK13CPdxGuiWidget32MapLocalPositionToScreenPositionERK7CVectorIfLi2EE");
  maybe(gui.tooltip_tag_kind, "__ZN12_GLOBAL__N_110TooltipTagE");
  // UpdateTextRenderDataIfNeeded (read whole 2026-11-20): member of the text's drawing object, x1 its text data
  //   (+0x250), x2 the widget's text (its GetText), x3 the widget's size (+0x128), exactly as Render passes them;
  //   sets the font, colour, elide, alignment, scale, size and occlusion of the text data and, when the drawer says
  //   it needs it, lays the text out (CPdxGuiDrawer::UpdateTextRenderData). Returns nothing; main thread (the text
  //   fields call it outside drawing, on every insertion).
  maybe(gui.text_layout, "__ZN24CPdxGuiGfxTypeTextWidget28UpdateTextRenderDataIfNeededER15CPdxGuiTextDataRK11CUTF8StringRK7CVectorIfLi2EE");
  maybe(g_gfx_typeinfo, "__ZTI14CPdxGuiGfxType");
  maybe(g_text_gfx_typeinfo, "__ZTI24CPdxGuiGfxTypeTextWidget");
  if (!g_gfx_typeinfo || !g_text_gfx_typeinfo) gui.text_tag_at = nullptr;
  // The small dialogs among the pop-ups (read whole 2026-12-02): NPopups::AddToCurrentHandler appends a
  // CPdxScopedPtr<CUpdateable> to the current idler gfx's CMessagePopupHandler's array (+0x18: in a game the
  // CIngameInterfaceIdlerGfx's +0x28, in the front end the CFrontendInterfaceIdlerGfx's +0x10), where the event windows
  // are too; 86 functions call it, every one that makes a dialog. A CGameDialog has its CUpdateable at offset 0 and its
  // CPdxGuiReloadableWidgetBase at +0x10 (CGameDialog::CGameDialog), so its window is at +0x70 (CGameDialog::IsShown).
  maybe(g_updateable_typeinfo, "__ZTI11CUpdateable");
  maybe(g_dialog_typeinfo, "__ZTI11CGameDialog");
  if (!g_updateable_typeinfo || !g_dialog_typeinfo) g_table.at.dialog_widget = kUnknown;
  // The game's own keyboard shortcuts, as a key event would run them (game::run_shortcut; read whole 2026-11-20,
  // docs/game-facts.md, "Keyboard shortcuts from a key event").
  // PdxGuiAccessShortcutManager: static, x0 the GUI context (the same pointer as PdxTools::GetGuiContext's), returns
  //   [x0+0x3b8], the CPdxGuiShortcutManager*; writes nothing.
  // CheckKeyboardShortcuts: member, x0 the manager, x1 the widget with the keyboard focus (context+0xe0, may be
  //   null), w2 the SDL key code (`keysym.sym`), w3 the modifier bits (1 Shift, 2 Ctrl, 4 Alt, 8 Cmd); returns in
  //   w0 whether a shortcut took the key. It is what CPdxGuiContext::HandleKeyEvent calls after
  //   NGuiContext::AllowShortcuts, so it skips only that check (no plain key while SDL's text input is on). Main
  //   thread.
  maybe(gui.shortcut_manager, "__Z27PdxGuiAccessShortcutManagerP13GuiContextGUI");
  maybe(gui.check_shortcuts, "__ZN22CPdxGuiShortcutManager22CheckKeyboardShortcutsEPK13CPdxGuiWidget11EPdxKeyCodej");
  maybe(gui.queue_render_task, "__ZN17CGfxMasterContext15QueueRenderTaskERKNSt3__18functionIFvvEEE");
  maybe(gui.take_screenshot, "__ZN17NScreenshotHelper18TakeScreenshotTaskERK7CString");
  maybe(gui.task_ptr_destroy, "__ZN7CPdxPtrI8CGfxTaskED1Ev");

  Rules& rules = g_table.rules;
  const Lookup rule{sv, &g_table.rules_missing};
  rule(rules.interface, "__ZN21CInterfaceApplication26AccessInterfaceInstancePtrEv");
  rule(rules.rules_gui, "__ZN21CInterfaceApplication15AccessGameRulesEv");
  rule(rules.visible, "__ZN19CJominiGameRulesGui21AccessVisibleSettingsEv");
  rule(rules.rule_name, "__ZNK9CGameRule7GetNameEv");
  rule(rules.setting_name, "__ZNK16CGameRuleSetting7GetNameEv");
  rule(rules.setting_description, "__ZNK16CGameRuleSetting14GetDescriptionEv");
  rule(rules.next, "__ZN19CJominiGameRulesGui12CGuiGameRule4NextEv");
  rule(rules.find_token, "__ZN12CStaticLexer7FindTokERK14CPdxStringView");

  // The datafunctions the HUD's pause indicators use (hud.gui: `visible = "[IsManuallyPaused]"`), so the game calls
  // them on the main thread every frame itself. Read whole 2026-11-20:
  // IsManuallyPaused(): static, no argument; returns in w0 the byte at +0x20 of g_CurrentJominiIdler; writes nothing.
  // IsPausedByEvent(): static, no argument; CGameState::GetEventQueueManager() of g_CurrentGameState, then tail-calls
  //   CEventQueueManager::IsPausedByEvent(CString* = null) const; returns a bool in w0; writes nothing.
  // GetCurrentGameSpeed(): static, no argument; 0 when g_CurrentJominiIdler's +8 is null, else the int at +0x60 of
  //   g_CurrentGameState plus one; returns in w0; writes nothing. (GetCurrentGameSpeedText localizes
  //   "CURRENT_SPEED_TEXT_<that>".)
  Session& session = g_table.session;
  maybe(session.manually_paused, "__Z16IsManuallyPausedv");
  maybe(session.paused_by_event, "__Z15IsPausedByEventv");
  maybe(session.game_speed, "__Z19GetCurrentGameSpeedv");

  // The text engine (read whole 2026-11-19 for the map probes and again 2026-11-20; docs/game-facts.md, "The map,
  // driven live"): CScopedGameStateLock C1 is a member on a 0x48-byte buffer (x0), w1 the access (1 = read only), x2
  //   a label; it tail-calls the three-argument form with "sync status = access is 2"; D1 tail-calls D2, which
  //   releases. Main thread; nests on a thread that has the lock.
  // PdxDataLocalizeEx<char const(&)[10], CCharacter const*&>: static (folded with the [6] form), x0 the text as a
  //   CPdxStringView, x1 a callback (null), x2 the scope's name (strlen), x3 a pointer to the character pointer (read
  //   once, stored in a data container: never dereferenced for an expression that does not use the scope); returns a
  //   CString through x8; writes only its own stack.
  // The toasts (read whole 2026-11-20): GetCurrentIngameInterfaceHandlerIfIngame() is static, no argument, returns
  //   the CIngameInterfaceHandler* (null outside a game: the application's state is not 4, or the idler's gfx is not
  //   a CIngameInterfaceIdlerGfx). StartDelayingMessage: member, sets the byte +0xe0 (UpdateMessages then does not
  //   count down). StopDelayingMessage: member, clears it and gives the toast shown at least
  //   TOAST_MESSAGE_POST_HOVER_DELAY more. DismissMessage: member; when the count is not zero it destroys the front
  //   item, moves the rest up, OnShowNextMessage, and hides the view when none is left. None returns anything. Main
  //   thread.
  Toasts& toasts = g_table.toasts;
  const Lookup toast{sv, &g_table.toasts_missing};
  toast(toasts.ingame_handler, "__Z40GetCurrentIngameInterfaceHandlerIfIngamev");
  // CApplication::AccessInstancePtr (read whole 2026-12-01): static, returns the global pApplicationInstance, writes
  //   nothing. GetCurrentIngameInterfaceHandlerIfIngame reads that instance's +0x190 without checking it (through
  //   CJominiApplication::GetJominiInstancePtr, a tail call to it): null at start-up, it faulted the first tick
  //   (2026-12-01). Asked first: binding::ingame_handler().
  toast(toasts.application, "__ZN12CApplication17AccessInstancePtrEv");
  toast(toasts.start_delaying, "__ZN20CToastMessageHandler20StartDelayingMessageEv");
  toast(toasts.stop_delaying, "__ZN20CToastMessageHandler19StopDelayingMessageEv");
  toast(toasts.dismiss, "__ZN20CToastMessageHandler14DismissMessageEv");

  TextEngine& text = g_table.text;
  const Lookup words{sv, &g_table.text_missing};
  words(text.lock, "__ZN20CScopedGameStateLockC1E16EGameStateAccessPKc");
  words(text.unlock, "__ZN20CScopedGameStateLockD1Ev");
  words(text.localize_character,
        "__Z17PdxDataLocalizeExIJRA10_KcRPK10CCharacterEE7CStringRK14CPdxStringViewP39CPdxDataFactoryMissingStatementCallbackDpOT_");

  // An expression in a widget's data contexts (game/text.h evaluate_in; read whole 2026-12-21, the calls in
  //   build/research/widget_context_expression.md, LIVE the same day through the ctx probe). FetchWidgetAndParentContexts:
  //   static, x0 the widget, x1 the span's entries, w2 its size (masked to 31 bits); for each entry with a null
  //   object, the nearest widget up (the data parent override, else the parent) whose enabled context has the
  //   entry's type fills it through the variant's visitor (a getter is called), with its const byte; allocates and
  //   frees a small int list; returns nothing (x8 is a callee's). SetCurrentContexts: static, x0 the array; swaps the
  //   thread-local through its TLV thunk and returns the old one; writes nothing else. PdxDataParseAndLocalize:
  //   static, x0 the view, x1 pairs (null), w2 their count (0), x3 the container, x4 the callback (null); the CString
  //   through x8; merges the thread's current contexts after the container's own; a failed statement logs "Data
  //   error in loc string" and gives an empty or partial text. Main thread; the simulation is read: under the lock.
  Contexts& contexts = g_table.contexts;
  const Lookup ctx{sv, &g_table.contexts_missing};
  ctx(contexts.fetch,
      "__ZN18CPdxGuiDataManager28FetchWidgetAndParentContextsEP13CPdxGuiWidget8CPdxSpanI22SPdxDataContextAndTypeLi2147483647EE");
  ctx(contexts.set_current, "__Z18SetCurrentContextsPK9CPdxArrayI22SPdxDataContextAndTypeiE");
  ctx(contexts.localize,
      "__Z23PdxDataParseAndLocalizeRK14CPdxStringViewPK28CPdxDataLocalizeKeyValuePairiRK20CPdxAnyDataContainerP39CPdxDataFactoryMissingStatementCallback");

  // The lists of characters (read whole 2026-11-20). IsBuildingList: member, reads the task at +8 and calls
  //   CTask::IsDone on it; returns a bool in w0; writes nothing. GetOpinionOfOtherCharacter: member; looks up the
  //   item's character and its list's opinion character (both null objects when gone) and tail-calls
  //   CCharacter::GetOpinion, which reads the simulation: under the game-state lock. HasOpinionCharacter: member,
  //   reads only; a bool in w0. Main thread, none writes.
  CharacterLists& lists = g_table.lists;
  const Lookup list{sv, &g_table.lists_missing};
  {
    const void* vt = nullptr;
    list(vt, "__ZTV26CPdxGuiDataModelCollectionIR9CPdxArrayIP18SCharacterListItemiES2_E");
    lists.collection_vtable = vt ? static_cast<const char*>(vt) + 0x10 : nullptr;   // the vptr is past offset-to-top and RTTI
  }
  list(lists.database, "__ZN7TPdxRefI10CCharacterE10_pDatabaseE");
  list(lists.null_character, "__ZN14TPdxNullObjectI10CCharacterE10_pInstanceE");
  list(lists.is_building, "__ZNK23CCharacterSelectionList14IsBuildingListEv");
  list(lists.opinion, "__ZNK18SCharacterListItem26GetOpinionOfOtherCharacterEv");
  list(lists.has_opinion, "__ZNK18SCharacterListItem19HasOpinionCharacterEv");
  // CTrait::GetNameNoTooltip (read whole 2026-11-20): member, x0 the trait, x1 the character (READ at once: its
  //   +0x1c and +0x18 tell a real character from the null one, so it must never be null), returns a CString through
  //   x8; it builds a CJominiTopScope on its stack with the character, calls CDynamicDescription::GetDesc on the
  //   trait's +0x30 (the name as the game picks it for that character: gender, faith) and tears the scope down.
  //   Writes only its stack and the result. Reads the simulation: under the game-state lock, main thread.
  list(lists.trait_name, "__ZNK6CTrait16GetNameNoTooltipEPK10CCharacter");

  // The sounds (read whole 2026-11-20). AccessInstance: static, no argument, returns the global
  //   (anonymous)::pAudioContext (set by CPdxAudio2::Create, cleared by Destroy); writes nothing. PlaySfxEvent: static,
  //   x0 the event's path (a CString, read only); it calls AccessInstance and, WITHOUT checking it for null, the
  //   context's virtual GetEventInfo(path, true) (slot +0x80: FMOD's getEvent; an unknown path logs "couldn't get
  //   event info" and gives null), then, when an event description came back, tail-calls
  //   CEventDescription::PlayAndRelease (creates an instance, starts it, releases it). Returns nothing. Main thread,
  //   as the .gui's onclick runs it. So the mod calls it only when AccessInstance is not null.
  Audio& audio = g_table.audio;
  const Lookup sound{sv, &g_table.audio_missing};
  sound(audio.instance, "__ZN10NPdxAudio210CPdxAudio214AccessInstanceEv");
  sound(audio.play_event, "__ZL12PlaySfxEventRK7CString");

  Sdl& sdl = g_table.sdl;
  const Lookup key{sv, &g_table.sdl_missing};
  key(sdl.get_event_filter, "_SDL_GetEventFilter");
  key(sdl.set_event_filter, "_SDL_SetEventFilter");
  key(sdl.push_event, "_SDL_PushEvent");
  maybe(sdl.ticks, "_SDL_GetTicks");

  maybe(g_table.current_language, "_LocalizeGetCurrentLanguage");

  // The map (read whole 2026-11-21; docs/game-facts.md, "The map's tree for the title-tree view"). Every one reads the
  // simulation (under the game-state lock) except the camera's three, which are the interface's (main thread).
  // PdxDataLocalizeEx<.., CLandedTitle const*&> and <.., CProvince const*&>: as the character's above (x0 the view,
  //   x1 null, x2 the scope's name by strlen, x3 a pointer to the object pointer; a CString through x8).
  // GetTitleDejureTooltip: static, x0 the title, a CString through x8; it posts a CRecalculateSuccessionCommand for
  //   the holder each time (as each hover does): once per key, never per frame.
  // GetProvinceTooltip: static, x0 the province, w1 w2 w3 (the hover passes false, mode == 1, mode != 1), two
  //   CStrings through x8 (the text and the click hint).
  // GetDejureCenter: member, a CPixel through x8 (a barony's and a county's its province's centre, above the mean).
  // (anonymous namespace)::GetLocalPlayer: static, no argument; the local player's CCharacter*, or the null
  //   character (NAsyncLocalPlayer::Detail::LogicGet's id looked up). GetCapitalLocationId: member, the realm
  //   capital's province id, 0 for none.
  // PanCameraTo(CPixel, int, bool): member, x1 a pointer to the pixel, w2 the step (negative: none), w3 force: sets
  //   the camera's target (the camera glides there) and zooms to the step, when not forced only to zoom out.
  // PanCameraToTitle(CLandedTitle const*, bool): member, checks the title's tag and id, frames its de jure area
  //   (GrowAABBWithDejureArea) and picks a step from TITLE_ZOOM_LEVEL_EXTENTS / _BY_EXTENT, zooming as PanCameraTo.
  // CJominiCamera::ZoomToStep(int): member, a step from 0 to the count of steps less one; writes +0x734 and +0x744.
  Map& map = g_table.map;
  const Lookup place{sv, &g_table.map_missing};
  place(map.game_state, "_g_CurrentGameState");
  place(map.title_database, "__ZN7TPdxRefI12CLandedTitleE10_pDatabaseE");
  place(map.army_speed, "__ZN8NDefines5NArmy14MOVEMENT_SPEEDE");
  place(map.fleet_speed, "__ZN8NDefines6NFleet11FLEET_SPEEDE");
  place(map.embark_cost, "__ZN8NDefines12NPathFinding11EMBARK_COSTE");
  place(map.disembark_cost, "__ZN8NDefines12NPathFinding14DISEMBARK_COSTE");
  place(map.localize_title,
        "__Z17PdxDataLocalizeExIJRA6_KcRPK12CLandedTitleEE7CStringRK14CPdxStringViewP39CPdxDataFactoryMissingStatementCallbackDpOT_");
  place(map.localize_province,
        "__Z17PdxDataLocalizeExIJRA9_KcRPK9CProvinceEE7CStringRK14CPdxStringViewP39CPdxDataFactoryMissingStatementCallbackDpOT_");
  place(map.title_tooltip, "__ZN12NLandedTitle21GetTitleDejureTooltipEPK12CLandedTitle");
  place(map.province_tooltip, "__ZN18NProvinceInterface18GetProvinceTooltipERK9CProvincebbb");
  place(map.dejure_center, "__ZNK12CLandedTitle15GetDejureCenterEv");
  place(map.local_player, "__ZN12_GLOBAL__N_114GetLocalPlayerEv");
  place(map.capital_location, "__ZNK10CCharacter20GetCapitalLocationIdEv");
  place(map.pan_to, "__ZN23CIngameInterfaceHandler11PanCameraToE6CPixelib");
  place(map.pan_to_title, "__ZN23CIngameInterfaceHandler16PanCameraToTitleEPK12CLandedTitleb");
  place(map.zoom_to_step, "__ZN13CJominiCamera10ZoomToStepEi");
  // CGeographicalRegion::GetNameNoTooltip: member, localizes the key (+0x10) with no data; a CString through x8;
  //   reads only the region. A region with no localization comes back as its key. The two zoom defines are the
  //   CPdxArray<int>s PanCameraToTitle reads (data at +0, count at +0xc), largest extent first.
  place(map.region_database, "__ZN21CAbstractGameDatabaseI27CGeographicalRegionDatabaseE10_pInstanceE");
  place(map.region_name, "__ZNK19CGeographicalRegion16GetNameNoTooltipEv");
  place(map.zoom_extents, "__ZN9NGraphics7NCamera24TITLE_ZOOM_LEVEL_EXTENTSE");
  place(map.zoom_by_extent, "__ZN9NGraphics7NCamera26TITLE_ZOOM_LEVEL_BY_EXTENTE");

  // The orders, as OnRightMouseUp gives a right-click's (read whole 2026-11-21, with every function it calls on that
  // path): for each selected item of type 0, TPdxRef<CUnit>::Lookup (member on the ref, the null unit for none);
  // skip IsControlledByCompanionAI; CalculateUnitOrderType(unit, province, option) (static; option 0 = add to the
  // path, the game passes !Shift; returns 0 new, 1 append, 2 none) and skip 2; CanGetMoveOrder(type) (member; false
  // in combat that cannot retreat, for a gathering army...); the sound: the lambda $_0 (its capture the address of
  // the CUnit*) gives 4 for an embarked army, 3 for an army, 5 for none, and CGameAudio::PlayGameAudioEvent (member
  // on CInterfaceApplication::AccessGameAudio's [+0x878]; 5 plays nothing) plays it; then CMoveUnitCommand C1 on a
  // 0x168-byte buffer (valid-for 1, the unit, the province id, the type, pathfind 2, gathering = !Ctrl),
  // NSession::PostCommand(cmd, 0xe, null) (clones it through its vtable +0x48 and posts the clone: the session's
  // synchronized command, as in multiplayer) and D1. Simulation reads: under the game-state lock.
  Orders& orders = g_table.orders;
  const Lookup order{sv, &g_table.orders_missing};
  order(orders.unit_lookup, "__ZNK7TPdxRefI5CUnitE6LookupEv");
  order(orders.null_unit, "__ZN14TPdxNullObjectI5CUnitE10_pInstanceE");
  order(orders.companion_ai, "__ZNK5CUnit25IsControlledByCompanionAIEv");
  order(orders.order_type, "__ZN16CMoveUnitCommand22CalculateUnitOrderTypeERK5CUnitRK9CProvinceNS_11EArmyOptionE");
  order(orders.can_move, "__ZNK5CUnit15CanGetMoveOrderE14EUnitOrderType");
  order(orders.command, "__ZN16CMoveUnitCommandC1EN13NGameCommands9EValidForE7TPdxRefI5CUnitEi14EUnitOrderType13EPathfindTypeNS_16EGatheringOptionE");
  order(orders.post, "__ZN8NSession11PostCommandI16CMoveUnitCommandEEvRK20CJominiCommandHelperIT_E14CSimpleBitMaskI30EJominiSessionPostCommandFlagsEPKc");
  order(orders.destroy, "__ZN16CMoveUnitCommandD1Ev");
  order(orders.sound_of, "__ZZN23CIngameInterfaceHandler14OnRightMouseUpEvENK3$_0clEv");
  order(orders.game_audio, "__ZN21CInterfaceApplication15AccessGameAudioEv");
  order(orders.play, "__ZN10CGameAudio18PlayGameAudioEventENS_15EGameAudioEventE");
  order(orders.calc_movement, "__ZN21SSelectedMovementInfo15CalcForProvinceERK9CProvince");
  order(orders.movement_tooltip, "__ZNK21SSelectedMovementInfo20BuildMovementTooltipEv");
  // GetLandSpeed, GetWaterSpeed (read whole 2026-11-21): members, x0 the unit; the speed as a CFixedPoint in x0 (the
  //   define's 3 a day with the army's modifiers, the province it stands in, winter, roads, its raid intent; a
  //   fleet's or an embarked army's on water); call only getters and write nothing but their stack.
  order(orders.land_speed, "__ZNK5CUnit12GetLandSpeedEv");
  order(orders.water_speed, "__ZNK5CUnit13GetWaterSpeedEv");

  // The title picks (read whole 2026-11-21). GetProvinceTooltip: member, x0 the window, x1 the CProvince; reads the
  //   confirmation window at +0xc0 and its recipient, then tail-calls BuildProvinceTooltip(province, confirmation,
  //   the window's +0xc8 list, recipient, grant 1 / revoke 0), which returns the CString through x8 (the caller's
  //   buffer): the province's realm and domain lines, its de jure title, then per title of it in the list "You can
  //   grant X" / "You are granting X" (or revoke) with a `#I` click hint, or why not ("Can only grant titles from
  //   your own domain"); writes nothing but the string. SelectTitle: member, x0 the window, x1 the CLandedTitle;
  //   tail-calls SelectTitleForConfirmationWindow(title, [+0xc0]), static: finds the list item (+0xf58 list, items
  //   +0xf60, count +0xf6c, 0x40 bytes, title id at +0x24) of the title, else of its de jure liege (+0x148: a
  //   barony picks its county); if IsSelectable, LandedTitleSelect(item, !IsSelected, false) then
  //   RefreshTargetsAndScope. Returns nothing. Both read the simulation: under the game-state lock, main thread.
  TitlePicks& picks = g_table.picks;
  const Lookup pick{sv, &g_table.picks_missing};
  pick(picks.grant_tooltip, "__ZNK29CGrantTitlesInteractionWindow18GetProvinceTooltipERK9CProvince");
  pick(picks.revoke_tooltip, "__ZNK29CRevokeTitleInteractionWindow18GetProvinceTooltipERK9CProvince");
  pick(picks.grant_select, "__ZN29CGrantTitlesInteractionWindow11SelectTitleERK12CLandedTitle");
  pick(picks.revoke_select, "__ZN29CRevokeTitleInteractionWindow11SelectTitleERK12CLandedTitle");

  // The activity planner's destination (read whole 2026-12-21). GetProvinceTooltip: member, x0 the planner, x1 the
  //   CProvince, the CString through x8: with a phase being edited, CanSelectDestination(province, &reason) and then
  //   ACTIVITY_PLANNER_PHASE_PROVINCE_TOOLTIP with the script's description, or ..._BLOCKED_TOOLTIP with the reason;
  //   without, the travel planner's tooltip in the route stages or ACTIVITY_PLANNER_PROVINCE_TOOLTIP; writes nothing
  //   but the string. CanSelectDestination: member, const, x2 a CString* or null (null: no reason written); false
  //   unless the stage (+0x1980) is 1 or 2 and the province is among the valid ones (+0x1918, sorted, searched)
  //   and the phases allow it; reads the simulation. SelectDestination: member, x1 the province; returns at once
  //   when no phase is edited (+0x1990 null), else writes the province id into the phase, recomputes the phases'
  //   places and the draft travel plan (path searches) and moves the planner on: the planner's draft only, no
  //   command posted. Both callers (the pin's OnClick, the map's OnLeftMouseUp in GUI mode 0x10) ask
  //   CanSelectDestination first. Main thread, under the game-state lock.
  ActivityPicks& act = g_table.activity;
  const Lookup activity{sv, &g_table.activity_missing};
  activity(act.tooltip, "__ZNK16CActivityPlanner18GetProvinceTooltipERK9CProvince");
  activity(act.can_select, "__ZNK16CActivityPlanner20CanSelectDestinationERK9CProvinceP7CString");
  activity(act.select, "__ZN16CActivityPlanner17SelectDestinationERK9CProvince");
}

bool is_text_gfx(const void* gfx) {
  return gfx && g_gfx_typeinfo && g_text_gfx_typeinfo &&
         __dynamic_cast(gfx, g_gfx_typeinfo, g_text_gfx_typeinfo, 0) != nullptr;
}

bool is_dialog(const void* updateable) {
  return updateable && g_updateable_typeinfo && g_dialog_typeinfo &&
         __dynamic_cast(updateable, g_updateable_typeinfo, g_dialog_typeinfo, -1) != nullptr;
}

bool is_a(const void* widget, Class c) {
  const void* type = g_typeinfo[static_cast<int>(c)];
  return widget && type && g_typeinfo[0] && __dynamic_cast(widget, g_typeinfo[0], type, 0) != nullptr;
}

// The loader names an object by its vtable pointer (its symbol table knows every vtable) and hands out one name
// pointer per class. Asking it reads through the kernel; the answer is kept per vtable pointer, so a walk over
// thousands of live widgets asks once per class.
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

std::string class_name(const void* object) {
  const char* mangled = class_key(object);
  if (!mangled) return {};
  auto it = g_class_names.find(mangled);
  if (it != g_class_names.end()) return it->second;
  int status = 0;
  char* d = abi::__cxa_demangle(mangled + 1, nullptr, nullptr, &status);  // skip the Mach-O underscore
  std::string out = d && !std::strncmp(d, "vtable for ", 11) ? d + 11 : mangled;
  std::free(d);
  return g_class_names.emplace(mangled, out).first->second;
}

std::optional<size_t> gfx_sprite(const void* gfx) {
  static const char* g_push_gfx = nullptr;
  static const char* g_image_gfx = nullptr;
  const char* key = class_key(gfx);
  if (!key) return std::nullopt;
  // Compare the text once per class, the pointer after that.
  if (!g_push_gfx && !std::strcmp(key, "__ZTV24CPdxGuiGfxTypePushButton")) g_push_gfx = key;
  if (!g_image_gfx && !std::strcmp(key, "__ZTV25CPdxGuiGfxTypeImageSprite")) g_image_gfx = key;
  if (key == g_push_gfx && known(g_table.at.push_gfx_sprite)) return g_table.at.push_gfx_sprite;
  if (key == g_image_gfx && known(g_table.at.image_gfx_sprite)) return g_table.at.image_gfx_sprite;
  return std::nullopt;
}

std::optional<size_t> down_flag(const void* gfx) {
  const char* key = class_key(gfx);
  if (!key) return std::nullopt;
  // Compare the text once per class, the pointer after that.
  if (!g_toggle_gfx && !std::strcmp(key, "__ZTV30CPdxGuiGfxTypeTogglePushButton")) g_toggle_gfx = key;
  if (!g_updown_gfx && !std::strcmp(key, "__ZTV36CPdxGuiGfxTypeUpDownFramedPushButton")) g_updown_gfx = key;
  if (key == g_toggle_gfx) return g_table.at.toggle_gfx_down;
  if (key == g_updown_gfx) return g_table.at.updown_gfx_down;
  return std::nullopt;
}

// CPdxGuiTooltipEvent on the Mac   [CPdxGuiTooltipHandler::GetNextToolTip]. An empty CPdxGuiTooltip is all zeroes
// here (libc++'s empty string is).
void make_tooltip_event(unsigned char* event, unsigned char* tooltip, float x, float y) {
  struct TooltipEvent {
    void* vptr;
    uint32_t zero, type;
    uint8_t flag, pad[3];  // 1
    float x, y;
    uint32_t pad2;
    void* tooltip;  // CPdxGuiTooltip*, filled in by the widget
  };
  static_assert(sizeof(TooltipEvent) <= kTooltipEventRoom);
  // x, y: the screen position, which CPdxGuiTextWidget::TooltipEvent reads at +0x14 (read whole 2026-11-20)
  const TooltipEvent e{g_table.gui.tooltip_event_vptr, 0, static_cast<uint32_t>(g_table.at.tooltip_event_type), 1, {}, x, y, 0, tooltip};
  std::memcpy(event, &e, sizeof e);
}

std::string live_string(const void* s) {
  if (!s) return {};
  unsigned char b[24];
  std::memcpy(b, s, sizeof b);
  return parse_string(b, [](const char* data, size_t size) { return std::string(data, size); });
}

std::string guarded_string(const void* s) {
  unsigned char b[24];
  if (!s || !g_sv || !g_sv->read(s, b, sizeof b)) return {};
  return parse_string(b, [](const char* data, size_t size) {
    std::string out(size, '\0');
    return g_sv->read(data, out.data(), size) ? out : std::string();
  });
}

}  // namespace ck3::game::binding
