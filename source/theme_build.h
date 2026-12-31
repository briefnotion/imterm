// ***************************************************************************************
//  imterm : theme_build.h
//
//  The theme (imterm_remote/imterm_theme.h) as a program makes it from what it has: the ImGui style it has set (rasfled: SCREEN4's
//  set_screen_default_colors and create) and its colour classes.  The same in rasfled and in imterm; each hands the result to its
//  console screen (TERMINAL_SCREEN::set_theme) whenever the colours change.
// ***************************************************************************************

#ifndef THEME_BUILD_H
#define THEME_BUILD_H

#include "imgui.h"
#include "imterm_theme.h"
#include "screen4_helper.h"

// The colours for an app's own drawing are the six roles rasfled hands out for each base colour, as they are this moment (a fade is in them).
// Button_Height is how high the program would have its apps' buttons, in pixels (imterm's settings); 0: no opinion, the apps use their own.
inline imterm_theme::THEME make_theme(COLOR_COMBOS &Colors, const ImGuiStyle &Style, float Font_Size, float Button_Height = 0.0f)
{
  using namespace imterm_theme;
  THEME theme = from_style(Style);
  theme.FONT_SIZE = Font_Size;
  theme.NUMBERS[(size_t)N_BUTTON_HEIGHT] = Button_Height;
  theme.BASES = BASE_COUNT;
  theme.ROLES_PER_BASE = ROLE_COUNT;
  for (int base = 0; base < BASE_COUNT; base++)
  {
    theme.ROLES.push_back((ImU32)Colors.neo_color_TEXT(base));
    theme.ROLES.push_back((ImU32)Colors.neo_color_BACKGROUND(base));
    theme.ROLES.push_back((ImU32)Colors.neo_color_DIM(base));
    theme.ROLES.push_back((ImU32)Colors.neo_color_STANDARD(base));
    theme.ROLES.push_back((ImU32)Colors.neo_color_STANDARD_V(base));
    theme.ROLES.push_back((ImU32)Colors.neo_color_HOVERED(base));
    theme.ROLES.push_back((ImU32)Colors.neo_color_ACTIVE(base));
  }
  return theme;
}

#endif
