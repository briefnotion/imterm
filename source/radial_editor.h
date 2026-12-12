// The forms for the radial menu's items (radial_config.h): a new command, a new internal item, and a list of everything in the menu
//  to change, move or take out.  They are one ImGui modal popup over the screen, darkened (not greyed: at night that is a flash), and
//  take the keyboard while they are up.  They know nothing of the terminal or of rasfled.
//
//    RADIAL_EDITOR EDITOR;
//    EDITOR.add({}, true);                 // a form for a new command at the end of the top list
//    EDITOR.edit_menu();                   // or the list
//    ... every frame:
//    EDITOR.draw(config, actions, button_size, middle_of_screen, size_of_screen, style);
//
//  Whoever shows it keeps its own keys to itself while is_open().  Every change is saved at once (config.save()), and what went
//  wrong is in config.ERROR.

#ifndef RADIAL_EDITOR_H
#define RADIAL_EDITOR_H

#include <string>
#include <vector>

#include "imgui.h"

#include "radial_config.h"
#include "radial_menu.h"

// What an internal item can do: KEY is what the file holds, LABEL what is shown.
struct RADIAL_ACTION_INFO
{
  std::string KEY;
  std::string LABEL;
};

class RADIAL_EDITOR
{
  public:

  // The form for a new item, at the end of the list inside the entry at Parent (empty: the top list).  Command: or an internal one.
  void add(const std::vector<int> &Parent, bool Command);
  // The list of everything.
  void edit_menu();

  bool is_open() const { return WANT; }

  // Where the buttons were last drawn.  (For tests, and for whoever wants to point at them.)
  ImVec2 OK_MIDDLE = ImVec2(0.0f, 0.0f);
  ImVec2 CANCEL_MIDDLE = ImVec2(0.0f, 0.0f);
  ImVec2 DONE_MIDDLE = ImVec2(0.0f, 0.0f);
  void close() { WANT = false; }

  // Every frame.  True in the frame something was changed and saved.  Button: a finger's size (rasfled's SIZE_BUTTON).
  bool draw(RADIAL_CONFIG &Config, const std::vector<RADIAL_ACTION_INFO> &Actions, ImVec2 Button, ImVec2 Middle, ImVec2 Area,
            const RADIAL_STYLE &Style);

  private:

  enum class VIEW_OF { NONE, LIST, FORM };

  VIEW_OF VIEW = VIEW_OF::NONE;
  VIEW_OF BACK_TO = VIEW_OF::NONE;      // where a form goes when it is done: the list it came from, or away
  bool WANT = false;
  bool SHOWN = false;                   // ImGui has the popup open
  bool FIRST = false;                   // the form has just come up: the name takes the keyboard

  // The form.
  bool ADDING = true;
  std::vector<int> WHERE;               // adding: the entry whose list it goes in.  Otherwise: the entry.
  MENU_ENTRY WORK;
  char NAME[64] = "";
  char PATH[1024] = "";
  char TEXT[2048] = "";

  // The list.
  std::vector<int> SURE;                // the entry whose Delete was tapped once
  std::string MESSAGE;

  ImVec4 DIM_BEFORE = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);

  void put_away();
  void open_form(bool Adding, const std::vector<int> &Where, const MENU_ENTRY &Entry, VIEW_OF Back);
  bool form(RADIAL_CONFIG &Config, const std::vector<RADIAL_ACTION_INFO> &Actions, ImVec2 Button);
  bool list(RADIAL_CONFIG &Config, const std::vector<RADIAL_ACTION_INFO> &Actions, ImVec2 Button, float Height);
};

#endif
