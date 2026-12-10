// imterm: the two small classes of rasfled's widgets.h / fled_time.h that the terminal widget holds.
#ifndef WIDGETS_H
#define WIDGETS_H

#include <string>
#include "system.h"
#include "screen4_helper.h"

using namespace std;

// Ready when the time has reached READY_TIME (as in rasfled's fled_time).
class TIMED_IS_READY
{
  unsigned long READY_TIME = 0;

  public:
  void set(unsigned long current_time, int delay) { READY_TIME = current_time + (unsigned long)delay; }
  bool is_ready(unsigned long current_time) { return current_time >= READY_TIME; }
};

// A toggle button: red when on, blue when off.  (rasfled's draws its own colors.)
class BUTTON_TOGGLE_COLOR
{
  public:
  bool button_toggle_color(system_data &sdSysData, string True_Value_Text, string False_Value_Text,
                           bool Toggle, int True_Color, int False_Color, ImVec2 Size)
  {
    (void)True_Color; (void)False_Color;

    ImVec4 color = Toggle ? ImVec4(0.9f, 0.1f, 0.1f, 1.0f) : ImVec4(0.1f, 0.1f, 0.9f, 1.0f);
    if (sdSysData.PANEL_CONTROL.COLOR_SELECT.void_color_v())
    {
      color = sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_STANDARD(RAS_BLUE);     // (the theme color)
      color.w = Toggle ? 0.9f : 0.5f;
    }
    ImGui::PushStyleColor(ImGuiCol_Button, color);
    const bool pressed = ImGui::Button(((Toggle ? True_Value_Text : False_Value_Text) + "##imterm_toggle").c_str(), Size);
    ImGui::PopStyleColor();

    return pressed;
  }
};

#endif
