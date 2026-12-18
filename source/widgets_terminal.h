// ***************************************************************************************
// *
// *    Core       | Everything within this document is proprietary to Core Dynamics.
// *    Dynamics   | Any unauthorized duplication will be subject to prosecution.
// *
// *    Department : (R+D)^2                        Name: widgets_terminal.h
// *       Sub Dept: Programming
// *    Location ID: 856-45B
// *                                                      (c) 2856 - 2859 Core Dynamics
// ***************************************************************************************

#ifndef WIDGETS_TERMINAL_H
#define WIDGETS_TERMINAL_H

//#include <stdio.h>
#include <string>
#include <vector>
#include <mutex>
#ifndef _WIN32
#include <unistd.h>
#include <pty.h>
#endif
#include <thread>
#include <vector>
#include <filesystem> // For std::filesystem::exists
#include <functional>
#include <memory>
#include <unordered_map>

// Rasfled Includes
#include "system.h"
#include "screen4_helper.h"
#include "widgets.h"
#include "animate.h"
#include "cell_colors.h"
#include "gesture.h"
#include "ok_cancel.h"
#include "radial_menu.h"
#include "radial_config.h"
#include "radial_editor.h"
#include "imgui_layer.h"
#include "imterm_theme.h"

// IMGui Includes
#include "imgui.h"

using namespace std;

// ---------------------------------------------------------------------------------------

// What the screen needs of the graphics for an ImGui app running in a console (its pictures and its font are textures).  The host makes
//  them: this file knows no graphics library.  CREATE makes an empty RGBA texture and gives its handle (0: it could not); UPDATE puts
//  pixels (RGBA, W x H) at X, Y in it; DESTROY lets it go.  All are called from the drawing thread.  Without them an app is not shown.
struct LAYER_TEXTURES
{
  std::function<uint64_t(int, int)> CREATE;
  std::function<void(uint64_t, int, int, int, int, const uint8_t *)> UPDATE;
  std::function<void(uint64_t)> DESTROY;
};

class TERMINAL_SCREEN
{
  private:  
  
  char input[256];

  TIMED_IS_READY  CURSOR_BLINK;
  bool            CURSOR_ON = false;

  // The room for text in a console panel, set by display() for display_terminal().
  ImVec2 AREA = ImVec2(0.0f, 0.0f);

  // Whether a console panel has a border (see set_panel_border).
  bool PANEL_BORDER = true;

  // Sliding between consoles (as vtmux does it).  The consoles sit side by side in a row, in tab order, and the view is a place on that
  //  row: 1.0 is the second console, 1.4 is part of the way to the third.
  ANIMATE_VALUE SLIDE;                  // The place on the row.
  bool          SLIDE_STARTED = false;  // (false until the first console has been shown)
  int           SLIDE_COUNT = 0;        // How many consoles there were.
  bool          SLIDING = false;

  // Where the view is this frame.  Starts a slide when another console has been selected.
  float slide_place(system_data &sdSysData);


  // Corpo mode: the colors of this frame, and the fade into and out of it (see corpo_colors.h).
  CORPO_PALETTE CORPO;
  NEO_COLOR CORPO_FADE;

  // Scratch space for drawing a row, kept between frames.
  std::vector<std::vector<TERMINAL_CELL>> ALL_CELLS;
  std::vector<std::vector<CELL_STYLE>> ALL_STYLES;
  std::string RUN_TEXT;

  // Draw the rows of the screen with the draw list: backgrounds, then letters in runs of one style, then the cursor.
  //  Call with the terminal's BUF_MUTEX held and the console font pushed.
  void draw_rows(system_data &sdSysData, TERMINAL &Term, ImVec2 Origin, float Cell_W, float Cell_H, int Rows, int Cols,
                 const std::function<void()> &Between_Backgrounds_And_Letters);

  // The mouse and the finger.  The left button (a finger is one) is sorted into gestures (gesture.h).  Taps, drags, the other buttons
  //  and the wheel go to a program that has asked for the mouse (unless Shift is held); a long press and a swipe are never passed on.
  POINTER_GESTURE POINTER;
  std::vector<POINTER_GESTURE::EVENT> POINTER_EVENTS;
  ImVec2      TEXT_ORIGIN = ImVec2(0.0f, 0.0f);     // Where the selected console's text was drawn this frame, and its cells' size.
  ImVec2      TEXT_CELL = ImVec2(0.0f, 0.0f);
  TERMINAL*   PROGRAM_HAS = nullptr;                // The console whose program was told a button went down, and not yet up.
  int         PROGRAM_BUTTON = 0;
  int         PROGRAM_COL = 0;                      // The cell last reported.
  int         PROGRAM_ROW = 0;

  // Hovered, Active: of the area behind the consoles.  Term: the selected console, nullptr when there is none.
  void pointer_terminal(system_data &sdSysData, TERMINAL *Term, bool Hovered, bool Active);

  // The console that many places along (-1: the one before, 1: the one after), round from either end.
  void turn_console(system_data &sdSysData, int Step);

  // imterm's own gestures.  A swipe left brings in the next console, right the one before; down makes a new one, up closes the one
  //  on the screen (not the only one).
  // A long press puts up the radial menu (radial_menu.h), round the finger; moving onto an item and letting go does it.
  //  What is in it is the user's (radial_config.h), kept in a file, and changed by the forms in radial_editor.h.
  RADIAL_MENU   MENU;
  RADIAL_MENU::HAND MENU_HAND = RADIAL_MENU::HAND::RIGHT;
  RADIAL_CONFIG MENU_CONFIG;
  RADIAL_EDITOR MENU_EDITOR;
  bool          MENU_LOADED = false;                // (the file is read at the first long press)
  TERMINAL*     MENU_FOR = nullptr;                 // The console it was opened on.  (Only compared.)

  struct MENU_ACTION                                // What the program added for the "internal" items (add_action)
  {
    std::string KEY;
    std::string LABEL;
    std::function<void()> RUN;
  };
  std::vector<MENU_ACTION> MENU_ACTIONS;

  // What each ID the menu gives back stands for.  (Rebuilt with the menu at every long press; ID 0 is nothing.)
  struct MENU_TARGET
  {
    enum class DO { RUN, ADD_COMMAND, ADD_INTERNAL, EDIT, LEAVE };
    DO WHAT = DO::RUN;
    std::vector<int> PATH;                          // RUN: the entry.  ADD: the entry whose list it goes in.
  };
  std::vector<MENU_TARGET> MENU_TARGETS;
  LAYER_TEXTURES LAYER_HOOKS;
  std::vector<vtmux::Tile> PICTURE_ROW;             // (scratch: one row of pictures)

  // The theme the program gives its apps (imterm_theme.h), and the message made of it (with the corpo state) that each app is told.
  imterm_theme::THEME THEME_CURRENT;
  bool THEME_SET = false;
  uint32_t THEME_REVISION = 0;                      // counts the changes of THEME_CURRENT
  std::string THEME_MESSAGE;                        // the theme as the apps are told it
  uint32_t THEME_MESSAGE_ID = 0;                    // which message it is (counts)
  uint32_t THEME_MESSAGE_REVISION = 0;              // what it was made from
  float THEME_MESSAGE_BLEND = -1.0f;
  uint32_t THEME_MESSAGE_CORPO_THEME = 0;
  int menu_target(MENU_TARGET::DO What, const std::vector<int> &Path);
  std::vector<RADIAL_ITEM> menu_list(TERMINAL &Term, const std::vector<MENU_ENTRY> &Items, const std::vector<int> &Parent);
  std::vector<RADIAL_ACTION_INFO> action_infos() const;
  bool action_enabled(const std::string &Key, TERMINAL &Term) const;
  void run_action(const std::string &Key, TERMINAL &Term);
  void run_menu_item(system_data &sdSysData, TERMINAL &Term, const MENU_TARGET &Target);
  RADIAL_STYLE menu_style(system_data &sdSysData) const;

  // An ImGui app in a console (imgui_layer.h): its textures are made here, where the graphics are, and its frame is drawn in place of the text.
  void layer_textures(TERMINAL &Term);              // Do the texture work that is waiting.
  void layer_release(TERMINAL &Term);               // The console is going: let go of its textures.
  // Sixel pictures (the engine keeps them; they are textures made here, where the graphics are).  Both with the screen locked.
  void draw_pictures(TERMINAL &Term, ImDrawList *List, ImVec2 Origin, float Cell_W, float Cell_H, int Rows);
  void draw_layer(ImDrawList *List, TERMINAL &Term, const imterm_wire::FRAME &Frame, ImVec2 Origin, ImVec2 Size);
  void layer_tell_theme(TERMINAL &Term);            // The theme, when it changed (or the app is new).  Before the size, so the first frame has it.
  void layer_tell_size(TERMINAL &Term, ImVec2 Size, float Cell_W, float Cell_H);     // How big its window is, when that changed (or the app is new).
  void layer_pointer(system_data &sdSysData, TERMINAL &Term, bool Hovered, bool Active);   // The pointer while an app is showing.

  void long_press(system_data &sdSysData, TERMINAL &Term, ImVec2 At);
  // The menu while it is up: what is under the pointer, doing what was chosen, and drawing it.
  void menu_terminal(system_data &sdSysData, TERMINAL *Term, bool Held, bool Active);
  void swipe(system_data &sdSysData, POINTER_GESTURE::DIRECTION Way);


  // --- Selecting, copying, pasting ---
  // With the mouse not a program's (or Shift held): drag selects, a double tap a word, a triple tap a line, and what is selected is
  //  copied at once.  Ctrl+Shift+C or Ctrl+Insert copies it again (as does Copy in the menu); Ctrl+Shift+V, Shift+Insert, the middle button or Paste in the menu
  //  pastes.  A copy a program asks for (OSC 52) goes to the clipboard too.
  struct TEXT_PLACE
  {
    uint64_t LINE = 0;                              // (see TERMINAL::read_line: stays with the text as it scrolls)
    int      COL = 0;
  };
  TERMINAL*   SELECT_TERM = nullptr;                // The console with a selection.  (Only compared, never followed.)
  TEXT_PLACE  SELECT_ANCHOR;                        // Where it started, and where it has got to.
  TEXT_PLACE  SELECT_HEAD;
  bool        SELECTING = false;                    // A drag is under way.
  std::string SELECT_TEXT;                          // What was selected: if the screen no longer says that, the mark is taken off.
  unsigned long LAST_SCROLL_TIME = 0;
  unsigned long LAST_TAP_TIME = 0;
  ImVec2      LAST_TAP = ImVec2(0.0f, 0.0f);
  int         TAPS = 0;                             // 1, 2 (a word), 3 (a line)
  unsigned long DOUBLE_TAP_MS = 300;          // A second tap within this of the first selects a word.

  void selection_range(TEXT_PLACE &First, TEXT_PLACE &Last) const;
  std::string selected_text(TERMINAL &Term);
  void select_word_or_line(TERMINAL &Term, TEXT_PLACE At, bool Whole_Line);
  void copy_selection(TERMINAL &Term);              // SELECT_TEXT from the screen, and to the clipboard.
  void clear_selection();
  void paste_clipboard(TERMINAL &Term);

  // The keys, and the wheel when no program has the mouse, to the selected console.
  void keyboard_terminal(system_data &sdSysData, TERMINAL &Term);

  // --- A console opening or closing, as vtmux shows it: in two steps ---
  // Opening: the old console goes off to the left, then the new one comes down from the top.  Closing: the closed one drops off the
  //  top, then the one that takes its place comes in from the side it was on.
  enum class CHANGE { NONE, OPENING, CLOSING };
  CHANGE        CHANGING = CHANGE::NONE;
  ANIMATE_VALUE CHANGE_PART;                        // 0 to 1: the first half is the old one leaving, the second the new one arriving.
  TERMINAL*     CHANGE_FROM = nullptr;              // Opening: the console that was on the screen.  (Only compared.)
  TERMINAL*     CHANGE_TO = nullptr;                // The one arriving.  Another being selected ends the animation.
  float         CLOSE_SIDE = -1.0f;                 // Closing: -1: its replacement comes from the left, 1: from the right.
  std::unique_ptr<TERMINAL> LEAVING;                // The closed console, kept until it has gone off the screen.

  // Making or closing one by hand (a swipe, "+") is asked about first (ok_cancel.h).  A shell that exits is not.
  OK_CANCEL_BOX ASK;
  TERMINAL*     ASK_TO_CLOSE = nullptr;             // The console the question is about (nullptr: it is about a new one).

  void ask_new_console(system_data &sdSysData);
  void ask_close_console(system_data &sdSysData);   // The one on the screen, unless it is the only one.
  // The question, over Middle; does what was agreed to.
  void answer_question(system_data &sdSysData, ImVec2 Middle);

  void start_change(system_data &sdSysData, CHANGE What);
  void end_change();

  // One console, drawn in the current window.
  void display_terminal(system_data &sdSysData, TERMINAL &Term);

  public:  

  // The rest of the console's fonts: half-width katakana merged into FONT_CONSOLE, and its bold, italic and bold italic.  Call right
  //  after FONT_CONSOLE (and what is merged into it) has been added, Size being its size.  A font that is not installed is left out.
  static void load_fonts(system_data &sdSysData, float Size);

  // Draw all changes to Panel.
  void display(system_data &sdSysData);

  // A new console, to the right of the one on the screen, and selected.  False if there are nine already.
  bool new_console(system_data &sdSysData);

  // Take a console out; its shell is hung up (once it has gone from the screen).
  void close_console(system_data &sdSysData, int Pos);

  // Take out the consoles whose shell has ended.  Once a frame, from the main loop.
  void close_exited(system_data &sdSysData);

  // Where the radial menu's items are kept (radial_config.h), as a JSON file.  Before the first long press.  Empty: not kept.
  void set_menu_file(const std::string &Path);

  // The graphics for an ImGui app running in a console (see LAYER_TEXTURES above).  Before one runs.
  void set_layer_textures(LAYER_TEXTURES Hooks) { LAYER_HOOKS = std::move(Hooks); }

  // The look the program hands down to the apps that run in its consoles (see imterm_theme.h): its style and colours.  Call it whenever they
  //  change (rasfled: where it sets its screen colours); one that is the same as the last is ignored.  Every app is told, and told again when
  //  it changes.  Not called: apps keep their own.
  void set_theme(const imterm_theme::THEME &Theme);

  // Where the text (and an ImGui app's window) starts on the screen, as of the last frame.
  ImVec2 text_origin() const { return TEXT_ORIGIN; }
  // The long press menu is drawn where the hand that holds the press does not cover it (see radial_menu.h): RIGHT (the default) leaves
  //  the lower right empty, LEFT the lower left, BOTH the lower half.  Call set_long_press(false) for no menu at all: a long press is then
  //  only a press held, and nothing comes of it.
  void set_menu_hand(RADIAL_MENU::HAND Hand) { MENU_HAND = Hand; }
  void set_long_press(bool On) { POINTER.LONG_PRESS_MS = On ? 500 : 0xFFFFFFFFul; }
  // The console panel is drawn with the program's border (the default: rasfled's look, where the console is one panel among others).
  //  A program whose whole window is the console, such as imterm, calls set_panel_border(false): the border would only repeat the window's edge.
  //  (Without a border a panel has no padding of its own: the window that holds it supplies it.)
  void set_panel_border(bool On) { PANEL_BORDER = On; }
  // Something the "internal" items of the menu can do besides Copy and Paste.  Key is what the file holds, Label what is shown.
  void add_action(const std::string &Key, const std::string &Label, std::function<void()> Run);
  RADIAL_CONFIG& menu_config() { return MENU_CONFIG; }
  RADIAL_EDITOR& menu_editor() { return MENU_EDITOR; }

  const OK_CANCEL_BOX& question_box() const { return ASK; }
  const RADIAL_MENU& radial_menu() const { return MENU; }

  // Whether the last frame drawn was part of a slide: the program should then draw every frame it can.
  bool is_sliding() const { return SLIDING; }

};
// ---------------------------------------------------------------------------------------

#endif