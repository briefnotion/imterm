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
#include <unistd.h>
#include <pty.h>
#include <thread>
#include <vector>
#include <filesystem> // For std::filesystem::exists
#include <functional>

// Rasfled Includes
#include "system.h"
#include "screen4_helper.h"
#include "widgets.h"
#include "animate.h"
#include "cell_colors.h"
#include "gesture.h"

// IMGui Includes
#include "imgui.h"

using namespace std;

// ---------------------------------------------------------------------------------------

class TERMINAL_SCREEN
{
  private:  
  
  char input[256];

  TIMED_IS_READY  CURSOR_BLINK;
  bool            CURSOR_ON = false;

  // Buttons
  TIMED_IS_READY SHOW_BUTTONS_TIMER;
  bool SHOW_BUTTONS = false;
  vector<BUTTON_TOGGLE_COLOR> BC_TERMINAL_SELECT_BUTTONS;
  BUTTON_TOGGLE_COLOR BC_PASTE;
#ifdef TERMINAL_THEME_BUTTONS
  BUTTON_TOGGLE_COLOR BC_CORPO;               // (imterm: rasfled switches corpo mode from its own panels.)
#endif

  // The room for text in a console panel, set by display() for display_terminal().
  ImVec2 AREA = ImVec2(0.0f, 0.0f);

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

  // imterm's own gestures.
  void long_press(system_data &sdSysData);
  void swipe(system_data &sdSysData, POINTER_GESTURE::DIRECTION Way);

  void show_buttons(system_data &sdSysData);

  // --- Selecting, copying, pasting ---
  // With the mouse not a program's (or Shift held): drag selects, a double tap a word, a triple tap a line, and what is selected is
  //  copied at once.  Ctrl+Shift+C or Ctrl+Insert copies it again; Ctrl+Shift+V, Shift+Insert, the middle button or the Paste button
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
  bool          BUTTONS_DUE = false;                // A tap shows the buttons, once it is clear that no second tap is coming.
  unsigned long DOUBLE_TAP_MS = 300;

  void selection_range(TEXT_PLACE &First, TEXT_PLACE &Last) const;
  std::string selected_text(TERMINAL &Term);
  void select_word_or_line(TERMINAL &Term, TEXT_PLACE At, bool Whole_Line);
  void copy_selection(TERMINAL &Term);              // SELECT_TEXT from the screen, and to the clipboard.
  void clear_selection();
  void paste_clipboard(TERMINAL &Term);

  // The keys, and the wheel when no program has the mouse, to the selected console.
  void keyboard_terminal(system_data &sdSysData, TERMINAL &Term);

  // One console, drawn in the current window.
  void display_terminal(system_data &sdSysData, TERMINAL &Term);

  public:  

  // The rest of the console's fonts: half-width katakana merged into FONT_CONSOLE, and its bold, italic and bold italic.  Call right
  //  after FONT_CONSOLE (and what is merged into it) has been added, Size being its size.  A font that is not installed is left out.
  static void load_fonts(system_data &sdSysData, float Size);

  // Draw all changes to Panel.
  void display(system_data &sdSysData);

  // Whether the last frame drawn was part of a slide: the program should then draw every frame it can.
  bool is_sliding() const { return SLIDING; }

};
// ---------------------------------------------------------------------------------------

#endif