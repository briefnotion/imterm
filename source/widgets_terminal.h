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

  // The keys and the mouse wheel, to the selected console.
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