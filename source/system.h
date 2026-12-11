// imterm: the small part of rasfled's system.h that the terminal widget uses.
//  Same names as rasfled (system_data, PROGRAM_TIME, PANEL_CONTROL, SCREEN_DEFAULTS, SCREEN_COMMS,
//  TERMINAL_THREADS) so widgets_terminal.cpp stays the same file in both programs.

#ifndef SYSTEM_H
#define SYSTEM_H

#include <chrono>
#include <cstdio>
#include <deque>
#include <memory>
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
  int TERMINAL_SELECTED = 0;    // Which console is shown (its place in TERMINAL_THREADS).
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
  ImVec2 SIZE_BUTTON_TAB = ImVec2(62.0f, 43.0f);    // (Narrower than rasfled's: nine tabs, Paste, Corpo and Theme fit the window.)
};

// rasfled's message screen.  imterm has none: its messages go to stderr.
struct SCREEN_COMMS_STATE
{
  void printw(const std::string &Line) { fprintf(stderr, "%s\n", Line.c_str()); }
};

struct system_data
{
  PROGRAM_TIME_CLOCK    PROGRAM_TIME;
  PANEL_CONTROL_STATE   PANEL_CONTROL;
  SCREEN_DEFAULTS_STATE SCREEN_DEFAULTS;

  SCREEN_COMMS_STATE    SCREEN_COMMS;

  std::deque<std::unique_ptr<TERMINAL>> TERMINAL_THREADS;    // The consoles, one per tab.

  // Start one more console and show it.  (The "+" button does the same.)
  TERMINAL& add_terminal()
  {
    TERMINAL_THREADS.push_back(std::make_unique<TERMINAL>());
    TERMINAL_THREADS.back()->create();
    PANEL_CONTROL.PANELS.TERMINAL_SELECTED = (int)TERMINAL_THREADS.size() - 1;
    return *TERMINAL_THREADS.back();
  }

  // Take out the consoles whose shell has ended (as rasfled's main loop does).
  void remove_exited_terminals()
  {
    for (int pos = (int)TERMINAL_THREADS.size() - 1; pos >= 0; pos--)
    {
      if (TERMINAL_THREADS[pos]->SHELL_EXITED)
      {
        TERMINAL_THREADS.erase(TERMINAL_THREADS.begin() + pos);
        if (PANEL_CONTROL.PANELS.TERMINAL_SELECTED > pos)
        {
          PANEL_CONTROL.PANELS.TERMINAL_SELECTED--;
        }
      }
    }
    if (PANEL_CONTROL.PANELS.TERMINAL_SELECTED > (int)TERMINAL_THREADS.size() - 1)
    {
      PANEL_CONTROL.PANELS.TERMINAL_SELECTED = (int)TERMINAL_THREADS.size() - 1;
    }
  }
};

#endif
