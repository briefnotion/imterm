// imterm: the small part of rasfled's system.h that the terminal widget uses.
//  Same names as rasfled (system_data, PROGRAM_TIME, PANEL_CONTROL, SCREEN_DEFAULTS) so
//  widgets_terminal.cpp stays the same file in both programs.  The difference: one terminal,
//  TERMINAL_THREAD, where rasfled keeps a list, TERMINAL_THREADS.

#ifndef SYSTEM_H
#define SYSTEM_H

#include <chrono>
#include <string>

#include "imgui.h"
#include "screen4_helper.h"
#include "terminal.h"

struct PROGRAM_TIME_CLOCK
{
  std::chrono::steady_clock::time_point START = std::chrono::steady_clock::now();
  unsigned long FRAME_TIME = 0;

  // Milliseconds since the program started, as of the start of this frame.
  unsigned long current_frame_time() { return FRAME_TIME; }

  void update_frame_time()
  {
    FRAME_TIME = (unsigned long)std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - START).count();
  }
};

struct PANELS_STATE
{
  int TERMINAL_SELECTED = 0;    // (rasfled: which tab.  Not used by imterm.)
};

struct PANEL_CONTROL_STATE
{
  ImFont* FONT_CONSOLE = nullptr;
  ImFont* FONT_CONSOLE_BOLD = nullptr;           // The same font in bold, italic and both (nullptr: not loaded, the plain one is used).
  ImFont* FONT_CONSOLE_ITALIC = nullptr;
  ImFont* FONT_CONSOLE_BOLD_ITALIC = nullptr;
  PANELS_STATE PANELS;

  COLOR_COMBOS COLOR_SELECT;    // All working colors (rasfled's own classes; the same name and place as in rasfled).

  // rasfled turns its own keyboard commands off while the terminal has the keyboard.
  //  imterm has no other commands.
  void console_disable() {}
};

struct SCREEN_DEFAULTS_STATE
{
  ImGuiWindowFlags flags_c = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoScrollbar;
  ImVec2 SIZE_BUTTON_TAB = ImVec2(100.0f, 43.0f);
};

struct system_data
{
  PROGRAM_TIME_CLOCK    PROGRAM_TIME;
  PANEL_CONTROL_STATE   PANEL_CONTROL;
  SCREEN_DEFAULTS_STATE SCREEN_DEFAULTS;

  TERMINAL              TERMINAL_THREAD;    // The one terminal.
};

#endif
