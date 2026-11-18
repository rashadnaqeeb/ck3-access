#pragma once
// The game's interface objects, behind names. Everything the mod knows about the insides of CPdxGui* lives in
// gui.cpp: which functions it calls (resolved by name when the core starts) and where members sit (the layout
// table, per platform and per game build). The rest of the mod sees widgets only through these functions.
//
// A Widget is a live pointer into the game. NEVER keep one across frames: the game frees widgets whenever it likes.
// Hold an identity (a name, a path) and find the widget again.
//
// Reading is the default. The two functions that CALL INTO THE ENGINE are marked: click() and tooltip().
// Game thread only.
#include <string>
#include <vector>

struct Services;

namespace ck3::game {

using Widget = void*;

// Resolves every name the GUI layer needs. False = the layer is off (`error` says which names are missing or which
// self-check failed) and every function below returns empty.
bool init(const Services* sv, std::string* error);
bool ready();

// The GUI context's root widget, whose children are the layers; null before the game has a GUI.
Widget root();
// Whether `w` points at an object whose class the game's symbol table knows (one guarded read). Everything below
// assumes it was checked: children() and parent() only ever return checked widgets.
bool is_widget(Widget w);

std::string class_name(Widget w);   // "CPdxGuiTextbox"
std::string name(Widget w);         // the .gui file's name for it; often empty
bool hidden(Widget w);              // this widget's own flag; a visible widget under a hidden one is still unseen
bool disabled(Widget w);
std::vector<Widget> children(Widget w);
Widget parent(Widget w);
bool is_text(Widget w);             // CPdxGuiTextWidget or below
bool is_button(Widget w);           // CPdxGuiButtonBase or below (CPdxGuiButtonGroup is one)
bool is_window(Widget w);           // CPdxGuiWindow or below: one of the game's windows
// A text widget's formatted source (core/game_text.h cleans it). Empty for anything else.
std::string raw_text(Widget w);

// CALLS THE ENGINE: the game's own click handler for a button, with no modifier keys: its click callbacks and its
// click sound. It does not check the disabled flag; the caller must.
void click(Widget button);

// CALLS THE ENGINE: asks the widget for its tooltip the way the engine does when the mouse rests on it, with no
// mouse. May make the game build and cache a tooltip widget. Returns the tooltip's formatted source text; for a
// tooltip that is a widget of its own, the texts inside it, one per line.
std::string tooltip(Widget w);

}  // namespace ck3::game
