// ***************************************************************************************
// *
// *    Core       | Everything within this document is proprietary to Core Dynamics.
// *    Dynamics   | Any unauthorized duplication will be subject to prosecution.
// *
// *    Department : (R+D)^2                        Name: widgets_terminal.cpp
// *       Sub Dept: Programming
// *    Location ID: 856-45B
// *                                                      (c) 2856 - 2859 Core Dynamics
// ***************************************************************************************

#ifndef WIDGETS_TERMINAL_CPP
#define WIDGETS_TERMINAL_CPP

#include "widgets_terminal.h"

#include <unordered_set>
#include "regis_draw.h"
#include "font_files.h"

#include <cmath>
#include <fstream>
#include <iostream>

// ---------------------------------------------------------------------------------------
// Fonts

// What the bold and italic console fonts hold: Latin, Greek, punctuation, box drawing and blocks.  Less than FONT_CONSOLE, on purpose:
//  before ImGui 1.92 every font of the program is drawn into one texture, and a Pi 3 cannot make one taller than 2048 pixels.  Loading
//  these three with all of the console's characters needed 4096, and no text at all would have shown.  A character not listed here is
//  drawn with FONT_CONSOLE.
static const ImWchar CONSOLE_VARIANT_RANGES[] =
{
  0x0020, 0x00FF,       // Basic Latin
  0x0370, 0x03FF,       // Greek
  0x2000, 0x206F,       // General Punctuation
  0x2500, 0x259F,       // Box Drawing, Block Elements
  0,
};

static bool console_variant_has(char32_t Code_Point)
{
#if IMGUI_VERSION_NUM >= 19200
  // (From ImGui 1.92 the fonts load characters as they are used: there is no texture to keep small.)
  (void)Code_Point;
  return true;
#else
  for (int i = 0; CONSOLE_VARIANT_RANGES[i] != 0; i += 2)
  {
    if (Code_Point >= CONSOLE_VARIANT_RANGES[i] && Code_Point <= CONSOLE_VARIANT_RANGES[i + 1])
    {
      return true;
    }
  }
  return false;
#endif
}

void TERMINAL_SCREEN::load_fonts(system_data &sdSysData, float Size)
{
  ImGuiIO &io = ImGui::GetIO();

  // Half-width katakana (matrix screens), from Noto Sans CJK, made as wide as one cell.  Only those 63 characters.
  static const ImWchar katakana_ranges[] = { 0xFF61, 0xFF9F, 0 };
  static std::vector<char> katakana_font;       // (ImGui reads from it while it builds, and may again: it is kept.)
  const std::string katakana_path = font_file_path(FONT_FILE::CJK);

  if (std::filesystem::exists(katakana_path))
  {
    std::ifstream file(katakana_path, std::ios::binary);
    katakana_font.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
  }

  if (katakana_font.empty())
  {
    sdSysData.SCREEN_COMMS.printw("[Warning] NotoSansCJK not found. Used for console katakana.");
    sdSysData.SCREEN_COMMS.printw("  To Install: sudo apt install fonts-noto-cjk");
    std::cerr << "[Warning] NotoSansCJK not found.  To Install: sudo apt install fonts-noto-cjk" << std::endl;
  }
  else
  {
    io.Fonts->Build();    // The width of "A" is needed.
    const float mono_width = sdSysData.PANEL_CONTROL.FONT_CONSOLE->CalcTextSizeA(Size, FLT_MAX, 0.0f, "A").x;

    ImFontConfig config;
    config.MergeMode = true;                    // into the last font added: FONT_CONSOLE
    config.GlyphMinAdvanceX = mono_width;
    config.GlyphMaxAdvanceX = mono_width;
    config.FontDataOwnedByAtlas = false;
    config.FontNo = 0;                          // Noto Sans CJK JP
    io.Fonts->AddFontFromMemoryTTF(katakana_font.data(), (int)katakana_font.size(), Size, &config, katakana_ranges);
  }

  auto load = [&](const char *Path) -> ImFont*
  {
    if (std::filesystem::exists(Path) == false)
    {
      return nullptr;
    }
    return io.Fonts->AddFontFromFileTTF(Path, Size, nullptr, CONSOLE_VARIANT_RANGES);
  };

  sdSysData.PANEL_CONTROL.FONT_CONSOLE_BOLD        = load(font_file_path(FONT_FILE::MONO_BOLD).c_str());
  sdSysData.PANEL_CONTROL.FONT_CONSOLE_ITALIC      = load(font_file_path(FONT_FILE::MONO_ITALIC).c_str());
  sdSysData.PANEL_CONTROL.FONT_CONSOLE_BOLD_ITALIC = load(font_file_path(FONT_FILE::MONO_BOLD_ITALIC).c_str());

  io.Fonts->Build();
}

// ---------------------------------------------------------------------------------------

void TERMINAL_SCREEN::draw_rows(system_data &sdSysData, TERMINAL &Term, ImVec2 Origin, float Cell_W, float Cell_H, int Rows, int Cols,
                                const std::function<void()> &Between_Backgrounds_And_Letters)
{
  // Every row is drawn from its cells, with the draw list: ImGui's text calls draw one color per call, but a draw list call takes the
  //  color with it, so a row is a few runs of cells with the same style.  Where each run starts is worked out from its column
  //  (column * cell width), not from the text before it.
  ImDrawList *list = ImGui::GetWindowDrawList();
  const CORPO_PALETTE &corpo = CORPO;
  // Ordinary text and the cursor: the text color, or on the way to the corpo white.
  const ImU32 default_fg = corpo_mix(ImGui::GetColorU32(ImGuiCol_Text), corpo.WHITE, corpo.BLEND);
  const ImU32 own_text_color = ImGui::GetColorU32(ImGuiCol_Text);

  auto font_for = [&](const CELL_STYLE &Style) -> ImFont*
  {
    ImFont *font = sdSysData.PANEL_CONTROL.FONT_CONSOLE;
    if (Style.BOLD && Style.ITALIC && sdSysData.PANEL_CONTROL.FONT_CONSOLE_BOLD_ITALIC != nullptr)
    {
      font = sdSysData.PANEL_CONTROL.FONT_CONSOLE_BOLD_ITALIC;
    }
    else if (Style.BOLD && sdSysData.PANEL_CONTROL.FONT_CONSOLE_BOLD != nullptr)
    {
      font = sdSysData.PANEL_CONTROL.FONT_CONSOLE_BOLD;
    }
    else if (Style.ITALIC && sdSysData.PANEL_CONTROL.FONT_CONSOLE_ITALIC != nullptr)
    {
      font = sdSysData.PANEL_CONTROL.FONT_CONSOLE_ITALIC;
    }
    return font;
  };

  // Two passes.  All the backgrounds go first and then all the letters, so that no background covers the letters of the row above it
  //  (a letter may reach past its cell: tall and low glyphs, underlines).
  ALL_CELLS.resize((size_t)Rows);
  ALL_STYLES.resize((size_t)Rows);

  for (int row = 0; row < Rows; row++)
  {
    std::vector<TERMINAL_CELL> &row_cells = ALL_CELLS[(size_t)row];
    std::vector<CELL_STYLE> &row_styles = ALL_STYLES[(size_t)row];
    Term.get_row(row, CURSOR_ON && SLIDING == false, row_cells);
    const int cols = std::min(Cols, (int)row_cells.size());
    const float y = Origin.y + (float)row * Cell_H;

    row_styles.resize((size_t)cols);

    // The selected cells are shown the other way round.
    if (SELECT_TERM == &Term)
    {
      TEXT_PLACE first;
      TEXT_PLACE last;
      selection_range(first, last);
      const uint64_t line = Term.view_first_line() + (uint64_t)row;
      if (line >= first.LINE && line <= last.LINE)
      {
        int from = line == first.LINE ? first.COL : 0;
        int to = line == last.LINE ? std::min(last.COL, cols - 1) : cols - 1;
        std::vector<TERMINAL_CELL> &cells = ALL_CELLS[(size_t)row];
        if (from > 0 && from < cols && (cells[(size_t)from].ATTRS & vtmux::ATTR_WIDE_TAIL))
        {
          from--;                                     // (a wide character is selected whole)
        }
        if (to >= 0 && to + 1 < cols && (cells[(size_t)(to + 1)].ATTRS & vtmux::ATTR_WIDE_TAIL))
        {
          to++;
        }
        for (int col = from; col <= to; col++)
        {
          cells[(size_t)col].REVERSE = !cells[(size_t)col].REVERSE;
        }
      }
    }

    for (int col = 0; col < cols; col++)
    {
      row_styles[(size_t)col] = resolve_cell_style_corpo(row_cells[(size_t)col], own_text_color, CURSOR_ON && SLIDING == false, corpo);
    }

    // Backgrounds: one rectangle for each run of cells with the same one.
    for (int col = 0; col < cols;)
    {
      if (row_styles[(size_t)col].HAS_BG == false)
      {
        col++;
        continue;
      }
      int end = col + 1;
      while (end < cols && row_styles[(size_t)end].same_background(row_styles[(size_t)col]))
      {
        end++;
      }
      list->AddRectFilled(ImVec2(Origin.x + (float)col * Cell_W, y), ImVec2(Origin.x + (float)end * Cell_W, y + Cell_H),
                          row_styles[(size_t)col].BG);
      col = end;
    }

  }

  // The layers, bottom to top: backgrounds, ReGIS graphics, letters.  So the drawn lines show over a
  //  cell's background color, and the letters over the lines.
  if (Between_Backgrounds_And_Letters)
  {
    Between_Backgrounds_And_Letters();
  }

  for (int row = 0; row < Rows; row++)
  {
    const std::vector<TERMINAL_CELL> &row_cells = ALL_CELLS[(size_t)row];
    const std::vector<CELL_STYLE> &row_styles = ALL_STYLES[(size_t)row];
    const int cols = std::min(Cols, (int)row_cells.size());
    const float y = Origin.y + (float)row * Cell_H;

    // Letters: one draw call for each run of cells with the same style.  A wide character takes two columns and ends its run
    //  (the font may draw it narrower, and what follows must still start on its own column).
    for (int col = 0; col < cols;)
    {
      if (row_cells[(size_t)col].ATTRS & vtmux::ATTR_WIDE_TAIL)
      {
        col++;
        continue;
      }

      const CELL_STYLE &style = row_styles[(size_t)col];
      const int start = col;
      bool ink = false;
      const bool in_variants = console_variant_has(row_cells[(size_t)col].CH);
      RUN_TEXT.clear();

      while (col < cols)
      {
        const TERMINAL_CELL &cell = row_cells[(size_t)col];
        if ((cell.ATTRS & vtmux::ATTR_WIDE_TAIL) || row_styles[(size_t)col].same_text_style(style) == false ||
            ((style.BOLD || style.ITALIC) && console_variant_has(cell.CH) != in_variants))
        {
          break;
        }

        terminal_append_utf8(RUN_TEXT, cell.CH);
        if (cell.CH != U' ')
        {
          ink = true;
        }
        col++;

        if (cell.ATTRS & vtmux::ATTR_WIDE)
        {
          col++;                                     // its second column
          break;
        }
      }

      if (style.INVISIBLE)
      {
        continue;
      }

      const float x0 = Origin.x + (float)start * Cell_W;
      const float x1 = Origin.x + (float)std::min(col, cols) * Cell_W;

      if (ink)
      {
        list->AddText(in_variants ? font_for(style) : sdSysData.PANEL_CONTROL.FONT_CONSOLE, Cell_H, ImVec2(x0, y), style.FG, RUN_TEXT.c_str(), RUN_TEXT.c_str() + RUN_TEXT.size());
      }
      if (style.UNDERLINE)
      {
        list->AddLine(ImVec2(x0, y + Cell_H - 1.5f), ImVec2(x1, y + Cell_H - 1.5f), style.FG, 1.0f);
      }
      if (style.STRIKE)
      {
        list->AddLine(ImVec2(x0, y + Cell_H * 0.5f), ImVec2(x1, y + Cell_H * 0.5f), style.FG, 1.0f);
      }
    }

    // Cursors that are not blocks (a block is the cell in reverse, above).
    for (int col = 0; col < cols; col++)
    {
      const int cursor = row_cells[(size_t)col].CURSOR;
      if (cursor == 2)
      {
        list->AddRectFilled(ImVec2(Origin.x + (float)col * Cell_W, y + Cell_H - 2.0f), ImVec2(Origin.x + (float)(col + 1) * Cell_W, y + Cell_H), default_fg);
      }
      else if (cursor == 3)
      {
        list->AddRectFilled(ImVec2(Origin.x + (float)col * Cell_W, y), ImVec2(Origin.x + (float)col * Cell_W + 2.0f, y + Cell_H), default_fg);
      }
    }
  }
}

// ---------------------------------------------------------------------------------------

// A key's sequence with the modifiers held, the way xterm sends them:  ESC [ 1 ; m A  for the arrows and  ESC [ n ; m ~  for the keys
//  that end in "~", where m is 1, plus 1 for Shift, 2 for Alt and 4 for Ctrl.  (vtmux switches consoles on Alt with the arrows,
//  ESC [ 1 ; 3 C and D.)
static std::string terminal_modified_key(const std::string &Sequence, bool Shift, bool Alt, bool Ctrl)
{
  const int modifiers = 1 + (Shift ? 1 : 0) + (Alt ? 2 : 0) + (Ctrl ? 4 : 0);
  if (modifiers == 1 || Sequence.empty())
  {
    return Sequence;
  }

  // An arrow, as ESC [ X or ESC O X.
  if (Sequence.size() == 3 && Sequence[0] == '\x1B' && Sequence[2] >= 'A' && Sequence[2] <= 'D')
  {
    return "\x1B[1;" + std::to_string(modifiers) + Sequence[2];
  }
  if (Sequence.size() > 2 && Sequence[0] == '\x1B' && Sequence.back() == '~')
  {
    return Sequence.substr(0, Sequence.size() - 1) + ";" + std::to_string(modifiers) + "~";
  }
  if (Sequence == "\x09")
  {
    return Shift ? "\x1B[Z" : Sequence;                    // Shift+Tab
  }
  // Enter, Backspace, Ctrl+letter and the like: Alt puts ESC in front.
  if (Alt && Sequence[0] != '\x1B')
  {
    return "\x1B" + Sequence;
  }
  return Sequence;
}

// ---------------------------------------------------------------------------------------

void TERMINAL_SCREEN::keyboard_terminal(system_data &sdSysData, TERMINAL &Term)
{
  // Disable main program terminal input:
  sdSysData.PANEL_CONTROL.console_disable();

  // Gather keyboard input
  {
    static const int FKEY_PARAMS[] = 
    {
      11, // F1: ESC [ 1 1 ~
      12, // F2: ESC [ 1 2 ~
      13, // F3: ESC [ 1 3 ~
      14, // F4: ESC [ 1 4 ~
      15, // F5: ESC [ 1 5 ~
      17, // F6: ESC [ 1 7 ~
      18, // F7: ESC [ 1 8 ~
      19, // F8: ESC [ 1 9 ~
      20, // F9: ESC [ 2 0 ~
      21, // F10: ESC [ 2 1 ~
      23, // F11: ESC [ 2 3 ~
      24  // F12: ESC [ 2 4 ~
    };

    {
      // 1. Handle Special Keys (Arrows, F-Keys, Enter, Backspace, Control Sequences)

      // Use a string buffer to capture the command, ensuring only ONE special key is processed per frame.
      std::string command_to_send;

      // --- Looking back through the scrollback (these keys are not sent to the shell) ---
      // Shift+PageUp / Shift+PageDown: a page (one line less, so a line stays in view).  Shift+Home: the oldest line.  Shift+End: the live
      //  screen.  The mouse wheel: three lines a notch.  Typing anything else shows the live screen again (send_command does that).
      {
        ImGuiIO &scroll_io = ImGui::GetIO();
        int page = 0;
        {
          const std::unique_lock<std::mutex> lock = Term.lock_screen();
          page = std::max(1, Term.rows() - 1);
        }

        if (scroll_io.KeyShift)
        {
          if (ImGui::IsKeyPressed(ImGuiKey_PageUp, true))
          {
            Term.scroll_view(page);
          }
          else if (ImGui::IsKeyPressed(ImGuiKey_PageDown, true))
          {
            Term.scroll_view(-page);
          }
          else if (ImGui::IsKeyPressed(ImGuiKey_Home, false))
          {
            Term.scroll_view_to_top();
          }
          else if (ImGui::IsKeyPressed(ImGuiKey_End, false))
          {
            Term.scroll_view_to_live();
          }
        }

        bool program_takes_wheel = false;
        {
          const std::unique_lock<std::mutex> lock = Term.lock_screen();
          program_takes_wheel = Term.mouse_tracking() != 0 && Term.view_offset() == 0 && scroll_io.KeyShift == false;
        }
        if (scroll_io.MouseWheel != 0.0f && program_takes_wheel == false && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows))
        {
          Term.scroll_view((int)std::lround(scroll_io.MouseWheel * 3.0f));
        }
      }

      // Determine the current cursor key mode to send the correct sequence
      bool app_cursor_mode = false;
      {
        const std::unique_lock<std::mutex> lock = Term.lock_screen();
        app_cursor_mode = Term.application_cursor_keys();
      }

      // Sequences (Normal: CSI, Application: SS3)
      const char* up_seq    = app_cursor_mode ? "\x1BOA" : "\x1B[A";
      const char* down_seq  = app_cursor_mode ? "\x1BOB" : "\x1B[B";
      const char* right_seq = app_cursor_mode ? "\x1BOC" : "\x1B[C";
      const char* left_seq  = app_cursor_mode ? "\x1BOD" : "\x1B[D";

      // Alt and Left or Right change consoles (see display()), and are not sent to the shell.
      const bool console_keys = ImGui::GetIO().KeyAlt && ImGui::GetIO().KeyCtrl == false && ImGui::GetIO().KeyShift == false;

      // Copy and paste: these are not sent to the shell.
      const bool ctrl = ImGui::GetIO().KeyCtrl;
      const bool shift = ImGui::GetIO().KeyShift;
      if ((ctrl && shift && ImGui::IsKeyPressed(ImGuiKey_C, false)) || (ctrl && shift == false && ImGui::IsKeyPressed(ImGuiKey_Insert, false)))
      {
        if (SELECT_TERM == &Term && SELECT_TEXT.empty() == false)
        {
          ImGui::SetClipboardText(SELECT_TEXT.c_str());
        }
      }
      else if ((ctrl && shift && ImGui::IsKeyPressed(ImGuiKey_V, false)) || (ctrl == false && shift && ImGui::IsKeyPressed(ImGuiKey_Insert, false)))
      {
        paste_clipboard(Term);
      }
      // --- Arrow Keys for Navigation (Prioritized 1) ---
      else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true))
      {
        command_to_send = up_seq;
      }
      else if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true))
      {
        command_to_send = down_seq;
      }
      else if (console_keys == false && ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true))
      {
        command_to_send = left_seq;
      }
      else if (console_keys == false && ImGui::IsKeyPressed(ImGuiKey_RightArrow, true))
      {
        command_to_send = right_seq;
      }

      // --- Standard Control Characters (Prioritized 2) ---
      // Enter/Return
      else if (ImGui::IsKeyPressed(ImGuiKey_Enter, true))
      {
        // Send Carriage Return (\r), standard input for execution
        command_to_send = std::string("\r");
      }
      // Backspace
      else if (ImGui::IsKeyPressed(ImGuiKey_Backspace, true))
      {
        // Send ASCII 127 (DEL), which acts as a backspace in a shell
        command_to_send = std::string("\x7F");
      }
      // Delete: the key that deletes the character under the cursor (ESC [ 3 ~, as xterm sends it), and repeats while it is held.
      //  (It sent Ctrl+D before, which an empty prompt takes as end of input and closes the shell on.)
      else if (ImGui::IsKeyPressed(ImGuiKey_Delete, true))
      {
        command_to_send = "\x1B[3~";
      }
      // ESCAPE KEY (Sends single byte \x1B)
      else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
      {
        command_to_send = std::string("\x1B");
      }

      // --- Navigation/Editing Keys (CSI P ~) (Prioritized 3) ---
      // Home: ESC [ 1 ~
      else if (ImGui::IsKeyPressed(ImGuiKey_Home, false) && ImGui::GetIO().KeyShift == false)
      {
        command_to_send = "\x1B[1~";
      }
      // Insert: ESC [ 2 ~
      else if (ImGui::IsKeyPressed(ImGuiKey_Insert, false) && ctrl == false && shift == false)
      {
        command_to_send = "\x1B[2~";
      }
      // End: ESC [ 4 ~
      else if (ImGui::IsKeyPressed(ImGuiKey_End, false) && ImGui::GetIO().KeyShift == false)
      {
        command_to_send = "\x1B[4~";
      }
      // Page Up: ESC [ 5 ~
      else if (ImGui::IsKeyPressed(ImGuiKey_PageUp, true) && ImGui::GetIO().KeyShift == false)
      {
        command_to_send = "\x1B[5~";
      }
      // Page Down: ESC [ 6 ~
      else if (ImGui::IsKeyPressed(ImGuiKey_PageDown, true) && ImGui::GetIO().KeyShift == false)
      {
        command_to_send = "\x1B[6~";
      }
      // Tab Key
      else if (ImGui::IsKeyPressed(ImGuiKey_Tab, true))
      {
        command_to_send = "\x09";
      }

      // --- GENERIC Control Key Sequences (Ctrl + Letter) (Prioritized 4) ---
      else if (ImGui::GetIO().KeyCtrl)
      {
        // Loop over all possible named keys
        for (int i = ImGuiKey_A; i <= ImGuiKey_Z; i++)
        {
          if (ImGui::IsKeyPressed((ImGuiKey)i, true) && (shift == false || (i != ImGuiKey_C && i != ImGuiKey_V)))
          {
            // Calculate the corresponding ASCII control code:
            // ASCII_Key_Value - ASCII_A + 1
            char control_char = (char)(i - ImGuiKey_A + 1);

            command_to_send.assign(1, control_char);
            break;
          }
        }
      }

      // --- Function Keys (F1-F12) (Prioritized 5) ---
      // Check for F-keys ONLY if no other special key was found yet.
      if (command_to_send.empty())
      {
        for (int f_key_idx = 0; f_key_idx < 12; ++f_key_idx)
        {
          ImGuiKey key = (ImGuiKey)(ImGuiKey_F1 + f_key_idx);

          if (ImGui::IsKeyPressed(key, false))
          {
            int param = FKEY_PARAMS[f_key_idx];
            // Format: ESC [ P ~
            command_to_send = "\x1B[" + std::to_string(param) + "~";
            break; 
          }
        }
      }

      // Alt with a letter or a digit: ESC and the character (bash's Alt+B, Alt+F, Alt+.).  Held Alt gives no typed character, so it is
      //  made from the key.  Only the left Alt: the right one is AltGr on many keyboards.
      if (command_to_send.empty() && ImGui::IsKeyDown(ImGuiKey_LeftAlt) && ImGui::GetIO().KeyCtrl == false)
      {
        for (int i = ImGuiKey_A; i <= ImGuiKey_Z && command_to_send.empty(); i++)
        {
          if (ImGui::IsKeyPressed((ImGuiKey)i, true))
          {
            command_to_send = std::string("\x1B") + (char)((ImGui::GetIO().KeyShift ? 'A' : 'a') + (i - ImGuiKey_A));
          }
        }
        for (int i = ImGuiKey_0; i <= ImGuiKey_9 && command_to_send.empty(); i++)
        {
          if (ImGui::IsKeyPressed((ImGuiKey)i, true))
          {
            command_to_send = std::string("\x1B") + (char)('0' + (i - ImGuiKey_0));
          }
        }
        if (command_to_send.empty() && ImGui::IsKeyPressed(ImGuiKey_Period, true))
        {
          command_to_send = "\x1B.";
        }
      }
      else
      {
        command_to_send = terminal_modified_key(command_to_send, ImGui::GetIO().KeyShift, ImGui::GetIO().KeyAlt, ImGui::GetIO().KeyCtrl);
      }

      // --- Send Command ---
      if (!command_to_send.empty())
      {
        clear_selection();
        Term.send_command(command_to_send);
        ImGui::SetKeyboardFocusHere();
      }

      // 2. Handle Printable Characters (Letters, Numbers, Symbols) - Text Input
      // This is run independently of the special key checks above.
      ImGuiIO& io = ImGui::GetIO();
      if (io.InputQueueCharacters.size() > 0)
      {
        for (ImWchar c : io.InputQueueCharacters)
        {
          // Send the exact character that ImGui resolved from the keyboard state, as UTF-8.  (It was cut to one byte before, which
          //  broke anything typed that is not plain ASCII.)
          std::string char_to_send;
          terminal_append_utf8(char_to_send, (char32_t)c);
          if (char_to_send.empty() == false)
          {
            clear_selection();
            Term.send_command(char_to_send);
          }
        }

        // Clear the queue for the next frame
        io.InputQueueCharacters.clear();
      }
    }
  }

}

void TERMINAL_SCREEN::display_terminal(system_data &sdSysData, TERMINAL &Term)
{
  // Create terminal screen window
  //ImGui::BeginChild("Terminal", ImVec2(working_area.z, working_area.w), true, sdSysData.SCREEN_DEFAULTS.flags_c);
  {
    if (CURSOR_BLINK.is_ready(sdSysData.PROGRAM_TIME.current_frame_time()))
    {
      CURSOR_BLINK.set(sdSysData.PROGRAM_TIME.current_frame_time(), 250);
      CURSOR_ON = !CURSOR_ON;
    }

    // The grid follows the window: as many whole cells as fit.  Measured here, before the screen is locked, because the
    //  terminal takes its own lock to resize.
    {
      ImGui::PushFont(sdSysData.PANEL_CONTROL.FONT_CONSOLE);
#if IMGUI_VERSION_NUM >= 19200
      const float measured_height = ImGui::GetFontSize();
#else
      const float measured_height = ImGui::GetFont()->FontSize;
#endif
      // (A whole line is measured and divided: CalcTextSize rounds up to a whole pixel.  See below.)
      const float measured_width = ImGui::CalcTextSize(std::string(100, 'M').c_str()).x / 100.0f;
      ImGui::PopFont();

      Term.set_cell_real_size(measured_width, measured_height);

      if (AREA.x > measured_width && AREA.y > measured_height)
      {
        Term.resize((int)(AREA.y / measured_height), (int)(AREA.x / measured_width));
      }
    }

    // Draw Terminal Screen
    {
      // Use the public access method from the class (or BUF_MUTEX if you made it public)
      const std::unique_lock<std::mutex> lock = Term.lock_screen();

      {
        ImVec2 start_position = ImGui::GetCursorStartPos();    // (inside the border)
        ImGui::PushFont(sdSysData.PANEL_CONTROL.FONT_CONSOLE);

        // The height of a row is the console font's.
#if IMGUI_VERSION_NUM >= 19200
        const float font_height = ImGui::GetFontSize();  // (ImFont::FontSize is gone from ImGui 1.92 on.)
#else
        const float font_height = ImGui::GetFont()->FontSize;
#endif

        // Where the text starts on the screen, and how wide one character is.  The ReGIS
        //  drawing covers this area.
        ImGui::SetCursorPos(start_position);
        const ImVec2 text_screen_position = ImGui::GetCursorScreenPos();
        // (ImGui::CalcTextSize rounds its answer up to a whole pixel: one "M" of this font,
        //  9.31 pixels wide, would be measured as 10.  A whole line is measured and divided, so
        //  the rounding is lost in it.  Otherwise the graphics are wider than the text.)
        const float cell_width = ImGui::CalcTextSize(std::string(100, 'M').c_str()).x / 100.0f;

        if (SLIDING == false)
        {
          TEXT_ORIGIN = text_screen_position;           // (for the mouse; while sliding, it is not used)
          TEXT_CELL = ImVec2(cell_width, font_height);
        }

        // (The terminal was told the size of a cell, and the grid was fitted to the window, above.)
        const int term_rows = Term.rows();
        const int term_cols = Term.cols();

        // Corpo mode: the theme color and white of this frame from COLOR_SELECT, and how far the change from normal has got.  The fade is
        //  rasfled's own NEO_COLOR, going between black (0) and white (1): the red of it is the part.
        {
          COLOR_COMBOS &colors = sdSysData.PANEL_CONTROL.COLOR_SELECT;
          const unsigned long time = sdSysData.PROGRAM_TIME.current_frame_time();
          const float target = colors.void_color_v() ? 1.0f : 0.0f;
          CORPO.BLEND = CORPO_FADE.color(time, ImColor(target, target, target, 1.0f)).Value.x;

          // In corpo mode every color index but black holds the theme.  The index of the theme's own color is read (red for a red
          //  theme), so that on the way in no other hue shows; a custom color has none, white is read.  The theme of the last corpo
          //  frame is kept for the way out.
          if (colors.void_color_v())
          {
            const int number = colors.void_colr();
            ImColor theme = colors.neo_color_STANDARD((number >= RAS_WHITE && number <= RAS_PINK) ? number : RAS_WHITE);
            theme.Value.w = 1.0f;                                     // (STANDARD is see-through; a terminal cell is not.)
            CORPO.THEME = theme;
          }
          CORPO.WHITE = colors.neo_color_TEXT(RAS_WHITE);
        }

        // ReGIS vector graphics: the lines, drawn between the backgrounds and the letters.  (Draws nothing when there are no shapes.)
        auto draw_graphics = [&]()
        {
          // Sixel pictures first (under the ReGIS lines and the letters).
          draw_pictures(Term, ImGui::GetWindowDrawList(), text_screen_position, cell_width, font_height, term_rows);
          if (Term.PLOT.visible() > 0 && Term.view_offset() == 0)     // (the drawing belongs to the live screen)
          {
            // The plane the program was told about (see TERMINAL::plane): its cells sit on the text cells from the top left.
            int plane_cols = 0;
            int plane_rows = 0;
            int plane_cell_w = 0;
            int plane_cell_h = 0;
            Term.plane(plane_cols, plane_rows, plane_cell_w, plane_cell_h);

            // Only the part over the text grid is shown (the plane may be bigger than the window now).
            ImDrawList *graphics_list = ImGui::GetWindowDrawList();
            graphics_list->PushClipRect(text_screen_position,
                                        ImVec2(text_screen_position.x + cell_width * term_cols, text_screen_position.y + font_height * term_rows), true);

            regis_draw(graphics_list, Term.PLOT, text_screen_position,
                        ImVec2(cell_width * plane_cols, font_height * plane_rows),
                        (float)(plane_cols * plane_cell_w), (float)(plane_rows * plane_cell_h),
                        true, false,   // the register colours; no black screen: the cells' backgrounds show
                        CORPO.BLEND > 0.0f ? std::function<ImU32(ImU32)>([&](ImU32 Color) { return corpo_color(Color, CORPO); }) : nullptr);

            graphics_list->PopClipRect();
          }
        };

        // An ImGui app is showing: its frame takes the place of the text (see imgui_layer.h).
        layer_textures(Term);
        layer_tell_theme(Term);
        layer_tell_size(Term, ImVec2(cell_width * term_cols, font_height * term_rows), cell_width, font_height);
        const bool layer_shown = Term.imgui_layer().active();
        if (layer_shown)
        {
          const std::shared_ptr<const imterm_wire::FRAME> frame = Term.imgui_layer().frame();
          if (frame)
          {
            draw_layer(ImGui::GetWindowDrawList(), Term, *frame, text_screen_position,
                       ImVec2(cell_width * term_cols, font_height * term_rows));
          }
        }
        else
        {
          // Backgrounds, then the graphics, then the letters.
          draw_rows(sdSysData, Term, text_screen_position, cell_width, font_height, term_rows, term_cols,
                    draw_graphics);
        }

        // Looking back: say so, and how far, at the top right.
        if (layer_shown == false && Term.view_offset() > 0)
        {
          const std::string note = " scrollback " + std::to_string(Term.view_offset()) + "/" + std::to_string(Term.scrollback_lines()) + "  Shift+End: live ";
          const ImVec2 note_size = ImGui::CalcTextSize(note.c_str());
          const ImVec2 note_position = ImVec2(text_screen_position.x + cell_width * term_cols - note_size.x, text_screen_position.y);
          ImDrawList *note_list = ImGui::GetWindowDrawList();
          note_list->AddRectFilled(note_position, ImVec2(note_position.x + note_size.x, note_position.y + note_size.y), IM_COL32(255, 255, 255, 255));
          note_list->AddText(note_position, IM_COL32(0, 0, 0, 255), note.c_str());
        }

        ImGui::PopFont();
      }
    }
    //ImGui::EndChild();
  }

  /*
  Extras:
      // limited cursor selection.
      //line[sdSysData.TERMINAL_THREAD.CURRENT_COL] = '_';  // This works

      //line[sdSysData.TERMINAL_THREAD.CURRENT_COL] = '■'; // U+25A0

      //line[sdSysData.TERMINAL_THREAD.CURRENT_COL] = static_cast<char>(219); // ASCII full block █

      // These both work.
      line.replace(sdSysData.TERMINAL_THREAD.CURRENT_COL, 1, std::string(reinterpret_cast<const char*>("\xE2\x96\x88")));


      //  or
      //line.replace(sdSysData.TERMINAL_THREAD.CURRENT_COL, 1, std::string(reinterpret_cast<const char*>(u8"█")));

      //line[sdSysData.TERMINAL_THREAD.CURRENT_COL] = static_cast<char>(164); // ¤
      //line[sdSysData.TERMINAL_THREAD.CURRENT_COL] = '¤';
      
      // Font test:
      //ImGui::TextUnformatted("- (─, │, ┌, ┐, etc.), block fills (█, ▓, ░");
      //ImGui::TextUnformatted("Symbols: [ ] { } █ ▓ ░ ┌ ┐ └ ┘ ─ │");
      //ImGui::TextUnformatted("Symbols: [ ] { } █ ▓ ░ ┌ ┐ └ ┘ ─ │ ⠁ ⠃ ⠇ ⠿");
  */

}

// A mouse report as xterm makes them.  Button: 0 left, 1 middle, 2 right, 3 none (movement), 64 and 65 the wheel.  Col, Row from 0.
//  Empty if the old form (without mode 1006) cannot say where.
static std::string mouse_report(int Button, int Col, int Row, bool Release, bool Motion, int Modifiers, bool Extended)
{
  const int code = Button + Modifiers + (Motion ? 32 : 0);

  if (Extended)
  {
    return "\x1B[<" + std::to_string(code) + ";" + std::to_string(Col + 1) + ";" + std::to_string(Row + 1) + (Release ? "m" : "M");
  }
  if (Col > 222 || Row > 222)
  {
    return std::string();
  }
  const int old_code = Release ? 3 + Modifiers : code;      // (the old form does not say which button was let go)
  return std::string("\x1B[M") + (char)(32 + old_code) + (char)(33 + Col) + (char)(33 + Row);
}

// ---------------------------------------------------------------------------------------
// An ImGui app in the console

void TERMINAL_SCREEN::layer_textures(TERMINAL &Term)
{
  IMGUI_LAYER &layer = Term.imgui_layer();
  const std::vector<IMGUI_LAYER::TEXTURE_OP> ops = layer.take_texture_ops();
  if (ops.empty())
  {
    return;
  }

  for (const IMGUI_LAYER::TEXTURE_OP &op : ops)
  {
    if (!LAYER_HOOKS.CREATE || !LAYER_HOOKS.UPDATE || !LAYER_HOOKS.DESTROY)
    {
      break;                                          // (nothing here can make a texture: the frame draws nothing)
    }
    switch (op.KIND)
    {
      case IMGUI_LAYER::TEXTURE_OP::KIND_OF::CREATE:
      {
        const uint64_t handle = LAYER_HOOKS.CREATE(op.W, op.H);
        if (handle != 0)
        {
          layer.HANDLES[op.ID] = handle;
        }
        break;
      }
      case IMGUI_LAYER::TEXTURE_OP::KIND_OF::UPDATE:
      {
        const auto found = layer.HANDLES.find(op.ID);
        if (found != layer.HANDLES.end())
        {
          LAYER_HOOKS.UPDATE(found->second, op.X, op.Y, op.W, op.H, op.PIXELS.data());
        }
        break;
      }
      case IMGUI_LAYER::TEXTURE_OP::KIND_OF::FREE:
      {
        const auto found = layer.HANDLES.find(op.ID);
        if (found != layer.HANDLES.end())
        {
          LAYER_HOOKS.DESTROY(found->second);
          layer.HANDLES.erase(found);
        }
        break;
      }
    }
  }
}

// ---------------------------------------------------------------------------------------
// Sixel pictures

void TERMINAL_SCREEN::draw_pictures(TERMINAL &Term, ImDrawList *List, ImVec2 Origin, float Cell_W, float Cell_H, int Rows)
{
  // A picture has a texture only while a cell shows it: the graphics memory goes with what is on the screen, whatever the engine keeps in the
  //  scrollback.  (One that is looked back at is made again, from the engine's pixels.)
  std::unordered_set<uint32_t> shown;
  auto let_go_of_the_rest = [&]()
  {
    for (auto found = Term.PICTURE_TEXTURES.begin(); found != Term.PICTURE_TEXTURES.end();)
    {
      if (shown.count(found->first) != 0)
      {
        ++found;
        continue;
      }
      if (LAYER_HOOKS.DESTROY && found->second.HANDLE != 0)
      {
        LAYER_HOOKS.DESTROY(found->second.HANDLE);
      }
      found = Term.PICTURE_TEXTURES.erase(found);
    }
  };

  int tile_w = 0;
  int tile_h = 0;
  Term.picture_cell(tile_w, tile_h);
  if (tile_w <= 0 || tile_h <= 0 || !LAYER_HOOKS.CREATE || !LAYER_HOOKS.UPDATE || !LAYER_HOOKS.DESTROY)
  {
    let_go_of_the_rest();
    return;
  }

  // The texture of a picture: made the first time a cell shows it (all of it at once).  0: it could not be made.
  auto texture_of = [&](uint32_t Id) -> const PICTURE_TEXTURE*
  {
    const auto found = Term.PICTURE_TEXTURES.find(Id);
    if (found != Term.PICTURE_TEXTURES.end())
    {
      return found->second.HANDLE != 0 ? &found->second : nullptr;
    }
    PICTURE_TEXTURE made;
    const uint8_t *pixels = nullptr;
    if (Term.picture(Id, made, pixels) == false)
    {
      return nullptr;
    }
    made.HANDLE = LAYER_HOOKS.CREATE(made.W, made.H);
    if (made.HANDLE != 0)
    {
      LAYER_HOOKS.UPDATE(made.HANDLE, 0, 0, made.W, made.H, pixels);
    }
    made.KEEP.reset();
    return &(Term.PICTURE_TEXTURES[Id] = made);       // (a failure is remembered as handle 0, so it is not tried again every frame)
  };

  std::vector<vtmux::Tile> &tiles = PICTURE_ROW;
  for (int row = 0; row < Rows; row++)
  {
    Term.get_row_pictures(row, tiles);
    const int cols = (int)tiles.size();
    for (int col = 0; col < cols;)
    {
      const vtmux::Tile first = tiles[(size_t)col];
      if (first.empty())
      {
        col++;
        continue;
      }
      // One picture over a run of cells next to each other, the pieces in their places: one rectangle.
      int end = col + 1;
      while (end < cols && tiles[(size_t)end].image == first.image && tiles[(size_t)end].row == first.row &&
             tiles[(size_t)end].col == tiles[(size_t)(end - 1)].col + 1)
      {
        end++;
      }
      shown.insert(first.image);
      const PICTURE_TEXTURE *texture = texture_of(first.image);
      if (texture != nullptr)
      {
        // The part of the picture this run covers, in its pixels (the last piece of a picture may be only partly there).
        const int x0 = (int)first.col * tile_w;
        const int y0 = (int)first.row * tile_h;
        const int x1 = std::min(x0 + (end - col) * tile_w, texture->W);
        const int y1 = std::min(y0 + tile_h, texture->H);
        if (x1 > x0 && y1 > y0)
        {
          const ImVec2 top_left(Origin.x + (float)col * Cell_W, Origin.y + (float)row * Cell_H);
          const ImVec2 bottom_right(top_left.x + (float)(x1 - x0) * Cell_W / (float)tile_w, top_left.y + (float)(y1 - y0) * Cell_H / (float)tile_h);
          List->AddImage((ImTextureID)(uintptr_t)texture->HANDLE, top_left, bottom_right,
                         ImVec2((float)x0 / (float)texture->W, (float)y0 / (float)texture->H),
                         ImVec2((float)x1 / (float)texture->W, (float)y1 / (float)texture->H));
        }
      }
      col = end;
    }
  }
  let_go_of_the_rest();
}

void TERMINAL_SCREEN::layer_release(TERMINAL &Term)
{
  if (LAYER_HOOKS.DESTROY)
  {
    for (const auto &picture : Term.PICTURE_TEXTURES)
    {
      if (picture.second.HANDLE != 0)
      {
        LAYER_HOOKS.DESTROY(picture.second.HANDLE);
      }
    }
  }
  Term.PICTURE_TEXTURES.clear();

  IMGUI_LAYER &layer = Term.imgui_layer();
  layer.leave();
  layer_textures(Term);                               // (the work that was waiting, with the frees leave() made)
  if (LAYER_HOOKS.DESTROY)
  {
    for (const auto &handle : layer.HANDLES)
    {
      LAYER_HOOKS.DESTROY(handle.second);
    }
  }
  layer.HANDLES.clear();
}

void TERMINAL_SCREEN::draw_layer(ImDrawList *List, TERMINAL &Term, const imterm_wire::FRAME &Frame, ImVec2 Origin, ImVec2 Size)
{
  const std::unordered_map<uint32_t, uint64_t> &handles = Term.imgui_layer().HANDLES;
  const ImVec2 far_corner = ImVec2(Origin.x + Size.x, Origin.y + Size.y);

  // An app that knows nothing of the theme is shown in corpo mode's colours as far as the fade has got (as the text's letters are): every colour
  //  it draws with is moved onto the corpo scale, keeping its opacity.  (Pictures are not touched.)  An app that takes the theme is left alone.
  const bool recolour = CORPO.BLEND > 0.0f && Term.imgui_layer().themed() == false;
  ImU32 last_from = 0;
  ImU32 last_to = 0;
  bool have_last = false;
  const auto corpo_of = [&](ImU32 Color) -> ImU32
  {
    if (recolour == false)
    {
      return Color;
    }
    if (have_last == false || Color != last_from)
    {
      last_from = Color;
      last_to = (corpo_color(Color, CORPO) & 0x00FFFFFFu) | (Color & 0xFF000000u);
      have_last = true;
    }
    return last_to;
  };

  List->PushClipRect(Origin, far_corner, true);
  List->AddRectFilled(Origin, far_corner, corpo_of(Frame.CLEAR));

  for (const imterm_wire::COMMAND &command : Frame.COMMANDS)
  {
    if (command.INDEX_COUNT == 0)
    {
      continue;
    }
    const auto handle = handles.find(command.TEXTURE);
    if (handle == handles.end())
    {
      continue;                                       // (a texture that is not made, or could not be)
    }
    // (Without large mesh support a list of 16 bit indices holds 64K vertices: what does not fit is left out, as ImGui itself would fail.)
    if (sizeof(ImDrawIdx) == 2 && (List->Flags & ImDrawListFlags_AllowVtxOffset) == 0 &&
        List->_VtxCurrentIdx + command.VERTEX_COUNT >= (1u << 16))
    {
      continue;
    }

    List->PushClipRect(ImVec2(Origin.x + command.CLIP[0], Origin.y + command.CLIP[1]),
                       ImVec2(Origin.x + command.CLIP[2], Origin.y + command.CLIP[3]), true);
#if IMGUI_VERSION_NUM >= 19200
    List->PushTexture(ImTextureRef((ImTextureID)(uintptr_t)handle->second));
#else
    List->PushTextureID((ImTextureID)(uintptr_t)handle->second);
#endif

    List->PrimReserve((int)command.INDEX_COUNT, (int)command.VERTEX_COUNT);
    const unsigned int base = List->_VtxCurrentIdx;       // (after the reserve: it knows if a new run of vertices began)
    for (uint32_t v = command.VERTEX_FIRST; v < command.VERTEX_FIRST + command.VERTEX_COUNT; v++)
    {
      const imterm_wire::VERTEX &vertex = Frame.VERTICES[v];
      List->PrimWriteVtx(ImVec2(Origin.x + vertex.X, Origin.y + vertex.Y), ImVec2(vertex.U, vertex.V), corpo_of(vertex.COLOR));
    }
    for (uint32_t i = command.INDEX_FIRST; i < command.INDEX_FIRST + command.INDEX_COUNT; i++)
    {
      List->PrimWriteIdx((ImDrawIdx)(base + (Frame.INDICES[i] - command.VERTEX_FIRST)));
    }

#if IMGUI_VERSION_NUM >= 19200
    List->PopTexture();
#else
    List->PopTextureID();
#endif
    List->PopClipRect();
  }

  List->PopClipRect();
}

void TERMINAL_SCREEN::set_theme(const imterm_theme::THEME &Theme)
{
  if (THEME_SET && Theme == THEME_CURRENT)
  {
    return;
  }
  THEME_CURRENT = Theme;
  THEME_SET = true;
  THEME_REVISION++;
}

void TERMINAL_SCREEN::layer_tell_theme(TERMINAL &Term)
{
  IMGUI_LAYER &layer = Term.imgui_layer();
  IMGUI_LAYER::POINTER_STATE &state = layer.POINTER;
  const uint32_t generation = layer.GENERATION.load();
  if (THEME_SET == false || generation == 0 || layer.listening() == false)
  {
    return;                                           // (nothing to tell, or no app is there to hear it)
  }

  // The message: the theme with the corpo state as the screen has it now.  Made again only when one of them changed.
  if (THEME_MESSAGE_REVISION != THEME_REVISION || THEME_MESSAGE_BLEND != CORPO.BLEND || THEME_MESSAGE_CORPO_THEME != CORPO.THEME ||
      THEME_MESSAGE.empty())
  {
    imterm_theme::THEME theme = THEME_CURRENT;
    theme.FLAGS = (theme.FLAGS & ~imterm_theme::FLAG_CORPO) | (CORPO.BLEND > 0.0f ? imterm_theme::FLAG_CORPO : 0);
    theme.CORPO_BLEND = CORPO.BLEND;
    theme.CORPO_THEME = CORPO.THEME;
    theme.SERIAL = ++THEME_MESSAGE_ID;
    THEME_MESSAGE = imterm_theme::encode_message(theme);
    THEME_MESSAGE_REVISION = THEME_REVISION;
    THEME_MESSAGE_BLEND = CORPO.BLEND;
    THEME_MESSAGE_CORPO_THEME = CORPO.THEME;
  }

  // A new app is told at once.  After that a change is told at most ten times a second: the colours change every frame while they fade, and
  //  every message is a kilobyte down the pty (and over ssh); the newest one is what goes when the time is up.
  const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();
  const bool new_app = generation != state.TOLD_THEME_GENERATION;
  if (new_app || (THEME_MESSAGE_ID != state.TOLD_THEME_ID && now - state.TOLD_THEME_AT >= std::chrono::milliseconds(100)))
  {
    if (Term.send_event(THEME_MESSAGE))
    {
      state.TOLD_THEME_GENERATION = generation;       // (not marked when it did not go: it is tried again next frame)
      state.TOLD_THEME_ID = THEME_MESSAGE_ID;
      state.TOLD_THEME_AT = now;
    }
  }
}

void TERMINAL_SCREEN::layer_tell_size(TERMINAL &Term, ImVec2 Size, float Cell_W, float Cell_H)
{
  IMGUI_LAYER &layer = Term.imgui_layer();
  IMGUI_LAYER::POINTER_STATE &state = layer.POINTER;
  const int width = (int)Size.x;
  const int height = (int)Size.y;
  const int cell_w = (int)std::lround(Cell_W);
  const int cell_h = (int)std::lround(Cell_H);
  const uint32_t generation = layer.GENERATION.load();

  if (generation == 0 || width < 1 || height < 1 || layer.listening() == false)
  {
    return;                                           // (no app is there: nobody to tell)
  }
  if (generation != state.TOLD_GENERATION || width != state.TOLD_W || height != state.TOLD_H ||
      cell_w != state.TOLD_CELL_W || cell_h != state.TOLD_CELL_H)
  {
    if (Term.send_event("\x1b_Is;" + std::to_string(width) + ";" + std::to_string(height) + ";" +
                        std::to_string(cell_w) + ";" + std::to_string(cell_h) + "\x1b\\"))
    {
      state.TOLD_GENERATION = generation;             // (not marked when it did not go: it is tried again next frame)
      state.TOLD_W = width;
      state.TOLD_H = height;
      state.TOLD_CELL_W = cell_w;
      state.TOLD_CELL_H = cell_h;
    }
  }
}

// The pointer while an ImGui app shows: where it is, the buttons and the wheel go to the app, in pixels from the top left of its window.
//  The gestures are the console's: a long press (the menu) and a swipe any way.  So a press of the left button is held back until it
//  is known what it is.  A tap reaches the app when the finger lifts; a drag once it has gone on too long to be a swipe, from where it
//  began; a swipe or a long press never does, nor does the pointer's way while they are made.
void TERMINAL_SCREEN::layer_pointer(system_data &sdSysData, TERMINAL &Term, bool Hovered, bool Active)
{
  const ImGuiIO &io = ImGui::GetIO();
  const unsigned long time = sdSysData.PROGRAM_TIME.current_frame_time();
  IMGUI_LAYER &layer = Term.imgui_layer();
  IMGUI_LAYER::POINTER_STATE &state = layer.POINTER;

  auto event = [&](const std::string &Body) { return Term.send_event("\x1b_I" + Body + "\x1b\\"); };
  auto local_x = [&](float X) { return (int)std::lround(X - TEXT_ORIGIN.x); };
  auto local_y = [&](float Y) { return (int)std::lround(Y - TEXT_ORIGIN.y); };
  // A button going down (d) or up (u): the message says where, too.
  auto button_event = [&](const char *Kind, int Button, int X, int Y)
  {
    if (event(std::string(Kind) + ";" + std::to_string(Button) + ";" + std::to_string(X) + ";" + std::to_string(Y)) == false)
    {
      return false;
    }
    state.INSIDE = true;
    state.X = X;
    state.Y = Y;
    return true;
  };
  auto press_left = [&](int X, int Y)
  {
    if (button_event("d", 0, X, Y))
    {
      state.BUTTONS |= 1;
    }
  };
  auto release_left = [&](int X, int Y)
  {
    if (state.BUTTONS & 1)
    {
      button_event("u", 0, X, Y);
      state.BUTTONS &= ~1;
    }
    state.RELEASE_DUE = false;
  };
  // The press under way is not the app's (any longer).
  auto cancel = [&]()
  {
    if (state.BUTTONS & 1)
    {
      event("c");
      state.INSIDE = false;                           // (the app forgets where the pointer is)
    }
    state.BUTTONS &= ~1;
    state.RELEASE_DUE = false;
    POINTER.cancel();
  };

  bool swiped = false;
  POINTER_EVENTS.clear();
  POINTER.update(time, Active && ImGui::IsMouseDown(ImGuiMouseButton_Left), io.MousePos.x, io.MousePos.y, POINTER_EVENTS);
  for (const POINTER_GESTURE::EVENT &gesture : POINTER_EVENTS)
  {
    if (gesture.WHAT == POINTER_GESTURE::KIND::LONG_PRESS)
    {
      cancel();
      long_press(sdSysData, Term, ImVec2(gesture.X, gesture.Y));
    }
    else if (gesture.WHAT == POINTER_GESTURE::KIND::SWIPE)
    {
      swiped = true;
      cancel();
      swipe(sdSysData, gesture.WAY);
    }
  }

  const bool menu_was_open = MENU.is_open();          // (the lift that closes it is not a tap for the app)
  menu_terminal(sdSysData, &Term, Active && ImGui::IsMouseDown(ImGuiMouseButton_Left), Active);
  if (menu_was_open || MENU.is_open())
  {
    cancel();
    return;                                           // the pointer is the menu's
  }

  const int x = local_x(io.MousePos.x);
  const int y = local_y(io.MousePos.y);
  const bool inside = Hovered || state.BUTTONS != 0;
  // A press not yet known for what it is, or one that is the console's.
  const bool holding = Active && ImGui::IsMouseDown(ImGuiMouseButton_Left) && (state.BUTTONS & 1) == 0;

  // Where it is (before a press, so the app knows where the press is).
  if (holding == false && swiped == false && inside && (state.INSIDE == false || x != state.X || y != state.Y))
  {
    if (event("m;" + std::to_string(x) + ";" + std::to_string(y)))
    {
      state.INSIDE = true;
      state.X = x;
      state.Y = y;
    }
  }
  else if (inside == false && state.INSIDE)
  {
    if (event("x"))
    {
      state.INSIDE = false;
    }
  }

  // The left button, as the gesture becomes known.  A tap's release follows its press a moment later: an app sent both at once could
  //  take one now and the other only when something next woke it.
  if (state.RELEASE_DUE && time >= state.RELEASE_AT)
  {
    release_left(state.RELEASE_X, state.RELEASE_Y);
  }
  auto release_soon = [&](int X, int Y)
  {
    state.RELEASE_DUE = true;
    state.RELEASE_AT = time + 50;
    state.RELEASE_X = X;
    state.RELEASE_Y = Y;
  };
  bool pressed_now = false;
  for (const POINTER_GESTURE::EVENT &gesture : POINTER_EVENTS)
  {
    const int gx = local_x(gesture.X);
    const int gy = local_y(gesture.Y);
    if (gesture.WHAT == POINTER_GESTURE::KIND::TAP || gesture.WHAT == POINTER_GESTURE::KIND::DRAG_BEGIN)
    {
      if (state.RELEASE_DUE)
      {
        release_left(state.RELEASE_X, state.RELEASE_Y);       // (the tap before this one: finish it first)
      }
      press_left(gx, gy);
      pressed_now = true;
      if (gesture.WHAT == POINTER_GESTURE::KIND::TAP)
      {
        release_soon(gx, gy);
      }
    }
    else if (gesture.WHAT == POINTER_GESTURE::KIND::DRAG_END)
    {
      if (pressed_now)
      {
        release_soon(gx, gy);                         // (a short, quick one: all of it is told at its end)
      }
      else
      {
        release_left(gx, gy);
      }
    }
  }

  // The right and middle buttons are no gesture's: as they happen.
  for (int button = 1; button < 3; button++)
  {
    const int bit = 1 << button;
    if ((state.BUTTONS & bit) == 0)
    {
      if (Hovered && ImGui::IsMouseClicked(button) && button_event("d", button, x, y))
      {
        state.BUTTONS |= bit;
      }
    }
    else if (ImGui::IsMouseDown(button) == false)
    {
      button_event("u", button, x, y);
      state.BUTTONS &= ~bit;
    }
  }

  // The wheel, in hundredths of a notch.
  if (Hovered && (io.MouseWheel != 0.0f || io.MouseWheelH != 0.0f))
  {
    event("w;" + std::to_string((int)std::lround(io.MouseWheelH * 100.0f)) + ";" + std::to_string((int)std::lround(io.MouseWheel * 100.0f)));
  }
}

void TERMINAL_SCREEN::set_menu_file(const std::string &Path)
{
  MENU_CONFIG.set_file(Path);
  MENU_LOADED = false;
}

void TERMINAL_SCREEN::add_action(const std::string &Key, const std::string &Label, std::function<void()> Run)
{
  for (MENU_ACTION &action : MENU_ACTIONS)
  {
    if (action.KEY == Key)
    {
      action.LABEL = Label;
      action.RUN = std::move(Run);
      return;
    }
  }
  MENU_ACTIONS.push_back({Key, Label, std::move(Run)});
}

std::vector<RADIAL_ACTION_INFO> TERMINAL_SCREEN::action_infos() const
{
  std::vector<RADIAL_ACTION_INFO> infos = {{"copy", "Copy"}, {"paste", "Paste"}, {"leave", "Leave app"}};
  for (const MENU_ACTION &action : MENU_ACTIONS)
  {
    infos.push_back({action.KEY, action.LABEL});
  }
  return infos;
}

bool TERMINAL_SCREEN::action_enabled(const std::string &Key, TERMINAL &Term) const
{
  if (Key == "copy")
  {
    return SELECT_TERM == &Term && SELECT_TEXT.empty() == false;
  }
  if (Key == "paste")
  {
    const char *clipboard = ImGui::GetClipboardText();
    return clipboard != nullptr && clipboard[0] != '\0';
  }
  if (Key == "leave")
  {
    return Term.imgui_layer().active();               // (an ImGui app is showing: let go of it)
  }
  for (const MENU_ACTION &action : MENU_ACTIONS)
  {
    if (action.KEY == Key)
    {
      return true;
    }
  }
  return false;                                       // (named in the file, but not something this program has)
}

void TERMINAL_SCREEN::run_action(const std::string &Key, TERMINAL &Term)
{
  if (action_enabled(Key, Term) == false)
  {
    return;
  }
  if (Key == "copy")
  {
    ImGui::SetClipboardText(SELECT_TEXT.c_str());
  }
  else if (Key == "paste")
  {
    paste_clipboard(Term);
  }
  else if (Key == "leave")
  {
    Term.imgui_layer().leave();
  }
  else
  {
    for (const MENU_ACTION &action : MENU_ACTIONS)
    {
      if (action.KEY == Key && action.RUN)
      {
        action.RUN();
      }
    }
  }
}

int TERMINAL_SCREEN::menu_target(MENU_TARGET::DO What, const std::vector<int> &Path)
{
  MENU_TARGETS.push_back({What, Path});
  return (int)MENU_TARGETS.size() - 1;
}

std::vector<RADIAL_ITEM> TERMINAL_SCREEN::menu_list(TERMINAL &Term, const std::vector<MENU_ENTRY> &Items, const std::vector<int> &Parent)
{
  const std::vector<RADIAL_ACTION_INFO> infos = action_infos();
  std::vector<RADIAL_ITEM> out;

  for (int i = 0; i < (int)Items.size(); i++)
  {
    const MENU_ENTRY &entry = Items[(size_t)i];
    std::vector<int> path = Parent;
    path.push_back(i);

    RADIAL_ITEM item;
    item.ID = menu_target(MENU_TARGET::DO::RUN, path);
    if (entry.TYPE == MENU_ENTRY::TYPE_OF::INTERNAL)
    {
      item.LABEL = entry.ACTION;
      for (const RADIAL_ACTION_INFO &info : infos)
      {
        if (info.KEY == entry.ACTION)
        {
          item.LABEL = info.LABEL;
        }
      }
      item.ENABLED = action_enabled(entry.ACTION, Term);
    }
    else
    {
      item.LABEL = entry.NAME;
      if (entry.SUB)
      {
        item.ITEMS = menu_list(Term, entry.ITEMS, path);
      }
    }
    out.push_back(std::move(item));
  }

  // The last in every ring: a "+", for a new item here, or to change the menu.
  const bool room = (int)Items.size() < RADIAL_CONFIG::MAX_ITEMS;
  RADIAL_ITEM plus;
  plus.LABEL = "+";
  plus.ID = menu_target(MENU_TARGET::DO::EDIT, {});
  plus.ITEMS.push_back({"Command", menu_target(MENU_TARGET::DO::ADD_COMMAND, Parent), room});
  plus.ITEMS.push_back({"Internal", menu_target(MENU_TARGET::DO::ADD_INTERNAL, Parent), room});
  plus.ITEMS.push_back({"Edit", menu_target(MENU_TARGET::DO::EDIT, {})});
  out.push_back(std::move(plus));
  return out;
}

void TERMINAL_SCREEN::long_press(system_data &sdSysData, TERMINAL &Term, ImVec2 At)
{
  if (MENU_LOADED == false)
  {
    MENU_CONFIG.load();
    MENU_LOADED = true;
  }
  MENU_TARGETS.clear();
  MENU_TARGETS.push_back({});
  std::vector<RADIAL_ITEM> items = menu_list(Term, MENU_CONFIG.ITEMS, {});

  // While an ImGui app is showing there is always a way out, whatever the user's menu holds (just before the "+").
  if (Term.imgui_layer().active())
  {
    RADIAL_ITEM leave;
    leave.LABEL = "Leave app";
    leave.ID = menu_target(MENU_TARGET::DO::LEAVE, {});
    items.insert(items.end() - 1, std::move(leave));
  }

  const ImVec2 corner = ImGui::GetWindowPos();
  const ImVec2 size = ImGui::GetWindowSize();
  MENU.WIDTH = sdSysData.SCREEN_DEFAULTS.SIZE_BUTTON.x;        // (so it scales with the program's buttons)
  MENU.HOLE = MENU.WIDTH * 0.4f;
  MENU.HANDED = MENU_HAND;
  MENU.open(std::move(items), At, corner, ImVec2(corner.x + size.x, corner.y + size.y));
  MENU_FOR = &Term;
}

void TERMINAL_SCREEN::run_menu_item(system_data &sdSysData, TERMINAL &Term, const MENU_TARGET &Target)
{
  (void)sdSysData;
  switch (Target.WHAT)
  {
    case MENU_TARGET::DO::ADD_COMMAND:
      MENU_EDITOR.add(Target.PATH, true);
      break;
    case MENU_TARGET::DO::ADD_INTERNAL:
      MENU_EDITOR.add(Target.PATH, false);
      break;
    case MENU_TARGET::DO::EDIT:
      MENU_EDITOR.edit_menu();
      break;
    case MENU_TARGET::DO::LEAVE:
      Term.imgui_layer().leave();
      break;
    case MENU_TARGET::DO::RUN:
    {
      const MENU_ENTRY *entry = MENU_CONFIG.entry_at(Target.PATH);
      if (entry == nullptr)
      {
        break;
      }
      if (entry->TYPE == MENU_ENTRY::TYPE_OF::INTERNAL)
      {
        run_action(entry->ACTION, Term);
      }
      else if (entry->SUB == false || entry->ITEMS.empty() == false)
      {
        // Lines typed at the prompt, each ended with Enter where it is meant to be.
        clear_selection();
        for (const std::string &line : MENU_CONFIG.steps(Target.PATH))
        {
          Term.send_command(line);
        }
      }
      break;
    }
  }
}

RADIAL_STYLE TERMINAL_SCREEN::menu_style(system_data &sdSysData) const
{
  // Blue, and red for the one under the finger, as the buttons here have been; in corpo mode the theme color.
  RADIAL_STYLE style;
  ImVec4 item = ImVec4(0.1f, 0.1f, 0.9f, 0.95f);
  ImVec4 under = ImVec4(0.9f, 0.1f, 0.1f, 0.95f);
  if (sdSysData.PANEL_CONTROL.COLOR_SELECT.void_color_v())
  {
    const ImVec4 theme = sdSysData.PANEL_CONTROL.COLOR_SELECT.neo_color_STANDARD(RAS_BLUE);
    item = ImVec4(theme.x * 0.45f, theme.y * 0.45f, theme.z * 0.45f, 0.95f);
    under = ImVec4(theme.x * 0.9f, theme.y * 0.9f, theme.z * 0.9f, 0.95f);
  }
  style.ITEM = ImGui::GetColorU32(item);
  style.UNDER = ImGui::GetColorU32(under);
  style.DISABLED = ImGui::GetColorU32(ImVec4(item.x * 0.25f, item.y * 0.25f, item.z * 0.25f, 0.95f));
  style.EDGE = ImGui::GetColorU32(ImGuiCol_Border);        // (a hint of an edge)
  style.TEXT = ImGui::GetColorU32(ImGuiCol_Text);
  style.TEXT_DISABLED = ImGui::GetColorU32(ImGuiCol_TextDisabled);
  return style;
}

void TERMINAL_SCREEN::menu_terminal(system_data &sdSysData, TERMINAL *Term, bool Held, bool Active)
{
  if (MENU.is_open() == false)
  {
    return;
  }
  if (Term == nullptr || Term != MENU_FOR)
  {
    MENU.close();
    return;
  }
  // Waiting for taps, and one away from the console: away.
  if (MENU.sticky() && Active == false && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
  {
    MENU.close();
    return;
  }

  const int chosen = MENU.update(ImGui::GetIO().MousePos, Held);
  if (chosen > 0 && chosen < (int)MENU_TARGETS.size())
  {
    const MENU_TARGET target = MENU_TARGETS[(size_t)chosen];
    run_menu_item(sdSysData, *Term, target);
  }
  if (MENU.is_open() == false)
  {
    return;
  }
  MENU.draw(ImGui::GetForegroundDrawList(), menu_style(sdSysData));
}

void TERMINAL_SCREEN::turn_console(system_data &sdSysData, int Step)
{
  const int count = (int)sdSysData.TERMINAL_THREADS.size();
  if (count > 0)
  {
    int &selected = sdSysData.PANEL_CONTROL.PANELS.TERMINAL_SELECTED;
    selected = ((selected + Step) % count + count) % count;
  }
}

void TERMINAL_SCREEN::swipe(system_data &sdSysData, POINTER_GESTURE::DIRECTION Way)
{
  // The consoles follow the finger: a swipe left brings in the one after (as Alt+Right does), a swipe right the one before.
  //  Down: a new console.  Up: the one on the screen is closed, unless it is the only one.
  if (Way == POINTER_GESTURE::DIRECTION::LEFT)
  {
    turn_console(sdSysData, 1);
  }
  else if (Way == POINTER_GESTURE::DIRECTION::RIGHT)
  {
    turn_console(sdSysData, -1);
  }
  else if (Way == POINTER_GESTURE::DIRECTION::DOWN)
  {
    ask_new_console(sdSysData);
  }
  else if (Way == POINTER_GESTURE::DIRECTION::UP)
  {
    ask_close_console(sdSysData);
  }
}

void TERMINAL_SCREEN::ask_new_console(system_data &sdSysData)
{
  if (sdSysData.TERMINAL_THREADS.size() < 9)
  {
    ASK_TO_CLOSE = nullptr;
    ASK.ask("New console?");
  }
}

void TERMINAL_SCREEN::ask_close_console(system_data &sdSysData)
{
  const int count = (int)sdSysData.TERMINAL_THREADS.size();
  if (count > 1)
  {
    const int selected = std::max(0, std::min((int)sdSysData.PANEL_CONTROL.PANELS.TERMINAL_SELECTED, count - 1));
    ASK_TO_CLOSE = sdSysData.TERMINAL_THREADS[selected].get();
    ASK.ask("Close console " + std::to_string(selected + 1) + "?");
  }
}

void TERMINAL_SCREEN::answer_question(system_data &sdSysData, ImVec2 Middle)
{
  // Where the console asked about is now; it may have gone by itself, or become the only one.
  int pos = -1;
  for (int i = 0; i < (int)sdSysData.TERMINAL_THREADS.size(); i++)
  {
    if (sdSysData.TERMINAL_THREADS[i].get() == ASK_TO_CLOSE)
    {
      pos = i;
    }
  }
  if (ASK.is_open() && ASK_TO_CLOSE != nullptr && (pos < 0 || sdSysData.TERMINAL_THREADS.size() < 2))
  {
    ASK.close();
  }

  if (ASK.draw(sdSysData, Middle) == OK_CANCEL_BOX::ANSWER::OK)
  {
    if (ASK_TO_CLOSE == nullptr)
    {
      new_console(sdSysData);
    }
    else
    {
      close_console(sdSysData, pos);
    }
  }
}

// ---- Opening and closing consoles ----

void TERMINAL_SCREEN::start_change(system_data &sdSysData, CHANGE What)
{
  // vtmux's time: two steps, the whole one and a half times a slide of one console.
  static const float CHANGE_MS = 1500.0f;

  CHANGING = What;
  CHANGE_TO = sdSysData.TERMINAL_THREADS[sdSysData.PANEL_CONTROL.PANELS.TERMINAL_SELECTED].get();
  CHANGE_PART.set(0.0f);
  CHANGE_PART.move_to(sdSysData.PROGRAM_TIME.current_frame_time(), 1.0f, CHANGE_MS, ANIMATE_VALUE::CURVE::LINEAR);

  // (The row of consoles is put where it will end up: there is no sliding along it as well.)
  SLIDE.set((float)sdSysData.PANEL_CONTROL.PANELS.TERMINAL_SELECTED);
  SLIDE_COUNT = (int)sdSysData.TERMINAL_THREADS.size();
}

void TERMINAL_SCREEN::end_change()
{
  CHANGING = CHANGE::NONE;
  CHANGE_FROM = nullptr;
  CHANGE_TO = nullptr;
  LEAVING.reset();                                  // (this is when a closed console's shell is hung up)
}

bool TERMINAL_SCREEN::new_console(system_data &sdSysData)
{
  const int count = (int)sdSysData.TERMINAL_THREADS.size();
  if (count >= 9)
  {
    return false;
  }
  end_change();

  int &selected = sdSysData.PANEL_CONTROL.PANELS.TERMINAL_SELECTED;
  auto console = std::make_unique<TERMINAL>();
  console->create();

  int pos = 0;
  if (count > 0)
  {
    selected = std::max(0, std::min(selected, count - 1));
    TERMINAL &old = *sdSysData.TERMINAL_THREADS[selected];
    CHANGE_FROM = &old;
    pos = selected + 1;

    // The size of the others, from the start: the shell's first prompt is written to fit.
    int rows = 0;
    int cols = 0;
    float cell_width = 0.0f;
    float cell_height = 0.0f;
    {
      const std::unique_lock<std::mutex> lock = old.lock_screen();
      rows = old.rows();
      cols = old.cols();
      cell_width = old.CELL_REAL_W;
      cell_height = old.CELL_REAL_H;
    }
    console->set_cell_real_size(cell_width, cell_height);
    console->resize(rows, cols);
  }

  sdSysData.TERMINAL_THREADS.insert(sdSysData.TERMINAL_THREADS.begin() + pos, std::move(console));
  selected = pos;
  if (count > 0)
  {
    start_change(sdSysData, CHANGE::OPENING);
  }
  return true;
}

void TERMINAL_SCREEN::close_console(system_data &sdSysData, int Pos)
{
  if (Pos < 0 || Pos >= (int)sdSysData.TERMINAL_THREADS.size())
  {
    return;
  }

  int &selected = sdSysData.PANEL_CONTROL.PANELS.TERMINAL_SELECTED;
  const bool on_screen = Pos == selected;

  std::unique_ptr<TERMINAL> gone = std::move(sdSysData.TERMINAL_THREADS[Pos]);
  sdSysData.TERMINAL_THREADS.erase(sdSysData.TERMINAL_THREADS.begin() + Pos);
  layer_release(*gone);                              // (an ImGui app in it is let go of, and its textures)

  const int count = (int)sdSysData.TERMINAL_THREADS.size();
  if (Pos < selected)
  {
    selected--;
  }
  else if (on_screen)
  {
    selected = Pos > 0 ? Pos - 1 : 0;               // the console to its left (or the first), as vtmux
  }
  selected = std::max(0, std::min(selected, count - 1));

  if (on_screen && count > 0)
  {
    end_change();
    gone->set_on_output(nullptr);
    LEAVING = std::move(gone);
    CLOSE_SIDE = Pos == 0 ? 1.0f : -1.0f;
    start_change(sdSysData, CHANGE::CLOSING);
  }
}

void TERMINAL_SCREEN::close_exited(system_data &sdSysData)
{
  for (int pos = (int)sdSysData.TERMINAL_THREADS.size() - 1; pos >= 0; pos--)
  {
    if (sdSysData.TERMINAL_THREADS[pos]->SHELL_EXITED)
    {
      close_console(sdSysData, pos);
    }
  }
}

void TERMINAL_SCREEN::selection_range(TEXT_PLACE &First, TEXT_PLACE &Last) const
{
  const bool backwards = SELECT_HEAD.LINE < SELECT_ANCHOR.LINE ||
                         (SELECT_HEAD.LINE == SELECT_ANCHOR.LINE && SELECT_HEAD.COL < SELECT_ANCHOR.COL);
  First = backwards ? SELECT_HEAD : SELECT_ANCHOR;
  Last = backwards ? SELECT_ANCHOR : SELECT_HEAD;
}

std::string TERMINAL_SCREEN::selected_text(TERMINAL &Term)
{
  TEXT_PLACE first;
  TEXT_PLACE last;
  selection_range(first, last);

  std::string text;
  std::u32string chars;
  bool wrapped = false;
  const std::unique_lock<std::mutex> lock = Term.lock_screen();
  for (uint64_t line = first.LINE; line <= last.LINE; line++)
  {
    if (Term.read_line(line, chars, wrapped) == false)
    {
      continue;
    }
    const int width = (int)chars.size();
    int from = line == first.LINE ? first.COL : 0;
    const int to = line == last.LINE ? std::min(last.COL, width - 1) : width - 1;
    if (from > 0 && from < width && chars[(size_t)from] == 0)
    {
      from--;
    }

    std::string part;
    for (int col = from; col <= to; col++)
    {
      if (chars[(size_t)col] != 0)
      {
        terminal_append_utf8(part, chars[(size_t)col]);
      }
    }

    // The blank rest of a line is not part of it, unless the line runs on into the next.
    bool nothing_after = true;
    for (int col = to + 1; col < width; col++)
    {
      nothing_after = nothing_after && (chars[(size_t)col] == U' ' || chars[(size_t)col] == 0);
    }
    if (wrapped == false && nothing_after)
    {
      part.erase(part.find_last_not_of(' ') + 1);
    }

    text += part;
    if (line != last.LINE && wrapped == false)
    {
      text += '\n';
    }
  }
  return text;
}

void TERMINAL_SCREEN::select_word_or_line(TERMINAL &Term, TEXT_PLACE At, bool Whole_Line)
{
  // A word is what runs between spaces, brackets, quotes and the like: a path or a web address is one word.
  const std::u32string between = U" \"'`()[]{}<>|,;";
  auto in_word = [&](char32_t Ch) { return between.find(Ch) == std::u32string::npos && (Ch < 0x2500 || Ch > 0x259F); };

  TEXT_PLACE first = At;
  TEXT_PLACE last = At;
  {
    const std::unique_lock<std::mutex> lock = Term.lock_screen();
    std::u32string chars;
    std::u32string other;
    bool wrapped = false;
    bool other_wrapped = false;
    if (Term.read_line(At.LINE, chars, wrapped) == false || At.COL >= (int)chars.size())
    {
      return;
    }
    if (Whole_Line)
    {
      // The line as it was written: with the rows it ran on into, and from.
      while (first.LINE > 0 && Term.read_line(first.LINE - 1, other, other_wrapped) && other_wrapped)
      {
        first.LINE--;
      }
      while (Term.read_line(last.LINE, other, other_wrapped) && other_wrapped)
      {
        last.LINE++;
      }
      first.COL = 0;
      last.COL = Term.cols() - 1;
    }
    else
    {
      if (chars[(size_t)At.COL] != 0 && in_word(chars[(size_t)At.COL]) == false)
      {
        return;
      }
      // Back, and then on, over the word (and over the edge of the screen where the line runs on).
      std::u32string line = chars;
      while (true)
      {
        TEXT_PLACE before = first;
        std::u32string before_line = line;
        if (before.COL > 0)
        {
          before.COL--;
        }
        else if (before.LINE > 0 && Term.read_line(before.LINE - 1, before_line, other_wrapped) && other_wrapped && before_line.empty() == false)
        {
          before.LINE--;
          before.COL = (int)before_line.size() - 1;
        }
        else
        {
          break;
        }
        if (before_line[(size_t)before.COL] != 0 && in_word(before_line[(size_t)before.COL]) == false)
        {
          break;
        }
        first = before;
        line = before_line;
      }
      line = chars;
      bool line_wrapped = wrapped;
      while (true)
      {
        TEXT_PLACE after = last;
        std::u32string after_line = line;
        bool after_wrapped = line_wrapped;
        if (after.COL + 1 < (int)line.size())
        {
          after.COL++;
        }
        else if (line_wrapped && Term.read_line(after.LINE + 1, after_line, after_wrapped) && after_line.empty() == false)
        {
          after.LINE++;
          after.COL = 0;
        }
        else
        {
          break;
        }
        if (after_line[(size_t)after.COL] != 0 && in_word(after_line[(size_t)after.COL]) == false)
        {
          break;
        }
        last = after;
        line = after_line;
        line_wrapped = after_wrapped;
      }
    }
  }

  SELECT_TERM = &Term;
  SELECT_ANCHOR = first;
  SELECT_HEAD = last;
  copy_selection(Term);
}

void TERMINAL_SCREEN::copy_selection(TERMINAL &Term)
{
  SELECT_TEXT = selected_text(Term);
  if (SELECT_TEXT.find_first_not_of(" \n") == std::string::npos)
  {
    clear_selection();                              // (nothing there: the clipboard keeps what it had)
    return;
  }
  ImGui::SetClipboardText(SELECT_TEXT.c_str());
}

void TERMINAL_SCREEN::clear_selection()
{
  SELECT_TERM = nullptr;
  SELECTING = false;
  SELECT_TEXT.clear();
}

void TERMINAL_SCREEN::paste_clipboard(TERMINAL &Term)
{
  const char *text = ImGui::GetClipboardText();
  if (text != nullptr && text[0] != '\0')
  {
    clear_selection();
    Term.paste(text);
  }
}

void TERMINAL_SCREEN::pointer_terminal(system_data &sdSysData, TERMINAL *Term, bool Hovered, bool Active)
{
  const ImGuiIO &io = ImGui::GetIO();
  const unsigned long time = sdSysData.PROGRAM_TIME.current_frame_time();
  const int modifiers = (io.KeyAlt ? 8 : 0) + (io.KeyCtrl ? 16 : 0);     // (Shift is not passed on: it keeps the mouse here)

  // What the program on the screen wants of the mouse.  Nothing while sliding, or while looking back through the scrollback.
  int tracking = 0;
  bool extended = false;
  int rows = 0;
  int cols = 0;
  if (Term != nullptr && SLIDING == false)
  {
    const std::unique_lock<std::mutex> lock = Term->lock_screen();
    tracking = Term->view_offset() == 0 ? Term->mouse_tracking() : 0;
    extended = Term->mouse_sgr();
    rows = Term->rows();
    cols = Term->cols();
  }
  const bool to_program = tracking != 0 && io.KeyShift == false && TEXT_CELL.x > 0.0f && TEXT_CELL.y > 0.0f;

  auto column = [&](float X) { return std::max(0, std::min(cols - 1, (int)std::floor((X - TEXT_ORIGIN.x) / TEXT_CELL.x))); };
  auto line = [&](float Y) { return std::max(0, std::min(rows - 1, (int)std::floor((Y - TEXT_ORIGIN.y) / TEXT_CELL.y))); };

  auto send = [&](int Button, float X, float Y, bool Release, bool Motion)
  {
    PROGRAM_COL = column(X);
    PROGRAM_ROW = line(Y);
    const std::string report = mouse_report(Button, PROGRAM_COL, PROGRAM_ROW, Release, Motion, modifiers, extended);
    if (report.empty() == false)
    {
      Term->send_command(report);
    }
  };
  auto press = [&](int Button, float X, float Y)
  {
    send(Button, X, Y, false, false);
    PROGRAM_HAS = Term;
    PROGRAM_BUTTON = Button;
  };
  auto release = [&](float X, float Y)
  {
    if (PROGRAM_HAS == Term && Term != nullptr && tracking != 0 && tracking != 9)      // (mode 9 hears of presses only)
    {
      send(PROGRAM_BUTTON, X, Y, true, false);
    }
    PROGRAM_HAS = nullptr;
  };
  auto drag = [&](float X, float Y)
  {
    if (PROGRAM_HAS == Term && tracking >= 1002 && (column(X) != PROGRAM_COL || line(Y) != PROGRAM_ROW))
    {
      send(PROGRAM_BUTTON, X, Y, false, true);
    }
  };

  auto place = [&](float X, float Y)
  {
    const std::unique_lock<std::mutex> lock = Term->lock_screen();
    return TEXT_PLACE{Term->view_first_line() + (uint64_t)line(Y), column(X)};
  };
  const bool can_select = Term != nullptr && SLIDING == false && rows > 0 && cols > 0 && TEXT_CELL.x > 0.0f && TEXT_CELL.y > 0.0f;

  // A selection belongs to the console on the screen, and to what it says there.
  if (SELECT_TERM != nullptr && (SELECT_TERM != Term || (SELECTING == false && selected_text(*Term) != SELECT_TEXT)))
  {
    clear_selection();
  }

  // The radial menu, once it waits for taps, has the pointer to itself: no gestures meanwhile.
  if (MENU.sticky())
  {
    menu_terminal(sdSysData, Term, Active && ImGui::IsMouseDown(ImGuiMouseButton_Left), Active);
    return;
  }

  // An ImGui app is showing: the pointer goes to it (a swipe and a long press excepted).
  if (Term != nullptr && SLIDING == false && Term->imgui_layer().active())
  {
    layer_pointer(sdSysData, *Term, Hovered, Active);
    return;
  }

  // The left button, and a finger.
  POINTER_EVENTS.clear();
  POINTER.update(time, Active && ImGui::IsMouseDown(ImGuiMouseButton_Left), io.MousePos.x, io.MousePos.y, POINTER_EVENTS);

  for (const POINTER_GESTURE::EVENT &event : POINTER_EVENTS)
  {
    switch (event.WHAT)
    {
      case POINTER_GESTURE::KIND::TAP:
        if (to_program)
        {
          press(0, event.X, event.Y);
          release(event.X, event.Y);
        }
        else
        {
          // One tap, two (a word) or three (a line).
          const bool again = TAPS > 0 && TAPS < 3 && time - LAST_TAP_TIME <= DOUBLE_TAP_MS &&
                             std::fabs(event.X - LAST_TAP.x) < 20.0f && std::fabs(event.Y - LAST_TAP.y) < 20.0f;
          TAPS = again ? TAPS + 1 : 1;
          LAST_TAP_TIME = time;
          LAST_TAP = ImVec2(event.X, event.Y);
          clear_selection();
          if (TAPS > 1 && can_select)
          {
            select_word_or_line(*Term, place(event.X, event.Y), TAPS == 3);
          }
        }
        break;
      case POINTER_GESTURE::KIND::LONG_PRESS:
        if (Term != nullptr && SLIDING == false)
        {
          long_press(sdSysData, *Term, ImVec2(event.X, event.Y));
        }
        break;
      case POINTER_GESTURE::KIND::SWIPE:
        swipe(sdSysData, event.WAY);
        break;
      case POINTER_GESTURE::KIND::DRAG_BEGIN:
        if (to_program)
        {
          clear_selection();
          press(0, event.X, event.Y);
        }
        else if (can_select)
        {
          clear_selection();
          SELECT_TERM = Term;
          SELECT_ANCHOR = SELECT_HEAD = place(event.X, event.Y);
          SELECTING = true;
        }
        break;
      case POINTER_GESTURE::KIND::DRAG_MOVE:
        drag(event.X, event.Y);
        break;
      case POINTER_GESTURE::KIND::DRAG_END:
        drag(event.X, event.Y);
        release(event.X, event.Y);
        if (SELECTING && can_select)
        {
          SELECT_HEAD = place(event.X, event.Y);
          SELECTING = false;
          copy_selection(*Term);
        }
        break;
    }
  }

  // While selecting: the far end follows the pointer, and above or below the text the view moves through the scrollback.
  if (SELECTING && can_select)
  {
    const int way = io.MousePos.y < TEXT_ORIGIN.y ? 1 : (io.MousePos.y > TEXT_ORIGIN.y + TEXT_CELL.y * (float)rows ? -1 : 0);
    if (way != 0 && time - LAST_SCROLL_TIME >= 50)
    {
      LAST_SCROLL_TIME = time;
      Term->scroll_view(way);
    }
    SELECT_HEAD = place(io.MousePos.x, io.MousePos.y);
  }

  menu_terminal(sdSysData, Term, Active && ImGui::IsMouseDown(ImGuiMouseButton_Left), Active);
  if (MENU.is_open())
  {
    return;                                         // the pointer is the menu's
  }

  // The middle button pastes.
  if (to_program == false && Term != nullptr && Hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
  {
    paste_clipboard(*Term);
  }

  if (to_program == false)
  {
    return;
  }

  // The middle and right buttons have no gestures: they go as they are.
  for (int button = ImGuiMouseButton_Right; button <= ImGuiMouseButton_Middle; button++)
  {
    const int code = button == ImGuiMouseButton_Right ? 2 : 1;
    if (Hovered && ImGui::IsMouseClicked(button))
    {
      press(code, io.MousePos.x, io.MousePos.y);
    }
    else if (PROGRAM_HAS == Term && PROGRAM_BUTTON == code)
    {
      if (ImGui::IsMouseDown(button))
      {
        drag(io.MousePos.x, io.MousePos.y);
      }
      else
      {
        release(io.MousePos.x, io.MousePos.y);
      }
    }
  }

  // The wheel, a report a notch.
  if (Hovered && io.MouseWheel != 0.0f)
  {
    const int notches = std::max(1, std::min(5, (int)std::lround(std::fabs(io.MouseWheel))));
    for (int i = 0; i < notches; i++)
    {
      send(io.MouseWheel > 0.0f ? 64 : 65, io.MousePos.x, io.MousePos.y, false, false);
    }
  }

  // Movement with no button held, for programs that want all of it.
  if (tracking == 1003 && Hovered && ImGui::IsAnyMouseDown() == false &&
      (column(io.MousePos.x) != PROGRAM_COL || line(io.MousePos.y) != PROGRAM_ROW))
  {
    send(3, io.MousePos.x, io.MousePos.y, false, true);
  }
}

float TERMINAL_SCREEN::slide_place(system_data &sdSysData)
{
  // vtmux's times: one console takes SLIDE_STEP_MS; several take longer, up to twice that; the rest of a step less, down to 0.3 of it.
  static const float SLIDE_STEP_MS = 1000.0f;

  const int count = (int)sdSysData.TERMINAL_THREADS.size();
  const int selected = sdSysData.PANEL_CONTROL.PANELS.TERMINAL_SELECTED;
  const unsigned long time = sdSysData.PROGRAM_TIME.current_frame_time();

  if (SLIDE_STARTED == false || count < SLIDE_COUNT)
  {
    // The first frame, or a console closed and the row changed: no slide.
    SLIDE.set((float)selected);
    SLIDE_STARTED = true;
  }
  else if ((float)selected != SLIDE.target())
  {
    // Whoosh and stop (see animate.h).  A slide under way carries on from where it is.
    const float steps = std::fabs((float)selected - SLIDE.value(time));
    SLIDE.move_to(time, (float)selected,
                  SLIDE_STEP_MS * (steps <= 1.0f ? std::max(0.3f, steps) : std::min(2.0f, 1.0f + 0.25f * (steps - 1.0f))));
  }
  SLIDE_COUNT = count;

  return SLIDE.value(time);
}

void TERMINAL_SCREEN::display(system_data &sdSysData)
{
  /*
  Darn - this is pointless
  // Print Messages (placed here because terminals have no process points.  maybe add later)
  for (size_t term_num = 0; term_num < sdSysData.TERMINAL_THREADS.size(); term_num++)
  {
    if (sdSysData.TERMINAL_THREADS[term_num] -> MESSAGES.size() > 0)
    {
      for (size_t message = 0; message < sdSysData.TERMINAL_THREADS[term_num] -> MESSAGES.size(); message++)
      {
        sdSysData.SCREEN_COMMS.printw(sdSysData.TERMINAL_THREADS[term_num] -> MESSAGES[message]);
      }
      sdSysData.TERMINAL_THREADS[term_num] -> MESSAGES.clear();
    }
  }
  */

  // Whenever this screen is shown the keyboard is its own, also while it asks a question or has no console: the main program's
  //  keyboard commands are off.
  sdSysData.PANEL_CONTROL.console_disable();

  // Screen
  ImVec4 working_area = get_working_area();
  
  ImGui::BeginChild("Terminal", ImVec2(working_area.z, working_area.w), false,
                  ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoScrollWithMouse |
                  sdSysData.SCREEN_DEFAULTS.flags_c);

  {
    // Under everything, for the mouse and the finger.  (The console panels take no mouse, so it all reaches this.)
    ImGui::SetCursorPos(ImVec2(0,0));
    ImGui::InvisibleButton("Console Pointer", ImVec2(working_area.z, working_area.w),
                           ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight | ImGuiButtonFlags_MouseButtonMiddle);
    const bool pointer_hovered = ImGui::IsItemHovered();
    const bool pointer_active = ImGui::IsItemActive();

    // A console panel fills the room, with a border; what is in it stands in from the border by the window padding.
    const ImVec2 panel_size = ImVec2(working_area.z, working_area.w);

    int &selected = sdSysData.PANEL_CONTROL.PANELS.TERMINAL_SELECTED;
    const int count = (int)sdSysData.TERMINAL_THREADS.size();

    if (count > 0)
    {
      // (Consoles whose shell ended are taken out of the list by main, so the number may point past the end.)
      selected = std::max(0, std::min(selected, count - 1));

      // Alt and Left or Right: the console before or after, round and round (as in vtmux).
      const ImGuiIO &io = ImGui::GetIO();
      if (io.KeyAlt && io.KeyCtrl == false && io.KeyShift == false && ASK.is_open() == false && MENU_EDITOR.is_open() == false)
      {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false))
        {
          turn_console(sdSysData, -1);
        }
        else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false))
        {
          turn_console(sdSysData, 1);
        }
      }

      // Opening or closing a console (see start_change).  Another one being selected meanwhile ends it.
      const unsigned long time = sdSysData.PROGRAM_TIME.current_frame_time();
      if (CHANGING != CHANGE::NONE &&
          (CHANGE_PART.is_moving(time) == false || sdSysData.TERMINAL_THREADS[selected].get() != CHANGE_TO))
      {
        end_change();
      }

      // Only the consoles in view get a panel and are drawn: one, or two while sliding.
      const float place = slide_place(sdSysData);
      SLIDING = place != (float)selected || CHANGING != CHANGE::NONE;

      // The border is the program's own style (rasfled: SCREEN4::set_screen_default_colors).  The panel's background is made clear rather
      //  than left out with ImGuiWindowFlags_NoBackground: ImGui draws no border round a window with that flag.
      ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
      auto panel = [&](const std::string &Name, float X, float Y, TERMINAL &Term)
      {
        ImGui::SetCursorPos(ImVec2(std::round(X), std::round(Y)));
        if (ImGui::BeginChild(Name.c_str(), panel_size, PANEL_BORDER, ImGuiWindowFlags_NoInputs | sdSysData.SCREEN_DEFAULTS.flags_c))
        {
          AREA = ImGui::GetContentRegionAvail();
          display_terminal(sdSysData, Term);
        }
        ImGui::EndChild();
      };

      if (CHANGING == CHANGE::NONE)
      {
        const int first = std::max(0, (int)std::floor(place));
        const int last = std::min(count - 1, (int)std::ceil(place));
        for (int pos = first; pos <= last; pos++)
        {
          panel("Console " + to_string(pos), ((float)pos - place) * panel_size.x, 0.0f, *sdSysData.TERMINAL_THREADS[pos]);
        }
      }
      else
      {
        // Two steps, as vtmux: the old one leaves, speeding up; then the new one arrives, slowing to a stop.
        const float part = CHANGE_PART.value(time);
        const bool leaving = part < 0.5f;
        const float leave = std::pow(std::min(1.0f, part * 2.0f), 3.0f);
        const float arrive = 1.0f - std::pow(1.0f - std::max(0.0f, part * 2.0f - 1.0f), 3.0f);

        if (leaving && CHANGING == CHANGE::CLOSING)
        {
          panel("Console leaving", 0.0f, -leave * panel_size.y, *LEAVING);
        }
        else if (leaving)
        {
          for (int pos = 0; pos < count; pos++)
          {
            if (sdSysData.TERMINAL_THREADS[pos].get() == CHANGE_FROM)
            {
              panel("Console " + to_string(pos), -leave * panel_size.x, 0.0f, *CHANGE_FROM);
            }
          }
        }
        else
        {
          const float x = CHANGING == CHANGE::CLOSING ? CLOSE_SIDE * (1.0f - arrive) * panel_size.x : 0.0f;
          const float y = CHANGING == CHANGE::OPENING ? -(1.0f - arrive) * panel_size.y : 0.0f;
          panel("Console " + to_string(selected), x, y, *sdSysData.TERMINAL_THREADS[selected]);
        }
      }
      ImGui::PopStyleColor();
    }

    if (count == 0)
    {
      // (There is no button to press: say how to get one back.)
      const char *none = "No console.  Swipe down for a new one.";
      const ImVec2 size = ImGui::CalcTextSize(none);
      ImGui::SetCursorPos(ImVec2((panel_size.x - size.x) * 0.5f, (panel_size.y - size.y) * 0.5f));
      ImGui::TextUnformatted(none);
    }

    for (auto &console : sdSysData.TERMINAL_THREADS)
    {
      std::string copied;
      if (console->take_clipboard(copied))
      {
        ImGui::SetClipboardText(copied.c_str());
      }
    }

    pointer_terminal(sdSysData, count > 0 ? sdSysData.TERMINAL_THREADS[selected].get() : nullptr, pointer_hovered, pointer_active);

    // A question, over everything.  The keys are its own while it is up, and in the frame it is answered.
    //  (So are the radial menu's forms.)
    const bool asking = ASK.is_open() || MENU_EDITOR.is_open();
    const ImVec2 corner = ImGui::GetWindowPos();
    const ImVec2 middle = ImVec2(corner.x + panel_size.x * 0.5f, corner.y + panel_size.y * 0.5f);
    answer_question(sdSysData, middle);
    MENU_EDITOR.draw(MENU_CONFIG, action_infos(), sdSysData.SCREEN_DEFAULTS.SIZE_BUTTON, middle, panel_size, menu_style(sdSysData));
    if (asking || ASK.is_open() || MENU_EDITOR.is_open())
    {
      ImGui::GetIO().InputQueueCharacters.clear();
    }

    // Last, so that a console just selected gets the keys.
    if (sdSysData.TERMINAL_THREADS.size() > 0 && asking == false && ASK.is_open() == false && MENU_EDITOR.is_open() == false)
    {
      keyboard_terminal(sdSysData, *sdSysData.TERMINAL_THREADS[selected]);
    }

    ImGui::EndChild();
  }

}

// ---------------------------------------------------------------------------------------

#endif