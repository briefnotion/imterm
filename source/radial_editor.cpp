// The radial menu's forms (see radial_editor.h).

#include "radial_editor.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace
{
  const char *POPUP = "##radial_editor";

  ImVec4 scaled(ImU32 Color, float By)
  {
    ImVec4 c = ImGui::ColorConvertU32ToFloat4(Color);
    return ImVec4(c.x * By, c.y * By, c.z * By, c.w);
  }

  void copy_in(char *To, size_t Size, const std::string &From)
  {
    std::strncpy(To, From.c_str(), Size - 1);
    To[Size - 1] = '\0';
  }

  std::string label_of(const MENU_ENTRY &Entry, const std::vector<RADIAL_ACTION_INFO> &Actions)
  {
    if (Entry.TYPE == MENU_ENTRY::TYPE_OF::COMMAND)
    {
      return Entry.NAME + (Entry.SUB ? "  >" : "");
    }
    for (const RADIAL_ACTION_INFO &action : Actions)
    {
      if (action.KEY == Entry.ACTION)
      {
        return action.LABEL;
      }
    }
    return Entry.ACTION + " (not here)";
  }

  ImVec2 middle_of_item()
  {
    return ImVec2((ImGui::GetItemRectMin().x + ImGui::GetItemRectMax().x) * 0.5f, (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f);
  }

  // The text cut short, with two dots, to fit in Room pixels.
  std::string shorter(std::string Text, float Room)
  {
    if (ImGui::CalcTextSize(Text.c_str()).x <= Room)
    {
      return Text;
    }
    while (Text.size() > 1)
    {
      do
      {
        Text.pop_back();
      } while (Text.size() > 1 && ((unsigned char)Text.back() & 0xC0) == 0x80);
      if (ImGui::CalcTextSize((Text + "..").c_str()).x <= Room)
      {
        break;
      }
    }
    return Text + "..";
  }

  bool blank(const char *Text)
  {
    for (const char *c = Text; *c != '\0'; c++)
    {
      if (*c != ' ' && *c != '\t')
      {
        return false;
      }
    }
    return true;
  }
}

void RADIAL_EDITOR::add(const std::vector<int> &Parent, bool Command)
{
  MENU_ENTRY entry;
  entry.TYPE = Command ? MENU_ENTRY::TYPE_OF::COMMAND : MENU_ENTRY::TYPE_OF::INTERNAL;
  open_form(true, Parent, entry, VIEW == VIEW_OF::LIST ? VIEW_OF::LIST : VIEW_OF::NONE);
}

void RADIAL_EDITOR::edit_menu()
{
  VIEW = VIEW_OF::LIST;
  BACK_TO = VIEW_OF::NONE;
  SURE.clear();
  MESSAGE.clear();
  WANT = true;
}

void RADIAL_EDITOR::open_form(bool Adding, const std::vector<int> &Where, const MENU_ENTRY &Entry, VIEW_OF Back)
{
  ADDING = Adding;
  WHERE = Where;
  WORK = Entry;
  copy_in(NAME, sizeof NAME, Entry.NAME);
  copy_in(PATH, sizeof PATH, Entry.CD_PATH);
  copy_in(TEXT, sizeof TEXT, Entry.TEXT);
  VIEW = VIEW_OF::FORM;
  BACK_TO = Back;
  FIRST = true;
  WANT = true;
}

void RADIAL_EDITOR::put_away()
{
  WANT = false;
  SHOWN = false;
  VIEW = VIEW_OF::NONE;
  ImGui::GetStyle().Colors[ImGuiCol_ModalWindowDimBg] = DIM_BEFORE;
}

bool RADIAL_EDITOR::draw(RADIAL_CONFIG &Config, const std::vector<RADIAL_ACTION_INFO> &Actions, ImVec2 Button, ImVec2 Middle,
                         ImVec2 Area, const RADIAL_STYLE &Style)
{
  bool changed = false;

  if (WANT && SHOWN == false)
  {
    DIM_BEFORE = ImGui::GetStyle().Colors[ImGuiCol_ModalWindowDimBg];
    ImGui::OpenPopup(POPUP);
    SHOWN = true;
  }
  if (SHOWN == false)
  {
    return false;
  }

  ImGui::GetStyle().Colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.6f);

  const float width = std::clamp(Button.x * 9.0f, 360.0f, Area.x * 0.96f);
  const float height = VIEW == VIEW_OF::FORM ? std::min(Area.y * 0.96f, Button.y * 6.5f + 150.0f) : Area.y * 0.96f;
  ImGui::SetNextWindowPos(Middle, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(width, height), ImGuiCond_Always);

  // The colors the menu has, and room for a finger.
  ImGui::PushStyleColor(ImGuiCol_Button, scaled(Style.ITEM, 1.0f));
  ImGui::PushStyleColor(ImGuiCol_ButtonHovered, scaled(Style.UNDER, 1.0f));
  ImGui::PushStyleColor(ImGuiCol_ButtonActive, scaled(Style.UNDER, 1.0f));
  ImGui::PushStyleColor(ImGuiCol_FrameBg, scaled(Style.ITEM, 0.4f));
  ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, scaled(Style.ITEM, 0.55f));
  ImGui::PushStyleColor(ImGuiCol_FrameBgActive, scaled(Style.ITEM, 0.7f));
  ImGui::PushStyleColor(ImGuiCol_CheckMark, ImGui::ColorConvertU32ToFloat4(Style.TEXT));
  ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.03f, 0.03f, 0.03f, 0.98f));
  ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10.0f, 9.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.0f, 9.0f));
  ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, std::max(24.0f, Button.x * 0.35f));

  if (ImGui::BeginPopupModal(POPUP, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
                                             ImGuiWindowFlags_NoSavedSettings))
  {
    changed = VIEW == VIEW_OF::FORM ? form(Config, Actions, Button) : list(Config, Actions, Button, height);

    if (WANT == false)
    {
      ImGui::CloseCurrentPopup();
      put_away();
    }
    ImGui::EndPopup();
  }
  else
  {
    put_away();                                          // something else closed it
  }

  ImGui::PopStyleVar(3);
  ImGui::PopStyleColor(8);
  return changed;
}

bool RADIAL_EDITOR::form(RADIAL_CONFIG &Config, const std::vector<RADIAL_ACTION_INFO> &Actions, ImVec2 Button)
{
  const bool command = WORK.TYPE == MENU_ENTRY::TYPE_OF::COMMAND;
  bool changed = false;

  ImGui::TextUnformatted(command ? (ADDING ? "New command" : "Edit command") : (ADDING ? "New internal item" : "Edit internal item"));
  ImGui::Separator();

  bool possible = false;
  if (command)
  {
    ImGui::TextUnformatted("Name");
    ImGui::SetNextItemWidth(-1.0f);
    if (FIRST && ADDING)              // (an old name is not selected for the typing to replace)
    {
      ImGui::SetKeyboardFocusHere();
    }
    FIRST = false;
    ImGui::InputText("##name", NAME, sizeof NAME);

    ImGui::Checkbox("Change directory first", &WORK.CD);
    if (WORK.CD)
    {
      ImGui::SetNextItemWidth(-1.0f);
      ImGui::InputTextWithHint("##path", "/path/to/the/directory", PATH, sizeof PATH);
    }

    ImGui::TextUnformatted("Type this");
    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputText("##text", TEXT, sizeof TEXT);

    ImGui::Checkbox("Press Enter after", &WORK.ENTER);

    // Deeper than the menu goes: no more below it.
    const int depth = (int)WHERE.size() + (ADDING ? 1 : 0);
    const bool deepest = depth >= RADIAL_CONFIG::MAX_DEPTH;
    if (deepest)
    {
      WORK.SUB = false;
    }
    ImGui::BeginDisabled(deepest);
    ImGui::Checkbox("Has sub items", &WORK.SUB);
    ImGui::EndDisabled();
    if (WORK.SUB == false && WORK.ITEMS.empty() == false)
    {
      ImGui::TextDisabled("Its sub items go when this is saved.");
    }
    possible = blank(NAME) == false;
  }
  else
  {
    ImGui::TextUnformatted("What it does");
    for (const RADIAL_ACTION_INFO &action : Actions)
    {
      const bool chosen = WORK.ACTION == action.KEY;
      if (chosen)
      {
        ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonHovered));
      }
      if (ImGui::Button((action.LABEL + "##" + action.KEY).c_str(), ImVec2(-1.0f, Button.y * 0.6f)))
      {
        WORK.ACTION = action.KEY;
      }
      if (chosen)
      {
        ImGui::PopStyleColor();
      }
    }
    possible = WORK.ACTION.empty() == false;
  }

  ImGui::Separator();
  bool ok = false;
  bool cancel = false;
  ImGui::BeginDisabled(possible == false);
  ok = ImGui::Button("OK", Button);
  OK_MIDDLE = middle_of_item();
  ImGui::EndDisabled();
  ImGui::SameLine(0.0f, Button.x);
  cancel = ImGui::Button("Cancel", Button);
  CANCEL_MIDDLE = middle_of_item();
  if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
  {
    cancel = true;
  }

  if (ok)
  {
    WORK.NAME = NAME;
    WORK.CD_PATH = PATH;
    WORK.TEXT = TEXT;
    if (command == false)
    {
      WORK.NAME.clear();
    }
    if (ADDING)
    {
      std::vector<MENU_ENTRY> *into = WHERE.empty() ? &Config.ITEMS : nullptr;
      MENU_ENTRY *parent = WHERE.empty() ? nullptr : Config.entry_at(WHERE);
      if (parent != nullptr)
      {
        parent->SUB = true;
        into = &parent->ITEMS;
      }
      if (into != nullptr && (int)into->size() < RADIAL_CONFIG::MAX_ITEMS)
      {
        into->push_back(WORK);
      }
    }
    else if (MENU_ENTRY *entry = Config.entry_at(WHERE))
    {
      if (WORK.SUB == false)
      {
        WORK.ITEMS.clear();
      }
      else
      {
        WORK.ITEMS = entry->ITEMS;
      }
      *entry = WORK;
    }
    MESSAGE = Config.save() ? std::string() : "Not saved: " + Config.ERROR;
    changed = true;
  }
  if (ok || cancel)
  {
    VIEW = BACK_TO;
    if (VIEW == VIEW_OF::NONE)
    {
      WANT = false;
    }
  }
  return changed;
}

bool RADIAL_EDITOR::list(RADIAL_CONFIG &Config, const std::vector<RADIAL_ACTION_INFO> &Actions, ImVec2 Button, float Height)
{
  enum class DO { NONE, EDIT, UP, DOWN, REMOVE, ADD_COMMAND, ADD_INTERNAL };
  DO what = DO::NONE;
  std::vector<int> path;                                 // what it is done to

  // The title, and Done beside it, so the list gets all the height.
  const float row = std::max(40.0f, Button.y * 0.55f);
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Edit the menu");
  ImGui::SameLine(ImGui::GetWindowWidth() - Button.x - ImGui::GetStyle().WindowPadding.x);
  const bool done = ImGui::Button("Done", ImVec2(Button.x, row)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false);
  DONE_MIDDLE = middle_of_item();
  if (Config.ERROR.empty() == false)
  {
    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.3f, 1.0f), "%s", Config.ERROR.c_str());
  }
  else if (MESSAGE.empty() == false)
  {
    ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.3f, 1.0f), "%s", MESSAGE.c_str());
  }
  ImGui::Separator();

  const float small = std::max(Button.x * 0.8f, ImGui::CalcTextSize("Delete").x + 28.0f);
  const float wide = ImGui::CalcTextSize("+ Command").x + 28.0f;
  // Where the buttons of a row start: all at the right, the name has what is left.
  const float names_end = ImGui::GetWindowWidth() - (small * 4.0f + ImGui::GetStyle().ItemSpacing.x * 3.0f) -
                          ImGui::GetStyle().ScrollbarSize - ImGui::GetStyle().WindowPadding.x * 2.0f - 8.0f;
  if (ImGui::BeginChild("##entries", ImVec2(0.0f, Height - ImGui::GetCursorPosY() - 16.0f), 0, 0))
  {
    // The list at Parent (an entry's, or the top one), and all inside it.
    struct DRAW
    {
      RADIAL_CONFIG &CONFIG;
      const std::vector<RADIAL_ACTION_INFO> &ACTIONS;
      std::vector<int> &SURE;
      float ROW, SMALL, WIDE, NAMES_END;
      DO &WHAT;
      std::vector<int> &PATH;

      void list(std::vector<MENU_ENTRY> &Items, std::vector<int> Parent)
      {
        for (int i = 0; i < (int)Items.size(); i++)
        {
          std::vector<int> here = Parent;
          here.push_back(i);
          ImGui::PushID(i);

          ImGui::AlignTextToFramePadding();
          ImGui::TextUnformatted(shorter(label_of(Items[(size_t)i], ACTIONS), NAMES_END - ImGui::GetCursorPosX() - 8.0f).c_str());
          ImGui::SameLine(NAMES_END);

          const ImVec2 size(SMALL, ROW);
          if (ImGui::Button("Edit", size)) { WHAT = DO::EDIT; PATH = here; }
          ImGui::SameLine();
          ImGui::BeginDisabled(i == 0);
          if (ImGui::Button("Up", size)) { WHAT = DO::UP; PATH = here; }
          ImGui::EndDisabled();
          ImGui::SameLine();
          ImGui::BeginDisabled(i + 1 >= (int)Items.size());
          if (ImGui::Button("Down", size)) { WHAT = DO::DOWN; PATH = here; }
          ImGui::EndDisabled();
          ImGui::SameLine();
          const bool sure = SURE == here;
          if (ImGui::Button(sure ? "Sure?" : "Delete", size))
          {
            if (sure)
            {
              WHAT = DO::REMOVE;
              PATH = here;
            }
            else
            {
              SURE = here;
            }
          }

          if (Items[(size_t)i].TYPE == MENU_ENTRY::TYPE_OF::COMMAND && Items[(size_t)i].SUB)
          {
            ImGui::Indent(24.0f);
            list(Items[(size_t)i].ITEMS, here);
            ImGui::Unindent(24.0f);
          }
          ImGui::PopID();
        }

        if ((int)Items.size() < RADIAL_CONFIG::MAX_ITEMS)
        {
          ImGui::PushID((int)Items.size() + 1000);
          const ImVec2 size(WIDE, ROW);
          if (ImGui::Button("+ Command", size)) { WHAT = DO::ADD_COMMAND; PATH = Parent; }
          ImGui::SameLine();
          if (ImGui::Button("+ Internal", size)) { WHAT = DO::ADD_INTERNAL; PATH = Parent; }
          ImGui::PopID();
        }
        ImGui::Spacing();
      }
    } drawing{Config, Actions, SURE, row, small, wide, names_end, what, path};
    drawing.list(Config.ITEMS, {});
  }
  ImGui::EndChild();


  // What was tapped, now the list is not being walked.
  bool changed = false;
  if (what != DO::NONE && what != DO::REMOVE)
  {
    SURE.clear();
  }
  switch (what)
  {
    case DO::EDIT:
      if (const MENU_ENTRY *entry = Config.entry_at(path))
      {
        open_form(false, path, *entry, VIEW_OF::LIST);
      }
      break;
    case DO::UP:
    case DO::DOWN:
      if (std::vector<MENU_ENTRY> *items = Config.list_of(path))
      {
        const int at = path.back();
        const int to = what == DO::UP ? at - 1 : at + 1;
        if (to >= 0 && to < (int)items->size())
        {
          std::swap((*items)[(size_t)at], (*items)[(size_t)to]);
          changed = true;
        }
      }
      break;
    case DO::REMOVE:
      if (std::vector<MENU_ENTRY> *items = Config.list_of(path))
      {
        if (path.back() >= 0 && path.back() < (int)items->size())
        {
          items->erase(items->begin() + path.back());
          changed = true;
        }
      }
      SURE.clear();
      break;
    case DO::ADD_COMMAND:
    case DO::ADD_INTERNAL:
      add(path, what == DO::ADD_COMMAND);
      break;
    case DO::NONE:
      break;
  }
  if (changed)
  {
    MESSAGE = Config.save() ? std::string() : "Not saved: " + Config.ERROR;
  }
  if (done)
  {
    WANT = false;
  }
  return changed;
}
