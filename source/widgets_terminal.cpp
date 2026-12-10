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
#include "regis_draw.h"

// ---------------------------------------------------------------------------------------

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
    Term.get_row(row, CURSOR_ON, row_cells);
    const int cols = std::min(Cols, (int)row_cells.size());
    const float y = Origin.y + (float)row * Cell_H;

    row_styles.resize((size_t)cols);
    for (int col = 0; col < cols; col++)
    {
      row_styles[(size_t)col] = resolve_cell_style_corpo(row_cells[(size_t)col], own_text_color, CURSOR_ON, corpo);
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
      RUN_TEXT.clear();

      while (col < cols)
      {
        const TERMINAL_CELL &cell = row_cells[(size_t)col];
        if ((cell.ATTRS & vtmux::ATTR_WIDE_TAIL) || row_styles[(size_t)col].same_text_style(style) == false)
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
        list->AddText(font_for(style), Cell_H, ImVec2(x0, y), style.FG, RUN_TEXT.c_str(), RUN_TEXT.c_str() + RUN_TEXT.size());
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

void TERMINAL_SCREEN::display_terminal(system_data &sdSysData, TERMINAL &Term)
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
          std::lock_guard<std::mutex> lock(Term.BUF_MUTEX);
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

        if (scroll_io.MouseWheel != 0.0f && ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows))
        {
          Term.scroll_view((int)std::lround(scroll_io.MouseWheel * 3.0f));
        }
      }

      // Determine the current cursor key mode to send the correct sequence
      bool app_cursor_mode = false;
      {
        std::lock_guard<std::mutex> lock(Term.BUF_MUTEX);
        app_cursor_mode = Term.application_cursor_keys();
      }

      // Sequences (Normal: CSI, Application: SS3)
      const char* up_seq    = app_cursor_mode ? "\x1BOA" : "\x1B[A";
      const char* down_seq  = app_cursor_mode ? "\x1BOB" : "\x1B[B";
      const char* right_seq = app_cursor_mode ? "\x1BOC" : "\x1B[C";
      const char* left_seq  = app_cursor_mode ? "\x1BOD" : "\x1B[D";

      // --- Arrow Keys for Navigation (Prioritized 1) ---
      if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true))
      {
        command_to_send = up_seq;
      }
      else if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true))
      {
        command_to_send = down_seq;
      }
      else if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, true))
      {
        command_to_send = left_seq;
      }
      else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, true))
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
      // Delete (sends Ctrl+D/EOF, which is common behavior)
      else if (ImGui::IsKeyPressed(ImGuiKey_Delete, true))
      {
        // Send Ctrl+D (EOF/Delete)
        command_to_send = std::string("\x04");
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
      else if (ImGui::IsKeyPressed(ImGuiKey_Insert, false))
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
          if (ImGui::IsKeyPressed((ImGuiKey)i, true))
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
        Term.send_command(command_to_send);
        ImGui::SetKeyboardFocusHere();
      }

      // 2. Handle Printable Characters (Letters, Numbers, Symbols) - Text Input
      // This is run independently of the special key checks above.
      ImGuiIO& io = ImGui::GetIO();
      if (io.InputQueueCharacters.size() > 0)
      {
        // Lock the terminal's mutex before sending characters to ensure thread safety
        // if the terminal state relies on input order.
        std::lock_guard<std::mutex> lock(Term.get_mutex()); 

        for (ImWchar c : io.InputQueueCharacters)
        {
          // Send the exact character that ImGui resolved from the keyboard state, as UTF-8.  (It was cut to one byte before, which
          //  broke anything typed that is not plain ASCII.)
          std::string char_to_send;
          terminal_append_utf8(char_to_send, (char32_t)c);
          if (char_to_send.empty() == false)
          {
            Term.send_command(char_to_send);
          }
        }

        // Clear the queue for the next frame
        io.InputQueueCharacters.clear();
      }
    }
  }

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
      std::lock_guard<std::mutex> lock(Term.BUF_MUTEX);

      {
        ImVec2 start_position = ImVec2(0.0f,0.0f);
#if IMGUI_VERSION_NUM >= 19200
        float font_height = ImGui::GetFontSize();       // (imterm: ImFont::FontSize is gone from ImGui 1.92 on.)
#else
        float font_height = ImGui::GetFont()->FontSize;
#endif

        ImGui::PushFont(sdSysData.PANEL_CONTROL.FONT_CONSOLE);

        // Where the text starts on the screen, and how wide one character is.  The ReGIS
        //  drawing covers this area.
        ImGui::SetCursorPos(start_position);
        const ImVec2 text_screen_position = ImGui::GetCursorScreenPos();
        // (ImGui::CalcTextSize rounds its answer up to a whole pixel: one "M" of this font,
        //  9.31 pixels wide, would be measured as 10.  A whole line is measured and divided, so
        //  the rounding is lost in it.  Otherwise the graphics are wider than the text.)
        const float cell_width = ImGui::CalcTextSize(std::string(100, 'M').c_str()).x / 100.0f;

        // (imterm: the terminal was told the size of a cell, and the grid was fitted to the window, above.)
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

        // Backgrounds, then the graphics, then the letters.
        draw_rows(sdSysData, Term, text_screen_position, cell_width, font_height, term_rows, term_cols,
                  draw_graphics);

        // Looking back: say so, and how far, at the top right.
        if (Term.view_offset() > 0)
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

  // Screen
  ImVec4 working_area = get_working_area();
  
  ImGui::BeginChild("Terminal", ImVec2(working_area.z, working_area.w), false,
                  ImGuiWindowFlags_NoNavInputs | ImGuiWindowFlags_NoNavFocus | sdSysData.SCREEN_DEFAULTS.flags_c);

  {
    // The buttons are drawn over everything else, ReGIS graphics included: they are
    //  submitted first, on channel 1, and the text and graphics after, on channel 0.
    ImDrawList *terminal_draw_list = ImGui::GetWindowDrawList();
    terminal_draw_list->ChannelsSplit(2);
    terminal_draw_list->ChannelsSetCurrent(1);

    ImGui::SetCursorPos(ImVec2(0,0));
    if (SHOW_BUTTONS == false)
    {
      if (ImGui::InvisibleButton("Hide Buttons", ImVec2(working_area.z, working_area.w)))
      {
        SHOW_BUTTONS = true;
        SHOW_BUTTONS_TIMER.set(sdSysData.PROGRAM_TIME.current_frame_time(), 30000);
      }
    }
    else
    {
      if (SHOW_BUTTONS_TIMER.is_ready(sdSysData.PROGRAM_TIME.current_frame_time()))
      {
        SHOW_BUTTONS = false;
      }
    }

    if (SHOW_BUTTONS)
    {
      // imterm: no terminal tabs, there is one terminal.
      ImGui::SetCursorPos(ImVec2(0.0f, 0.0f));

      // Corpo mode, and its theme color.  (rasfled sets these from its own panels; these two buttons are imterm's.)
      if (BC_CORPO.button_toggle_color(sdSysData, "Corpo", "Normal",
                                        sdSysData.PANEL_CONTROL.COLOR_SELECT.void_color_v(),
                                        RAS_RED, RAS_BLUE, sdSysData.SCREEN_DEFAULTS.SIZE_BUTTON_TAB))
      {
        sdSysData.PANEL_CONTROL.COLOR_SELECT.toggle_void_color(sdSysData.PROGRAM_TIME.current_frame_time());
      }
      if (sdSysData.PANEL_CONTROL.COLOR_SELECT.void_color_v())
      {
        ImGui::SameLine();
        if (ImGui::Button("Theme##imterm_theme", sdSysData.SCREEN_DEFAULTS.SIZE_BUTTON_TAB))
        {
          // The next named color, White to Pink.  (A custom color counts as before the first.)
          const int current = sdSysData.PANEL_CONTROL.COLOR_SELECT.void_colr();
          const int next = (current < RAS_WHITE || current >= RAS_PINK) ? RAS_WHITE : current + 1;
          sdSysData.PANEL_CONTROL.COLOR_SELECT.void_color_set(sdSysData.PROGRAM_TIME.current_frame_time(), next);
        }
      }
    }

    terminal_draw_list->ChannelsSetCurrent(0);

    AREA = ImVec2(working_area.z, working_area.w);
    display_terminal(sdSysData, sdSysData.TERMINAL_THREAD);

    terminal_draw_list->ChannelsMerge();

    ImGui::EndChild();
  }

}

// ---------------------------------------------------------------------------------------

#endif