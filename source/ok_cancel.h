// A question with two buttons, OK and Cancel, over the middle of the screen.  For any routine that wants a yes before it acts:
//
//    BOX.ask("Do the thing?");                                  // once, to put it up
//    if (BOX.draw(sdSysData, middle) == OK_CANCEL_BOX::ANSWER::OK) { ... }   // every frame, from the same window each time
//
//  While it is up nothing under it can be clicked or touched (it is an ImGui modal popup), and the screen behind is darkened:
//  ImGui's own way is to grey it, which at night is a flash of light.  Enter is OK and Esc is Cancel.  The
//  buttons are rasfled's SIZE_BUTTON, and its colors: the one that acts, and the one that does not.  Whoever shows it must keep
//  its own keys to itself while is_open().

#ifndef OK_CANCEL_H
#define OK_CANCEL_H

#include <string>

#include "system.h"
#include "screen4_helper.h"
#include "widgets.h"

#include "imgui.h"

class OK_CANCEL_BOX
{
  public:

  enum class ANSWER { NONE, OK, CANCEL };

  ImVec2 OK_MIDDLE = ImVec2(0.0f, 0.0f);          // Where the buttons were last drawn.
  ImVec2 CANCEL_MIDDLE = ImVec2(0.0f, 0.0f);

  void ask(const std::string &Question)
  {
    QUESTION = Question;
    OPEN = true;
  }

  // Take it down without an answer.
  void close() { OPEN = false; }

  bool is_open() const { return OPEN; }

  // Middle: where on the screen its middle goes.  The answer comes back once, in the frame it is given.
  ANSWER draw(system_data &sdSysData, ImVec2 Middle)
  {
    static const char *NAME = "##ok_cancel";
    ANSWER answer = ANSWER::NONE;

    if (OPEN && SHOWN == false)
    {
      DIM_BEFORE = ImGui::GetStyle().Colors[ImGuiCol_ModalWindowDimBg];
      ImGui::OpenPopup(NAME);
      SHOWN = true;
    }
    if (SHOWN == false)
    {
      return answer;
    }

    ImGui::GetStyle().Colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.6f);
    ImGui::SetNextWindowPos(Middle, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal(NAME, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize |
                                              ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav))
    {
      const ImVec2 size = sdSysData.SCREEN_DEFAULTS.SIZE_BUTTON;
      const float apart = size.x;                         // room between them, for a finger
      const float buttons = size.x * 2.0f + apart;
      const float asked = ImGui::CalcTextSize(QUESTION.c_str()).x;
      const float width = asked > buttons ? asked : buttons;
      const float left = ImGui::GetCursorPosX();

      ImGui::SetCursorPosX(left + (width - asked) * 0.5f);
      ImGui::TextUnformatted(QUESTION.c_str());
      ImGui::Spacing();

      ImGui::SetCursorPosX(left + (width - buttons) * 0.5f);
      if (BC_OK.button_toggle_color(sdSysData, "OK", "OK", true, RAS_RED, RAS_BLUE, size))
      {
        answer = ANSWER::OK;
      }
      OK_MIDDLE = ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5f,
                         (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f);
      ImGui::SameLine(0.0f, apart);
      if (BC_CANCEL.button_toggle_color(sdSysData, "Cancel", "Cancel", false, RAS_RED, RAS_BLUE, size))
      {
        answer = ANSWER::CANCEL;
      }
      CANCEL_MIDDLE = ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5f,
                             (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f);

      if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))
      {
        answer = ANSWER::OK;
      }
      else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
      {
        answer = ANSWER::CANCEL;
      }

      if (answer != ANSWER::NONE || OPEN == false)
      {
        ImGui::CloseCurrentPopup();
        put_away();
      }
      ImGui::EndPopup();
    }
    else
    {
      // Something else closed it.
      answer = OPEN ? ANSWER::CANCEL : ANSWER::NONE;
      put_away();
    }

    return answer;
  }

  private:

  std::string QUESTION;
  bool OPEN = false;              // wanted
  bool SHOWN = false;             // ImGui has it open
  ImVec4 DIM_BEFORE = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);      // The style's own, put back after.

  // (The dimming color is looked up when the frame ends, so it cannot be pushed and popped round the box.)
  void put_away()
  {
    OPEN = false;
    SHOWN = false;
    ImGui::GetStyle().Colors[ImGuiCol_ModalWindowDimBg] = DIM_BEFORE;
  }

  BUTTON_TOGGLE_COLOR BC_OK;
  BUTTON_TOGGLE_COLOR BC_CANCEL;
};

#endif
