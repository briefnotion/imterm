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

// Rasfled Includes
#include "system.h"
#include "screen4_helper.h"
#include <functional>
#include "widgets.h"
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

  // Buttons (imterm: only the graphics order button is left)
  TIMED_IS_READY SHOW_BUTTONS_TIMER;
  bool SHOW_BUTTONS = false;
  // (imterm: single instance.  rasfled's tab buttons for several terminals are gone.)

  // When the console shows ReGIS graphics: true, the graphics are drawn over the text
  //  (the text under them is hidden); false, the text is drawn over the graphics, so the
  //  cards and names of a program can be read.  A button next to the tab buttons
  //  switches it.
  bool GRAPHICS_ON_TOP = false;
  BUTTON_TOGGLE_COLOR BC_GRAPHICS_ORDER;

  // The room the terminal has, set by display() for display_terminal().
  ImVec2 AREA = ImVec2(0.0f, 0.0f);

  // How cells are colored (see cell_colors.h): one color as rasfled's console, or the cells' own colors and attributes.
  bool COLOR_MODE = false;
  BUTTON_TOGGLE_COLOR BC_COLOR_MODE;

  // Corpo mode: the colors of this frame, and the fade into and out of it (see corpo_colors.h).
  BUTTON_TOGGLE_COLOR BC_CORPO;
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

  void display_terminal(system_data &sdSysData, TERMINAL &Term);

  public:  

  void set_color_mode(bool On) { COLOR_MODE = On; }

  // Draw all changes to Panel.
  void display(system_data &sdSysData);

};
// ---------------------------------------------------------------------------------------

#endif