// imterm: from rasfled2's screen4.cpp, the routine that gives ImGui's windows, panels and buttons rasfled's colors, unchanged.
//  rasfled calls it at the start and again while any color is fading; main.cpp does the same.  Three tab colors go by their newer ImGui names here.
//  (rasfled has this already: nothing here needs to go back to it.)

#include "screen4.h"

void SCREEN4::set_screen_default_colors(system_data &sdSysData)
{
  //sdSysData.PANEL_CONTROL.COLOR_SELECT.init(sdSysData.PROGRAM_TIME.current_frame_time(), 1.0f);
  
  ImGuiStyle& style = ImGui::GetStyle();

  ImColor background = sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_BACKGROUND(RAS_BLUE);
  ImColor dim = sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_DIM(RAS_BLUE);
  ImColor standard = sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_STANDARD(RAS_BLUE);
  ImColor hovered = sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_HOVERED(RAS_BLUE);
  ImColor active = sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_ACTIVE(RAS_BLUE);

  //style.Colors[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 1.0f);

  style.Colors[ImGuiCol_Text] = sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_TEXT(RAS_WHITE);

  style.Colors[ImGuiCol_TitleBg] = standard;
  style.Colors[ImGuiCol_TitleBgActive] = active;
  style.Colors[ImGuiCol_TitleBgCollapsed] = background;

  style.Colors[ImGuiCol_FrameBg] = background;
  style.Colors[ImGuiCol_FrameBgHovered] = hovered;
  style.Colors[ImGuiCol_FrameBgActive] = active;

  style.Colors[ImGuiCol_Border] = background;
  style.Colors[ImGuiCol_BorderShadow] = sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_BACKGROUND(RAS_YELLOW);

  style.Colors[ImGuiCol_CheckMark] = standard;

  style.Colors[ImGuiCol_SliderGrab] = active;
  style.Colors[ImGuiCol_SliderGrabActive] = active;

  style.Colors[ImGuiCol_Button] = standard;
  style.Colors[ImGuiCol_ButtonHovered] = hovered;
  style.Colors[ImGuiCol_ButtonActive] = active;

  style.Colors[ImGuiCol_Header] = standard;
  style.Colors[ImGuiCol_HeaderActive] = active;

  style.Colors[ImGuiCol_TableHeaderBg] = background;
  style.Colors[ImGuiCol_TableBorderLight] = dim;
  style.Colors[ImGuiCol_TableBorderStrong] = standard;
  style.Colors[ImGuiCol_TableRowBg] = dim;
  style.Colors[ImGuiCol_TableRowBgAlt] = standard;

  style.Colors[ImGuiCol_Separator] = sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_STANDARD(RAS_WHITE);
  style.Colors[ImGuiCol_SeparatorHovered] = sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_HOVERED(RAS_WHITE);
  style.Colors[ImGuiCol_SeparatorActive] = sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_ACTIVE(RAS_WHITE);

  style.Colors[ImGuiCol_ResizeGrip] = standard;
  style.Colors[ImGuiCol_ResizeGripHovered] = hovered;
  style.Colors[ImGuiCol_ResizeGripActive] = active;

  //style.Colors[ImGuiCol_ScrollbarBg] = active;
  style.Colors[ImGuiCol_ScrollbarGrab] = dim;
  style.Colors[ImGuiCol_ScrollbarGrabHovered] = hovered;
  style.Colors[ImGuiCol_ScrollbarGrabActive] = active;

  style.Colors[ImGuiCol_Tab] = standard;
  style.Colors[ImGuiCol_TabHovered] = hovered;
  style.Colors[ImGuiCol_TabSelected] = active;
  style.Colors[ImGuiCol_TabDimmed] = background;
  style.Colors[ImGuiCol_TabDimmedSelected] = active;

  style.Colors[ImGuiCol_TextSelectedBg] = background;

  style.Colors[ImGuiCol_NavHighlight] = standard;
}
