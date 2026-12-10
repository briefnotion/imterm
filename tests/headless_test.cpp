// imterm headless check: the real terminal.cpp and widgets_terminal.cpp, a real bash and a real
//  ImGui frame loop, with no window.  Types commands as keys and reads the screen back.
//  Run with tests/run.sh

#include <cstdio>
#include <unistd.h>
#include <cmath>
#include <algorithm>
#include <string>
#include <thread>
#include <chrono>

#include "../source/system.h"
#include "../source/widgets_terminal.h"

static int FAILS = 0, CHECKS = 0;
static void check(bool ok, const char *what) { CHECKS++; if (!ok) FAILS++; printf("  [%s] %s\n", ok ? "pass" : "FAIL", what); }

static system_data SD;
static TERMINAL_SCREEN SCREEN;

static void frame()
{
  SD.PROGRAM_TIME.update_frame_time();
  SD.PANEL_CONTROL.COLOR_SELECT.set_frame_time(SD.PROGRAM_TIME.current_frame_time());
  ImGui::NewFrame();
  ImGui::SetNextWindowPos(ImVec2(0, 0));
  ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
  ImGui::Begin("imterm", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
  SCREEN.display(SD);
  ImGui::End();
  ImGui::Render();
}

// Did the last frame draw anything in this color?  (Looks at the vertices of the draw lists, so it sees letters and rectangles alike.)
static bool drew_color(ImU32 color)
{
  ImDrawData *data = ImGui::GetDrawData();
  for (int list = 0; data != nullptr && list < data->CmdListsCount; list++)
  {
    const ImDrawList *draw_list = data->CmdLists[list];
    for (int v = 0; v < draw_list->VtxBuffer.Size; v++)
    {
      if (draw_list->VtxBuffer[v].col == color)
      {
        return true;
      }
    }
  }
  return false;
}

static ImU32 palette_color(int index)
{
  int r = 0, g = 0, b = 0;
  vtmux::palette_rgb(index, r, g, b);
  return IM_COL32(r, g, b, 255);
}

static void frames(int n, int ms = 20)
{
  for (int i = 0; i < n; i++) { frame(); std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
}

static void type(const std::string &text)
{
  ImGuiIO &io = ImGui::GetIO();
  for (char c : text) io.AddInputCharacter((unsigned int)c);
  frames(1);
}

static void press(ImGuiKey key)
{
  ImGuiIO &io = ImGui::GetIO();
  io.AddKeyEvent(key, true);  frames(1);
  io.AddKeyEvent(key, false); frames(1);
}

// The screen as text, one row per line.
static std::string screen_text()
{
  std::lock_guard<std::mutex> lock(SD.TERMINAL_THREAD.BUF_MUTEX);
  std::string out;
  std::string line, reverse, map;
  for (int r = 0; r < SD.TERMINAL_THREAD.rows(); r++)
  {
    SD.TERMINAL_THREAD.get_line_text(r, false, line, reverse, map);
    out += line + reverse + '\n';       // (the two layers, so reverse cells are found too)
  }
  return out;
}

int main()
{
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = ImVec2(900, 520);
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;   // no renderer: the atlas is never uploaded
  io.Fonts->AddFontFromFileTTF("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 18.0f);
  SD.PANEL_CONTROL.FONT_CONSOLE = io.Fonts->AddFontFromFileTTF("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", 18.0f);
  SD.PANEL_CONTROL.FONT_CONSOLE_BOLD = io.Fonts->AddFontFromFileTTF("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 18.0f);
  SD.PROGRAM_TIME.update_frame_time();
  SD.PANEL_CONTROL.COLOR_SELECT.init_and_set_intensity(SD.PROGRAM_TIME.current_frame_time(), 1.0f);
  SD.PANEL_CONTROL.COLOR_SELECT.void_color_set(SD.PROGRAM_TIME.current_frame_time(), RAS_RED);
  SD.PANEL_CONTROL.FONT_CONSOLE_ITALIC = io.Fonts->AddFontFromFileTTF("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Oblique.ttf", 18.0f);
  check(SD.PANEL_CONTROL.FONT_CONSOLE != nullptr, "console font loaded");

  SD.TERMINAL_THREAD.create();
  frames(40);                                   // bash starts and prints its prompt

  type("echo imterm_works_$((6*7))");
  press(ImGuiKey_Enter);
  frames(40);
  check(screen_text().find("imterm_works_42") != std::string::npos, "typed command ran and its output is on the screen");

  type("printf '\\033[31mred\\033[0m\\n'");
  press(ImGuiKey_Enter);
  frames(30);
  {
    const std::string text = screen_text();
    check(text.find("\nred") != std::string::npos && text.find("\n[31m") == std::string::npos && text.find("\n\033") == std::string::npos, "colour escape sequence is taken in, not printed");
  }

  // Colors: cells are drawn in their own.
  type("clear; printf '\\033[31mRED\\033[0m \\033[44mBLUE\\033[0m \\033[7mREV\\033[0m \\033[1;32mBOLD\\033[0m\\n'");
  press(ImGuiKey_Enter);
  frames(40);
  {
    const std::string text = screen_text();       // (the reverse and background cells are in the second layer of each row)
    check(text.find("RED") != std::string::npos && text.find("BLUE") != std::string::npos && text.find("REV") != std::string::npos &&
          text.find("BOLD") != std::string::npos, "the colored words are on the screen");
    frames(3);
    check(drew_color(palette_color(1)), "color: a red letter is drawn red");
    check(drew_color(palette_color(4)), "color: a blue background is drawn blue");
    check(drew_color(palette_color(10)), "color: bold green is the bright green");
    check(drew_color(IM_COL32(0, 0, 0, 255)), "color: reverse cells have black letters");
    frames(3);
    type("clear");
    press(ImGuiKey_Enter);
    frames(30);
  }

  // Holding a key repeats it (the keys that go to the shell as sequences: here Backspace), and typed non-ASCII text arrives whole.
  type("clear");
  press(ImGuiKey_Enter);
  frames(20);
  type("abcdefghij");
  frames(5);
  {
    ImGuiIO &io = ImGui::GetIO();
    io.AddKeyEvent(ImGuiKey_Backspace, true);
    frames(40, 20);                               // 0.8 s held: one press, then repeats after the delay
    io.AddKeyEvent(ImGuiKey_Backspace, false);
    frames(5);
    const std::string text = screen_text();
    check(text.find("abcdefghij") == std::string::npos && text.find("abcd") == std::string::npos,
          "holding Backspace repeats (more than one letter is gone)");
    press(ImGuiKey_Enter);
    frames(10);
    type("clear");
    press(ImGuiKey_Enter);
    frames(20);

    ImGuiIO &io2 = ImGui::GetIO();
    io2.AddInputCharacter(0xFF76);                // half-width katakana ｶ, as typed text
    frames(10);
    check(screen_text().find("\xEF\xBD\xB6") != std::string::npos, "a typed non-ASCII character reaches the screen as UTF-8");
    type("\x15");                                  // Ctrl-U: clear the line
    frames(5);
  }

  // The grid follows the window.  The shell is told the size too (stty reads it from the terminal).
  {
    const int rows_before = SD.TERMINAL_THREAD.rows(), cols_before = SD.TERMINAL_THREAD.cols();
    io.DisplaySize = ImVec2(1200, 700);
    frames(5);
    const int rows_after = SD.TERMINAL_THREAD.rows(), cols_after = SD.TERMINAL_THREAD.cols();
    printf("  (grid %d x %d -> %d x %d)\n", rows_before, cols_before, rows_after, cols_after);
    check(rows_after > rows_before && cols_after > cols_before, "a bigger window makes a bigger grid");
    type("clear; stty size");
    press(ImGuiKey_Enter);
    frames(40);
    const std::string expect = std::to_string(rows_after) + " " + std::to_string(cols_after);
    check(screen_text().find(expect + "\n") != std::string::npos || screen_text().find(expect) != std::string::npos, "the shell was told the new size (stty size)");
  }

  // Wide characters take two columns and the rest of the row stays in place.
  type("clear; printf 'ab\\xe4\\xb8\\xadcd\\n'");
  press(ImGuiKey_Enter);
  frames(40);
  check(screen_text().find("ab") != std::string::npos && screen_text().find("cd") != std::string::npos, "a wide character in a line does not break it");

  // Scrollback: lines that scroll off the top are kept (the widget does not show them yet).
  type("clear; seq 1 200");
  press(ImGuiKey_Enter);
  frames(60);
  check(screen_text().find("200") != std::string::npos, "output longer than the screen scrolls");

  // Resizing with scrollback: a smaller window pushes the top lines into the scrollback, a bigger one brings them back.
  {
    auto grid_rows = [&]() { std::lock_guard<std::mutex> l(SD.TERMINAL_THREAD.BUF_MUTEX); return SD.TERMINAL_THREAD.rows(); };
    auto cursor_row = [&]() { std::lock_guard<std::mutex> l(SD.TERMINAL_THREAD.BUF_MUTEX); return SD.TERMINAL_THREAD.cursor_row(); };
    auto history = [&]() { std::lock_guard<std::mutex> l(SD.TERMINAL_THREAD.BUF_MUTEX); return SD.TERMINAL_THREAD.scrollback_lines(); };
    auto first_row = [&]() { const std::string t = screen_text(); return t.substr(0, t.find('\n')); };

    const int big_rows = grid_rows();
    const int history_before = history();
    io.DisplaySize = ImVec2(900, 520);
    frames(6);
    const int small_rows = grid_rows();
    check(small_rows < big_rows, "a smaller window makes fewer rows");
    check(history() >= history_before + (big_rows - small_rows), "the rows that no longer fit went into the scrollback");
    check(screen_text().find("200") != std::string::npos, "the bottom of the screen stays (the last line is still shown)");
    io.DisplaySize = ImVec2(1200, 700);
    frames(6);
    check(grid_rows() == big_rows, "back to the big window: the rows are back");
    check(history() == history_before, "and the lines come back out of the scrollback");
    check(cursor_row() == big_rows - 1, "the cursor went down with the text");
    check(first_row().find_first_not_of(' ') != std::string::npos, "the top row shows a line from the scrollback, not an empty row");
  }

  // Looking back: Shift+PageUp, the wheel, Shift+End, and typing.
  {
    auto offset = [&]() { return SD.TERMINAL_THREAD.view_offset(); };
    auto rows_now = [&]() { std::lock_guard<std::mutex> l(SD.TERMINAL_THREAD.BUF_MUTEX); return SD.TERMINAL_THREAD.rows(); };
    auto first_row = [&]() { const std::string t = screen_text(); return t.substr(0, t.find('\n')); };

    check(offset() == 0, "the view starts on the live screen");
    const std::string live_first_row = first_row();

    io.AddKeyEvent(ImGuiMod_Shift, true);
    press(ImGuiKey_PageUp);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    frames(2);
    check(offset() == rows_now() - 1, "Shift+PageUp goes back one page");
    check(first_row() != live_first_row, "and shows older lines");
    check(screen_text().find("\n200") == std::string::npos, "the newest line is not on that page");

    io.AddKeyEvent(ImGuiMod_Shift, true);
    press(ImGuiKey_PageDown);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    frames(2);
    check(offset() == 0, "Shift+PageDown comes back to the live screen");

    io.AddKeyEvent(ImGuiMod_Shift, true);
    press(ImGuiKey_Home);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    frames(2);
    printf("  (after Shift+Home: offset %d, history %d, rows %d)\n", offset(), [&]() { std::lock_guard<std::mutex> l(SD.TERMINAL_THREAD.BUF_MUTEX); return SD.TERMINAL_THREAD.scrollback_lines(); }(), rows_now());
    check(offset() > rows_now(), "Shift+Home goes to the oldest line");
    io.AddKeyEvent(ImGuiMod_Shift, true);
    press(ImGuiKey_End);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    frames(2);
    check(offset() == 0, "Shift+End comes back to the live screen");

    io.AddMousePosEvent(200, 200);
    frames(3);
    io.AddMouseWheelEvent(0.0f, 2.0f);
    frames(2);
    check(offset() == 6, "the wheel goes back three lines a notch");
    io.AddMouseWheelEvent(0.0f, -1.0f);
    frames(2);
    check(offset() == 3, "and forward again");

    type("x");                                  // typing shows the live screen
    check(offset() == 0, "typing snaps back to the live screen");
    io.AddKeyEvent(ImGuiKey_Backspace, true);   // (take the x back out)
    frames(1);
    io.AddKeyEvent(ImGuiKey_Backspace, false);
    frames(2);

    // New output while looking back: the view stays on the same lines.
    type("sleep 1; seq 5000 5030");
    press(ImGuiKey_Enter);
    frames(3);
    io.AddKeyEvent(ImGuiMod_Shift, true);
    press(ImGuiKey_PageUp);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    frames(2);
    const std::string held_row = first_row();
    const int held_offset = offset();
    for (int i = 0; i < 40; i++) frames(1, 50);    // the output arrives
    check(offset() > held_offset, "output that scrolls while looking back moves the place along");
    check(first_row() == held_row, "so the same lines stay on the screen");
    io.AddKeyEvent(ImGuiMod_Shift, true);
    press(ImGuiKey_End);
    io.AddKeyEvent(ImGuiMod_Shift, false);
    frames(2);
    check(screen_text().find("5030") != std::string::npos, "and the live screen has the new output");
  }

  // ReGIS: a line drawn is kept, and a letter written over it takes it away.
  type("clear; printf '\\033Pp P[0,300] V[400,300] \\033\\\\'");
  press(ImGuiKey_Enter);
  frames(40);
  {
    std::lock_guard<std::mutex> lock(SD.TERMINAL_THREAD.BUF_MUTEX);
    check(SD.TERMINAL_THREAD.PLOT.visible() > 0, "a ReGIS line is drawn");
  }
  type("clear");                                 // clear screen: the drawing goes too
  press(ImGuiKey_Enter);
  frames(40);
  {
    std::lock_guard<std::mutex> lock(SD.TERMINAL_THREAD.BUF_MUTEX);
    check(SD.TERMINAL_THREAD.PLOT.visible() == 0, "clearing the screen takes the ReGIS drawing away");
  }

  // Keys with modifiers reach the shell the way xterm sends them (vtmux switches consoles on Alt-Left and Alt-Right).
  type("clear");
  press(ImGuiKey_Enter);
  frames(20);
  type("cat -v");
  press(ImGuiKey_Enter);
  frames(20);
  {
    ImGuiIO &io = ImGui::GetIO();
    auto chord = [&](ImGuiKey modifier, ImGuiKey held, ImGuiKey key)
    {
      io.AddKeyEvent(modifier, true);
      io.AddKeyEvent(held, true);
      frames(1);
      press(key);
      io.AddKeyEvent(held, false);
      io.AddKeyEvent(modifier, false);
      frames(3);
    };
    chord(ImGuiMod_Alt, ImGuiKey_LeftAlt, ImGuiKey_LeftArrow);
    chord(ImGuiMod_Alt, ImGuiKey_LeftAlt, ImGuiKey_RightArrow);
    chord(ImGuiMod_Ctrl, ImGuiKey_LeftCtrl, ImGuiKey_UpArrow);
    chord(ImGuiMod_Alt, ImGuiKey_LeftAlt, ImGuiKey_B);
    frames(10);
    const std::string text = screen_text();
    check(text.find("^[[1;3D") != std::string::npos, "Alt-Left is sent as ESC [ 1 ; 3 D");
    check(text.find("^[[1;3C") != std::string::npos, "Alt-Right is sent as ESC [ 1 ; 3 C");
    check(text.find("^[[1;5A") != std::string::npos, "Ctrl-Up is sent as ESC [ 1 ; 5 A");
    check(text.find("^[b") != std::string::npos, "Alt-B is sent as ESC b");
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    io.AddKeyEvent(ImGuiKey_LeftCtrl, true);
    frames(1);
    press(ImGuiKey_D);                               // Ctrl-D on an empty line ends cat
    io.AddKeyEvent(ImGuiKey_LeftCtrl, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    frames(3);
    press(ImGuiKey_Enter);
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    io.AddKeyEvent(ImGuiKey_LeftCtrl, true);
    frames(1);
    press(ImGuiKey_C);
    io.AddKeyEvent(ImGuiKey_LeftCtrl, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    frames(10);
  }

  // The stress program (if it is built) runs to its report inside the terminal, so the terminal answered it.
  if (access((std::string(IMTERM_BUILD_DIR) + "/imterm_stress").c_str(), X_OK) == 0)
  {
    type("clear; " + std::string(IMTERM_BUILD_DIR) + "/imterm_stress --seconds 0.5");
    press(ImGuiKey_Enter);
    for (int i = 0; i < 600 && screen_text().find("400 ReGIS vectors per frame") == std::string::npos; i++)
    {
      frames(1, 20);
    }
    const std::string text = screen_text();
    check(text.find("400 ReGIS vectors per frame") != std::string::npos, "the stress program runs every test and reports");
    check(text.find("did not answer") == std::string::npos, "the terminal answered the stress program");
    printf("%s\n", text.substr(text.find("imterm_stress,") == std::string::npos ? 0 : text.find("imterm_stress,"), 700).c_str());
    type("clear");
    press(ImGuiKey_Enter);
    frames(20);
  }

  // Corpo mode: cells' colors go onto black - theme - grey - white; the change fades.
  {
    CORPO_PALETTE palette;                           // theme red, white white, all the way over
    palette.BLEND = 1.0f;
    check(corpo_color(IM_COL32(0, 0, 0, 255), palette) == IM_COL32(0, 0, 0, 255), "corpo: black stays black");
    check(corpo_color(IM_COL32(255, 255, 255, 255), palette) == IM_COL32(255, 255, 255, 255), "corpo: white stays white");
    const ImU32 blue = corpo_color(IM_COL32(0, 0, 238, 255), palette);
    check((blue & 0xFF) > 200 && ((blue >> 8) & 0xFF) < 40 && ((blue >> 16) & 0xFF) < 40, "corpo: blue becomes about the theme color");

    TERMINAL_CELL cell;                              // white letter on a yellow background: both bright, kept apart
    cell.CH = U'x';
    cell.FG = vtmux::Color{vtmux::Color::Indexed, 15, 0, 0};
    cell.BG = vtmux::Color{vtmux::Color::Indexed, 11, 0, 0};
    const CELL_STYLE style = resolve_cell_style_corpo(cell, IM_COL32(255, 255, 255, 255), true, palette);
    check(corpo_level(style.BG) - corpo_level(style.FG) > 0.5f, "corpo: a letter too close to its background is moved away");
  }

  type("clear; printf '\\033[32mGREEN\\033[0m \\033[44mBLUE\\033[0m\\n'");
  press(ImGuiKey_Enter);
  frames(40);
  {
    COLOR_COMBOS &colors = SD.PANEL_CONTROL.COLOR_SELECT;
    colors.set_neo_duration(300.0f);
    frames(3);
    check(drew_color(palette_color(2)), "before corpo: green is drawn green");
    colors.void_color_v_set(SD.PROGRAM_TIME.current_frame_time(), true);
    frames(2);
    frames(60);                                      // the terminal's own fade is 2 seconds
    frames(60);
    check(!drew_color(palette_color(2)), "corpo: green is no longer drawn green");
    check(!drew_color(palette_color(4)), "corpo: the blue background is no longer blue");
    check(drew_color(IM_COL32(255, 255, 255, 255)), "corpo: ordinary text is white");
    colors.void_color_v_set(SD.PROGRAM_TIME.current_frame_time(), false);
    frames(60);
    frames(70);
    check(drew_color(palette_color(2)), "after corpo: green is green again");
    type("clear");
    press(ImGuiKey_Enter);
    frames(30);
  }

  // ReGIS colours: the colour map (S(M..)) and the colour of a line (W(I..)).  A line is drawn in its register's colour.
  type("clear; printf '\\033Pp S(M1(R100G0B0)) W(I1) P[0,300] V[400,300] \\033\\\\'");
  press(ImGuiKey_Enter);
  frames(40);
  {
    frames(3);
    frames(3);
    check(drew_color(IM_COL32(255, 0, 0, 255)), "color: a ReGIS line is drawn in its register's color");
    type("clear");
    press(ImGuiKey_Enter);
    frames(30);
  }

  // The real vtweather (if it is built), which asks the terminal what it is and then draws a ReGIS map.
  const char *vtweather_dir = getenv("VTWEATHER_DIR");     // a built vtweather checkout; the test is skipped without one
  if (vtweather_dir != nullptr && access((std::string(vtweather_dir) + "/build/vtweather").c_str(), X_OK) == 0)
  {
    type("clear; cd " + std::string(vtweather_dir) + " && ./build/vtweather --offline --no-color");
    press(ImGuiKey_Enter);
    for (int i = 0; i < 100; i++) frames(1, 50);
    {
      std::lock_guard<std::mutex> lock(SD.TERMINAL_THREAD.BUF_MUTEX);
      printf("  (vtweather drew %d shapes)\n", (int)SD.TERMINAL_THREAD.PLOT.visible());
      check(SD.TERMINAL_THREAD.PLOT.visible() > 20, "vtweather draws its ReGIS map");
    }
    // The window gets smaller while vtweather draws (it asked what the window is once, at the start): its pictures are laid out in
    //  cells of the size it was told, so they must still sit exactly on the text cells, covering the new grid and not more or less.
    {
      io.DisplaySize = ImVec2(700, 400);
      for (int i = 0; i < 100; i++) frames(1, 50);
      std::lock_guard<std::mutex> lock(SD.TERMINAL_THREAD.BUF_MUTEX);
      double x1 = -9, y1 = -9;
      for (const REGIS_SHAPE &shape : SD.TERMINAL_THREAD.PLOT.shapes())
      {
        if (!shape.ALIVE || shape.ERASED) continue;
        for (const REGIS_POINT &point : shape.POINTS) { x1 = std::max(x1, point.X); y1 = std::max(y1, point.Y); }
      }
      int plane_cols = 0, plane_rows = 0, plane_cell_w = 0, plane_cell_h = 0;
      SD.TERMINAL_THREAD.plane(plane_cols, plane_rows, plane_cell_w, plane_cell_h);
      const double spans_cols = x1 * plane_cols, spans_rows = y1 * plane_rows;
      printf("  (smaller window: grid %d x %d, the drawing spans %.1f x %.1f cells of the plane)\n", SD.TERMINAL_THREAD.rows(), SD.TERMINAL_THREAD.cols(), spans_rows, spans_cols);
      check(SD.TERMINAL_THREAD.PLOT.visible() > 20, "vtweather still draws its map in the smaller window");
      check(std::fabs(spans_cols - SD.TERMINAL_THREAD.cols()) < 1.5, "the drawing is as wide as the text grid");
      check(spans_rows <= SD.TERMINAL_THREAD.rows() + 0.5 && spans_rows > SD.TERMINAL_THREAD.rows() - 8.0, "and as tall as the text rows it was given");
      io.DisplaySize = ImVec2(1200, 700);
    }
    type("q");
    frames(40);
    type("cd; clear");
    press(ImGuiKey_Enter);
    frames(20);
  }

  press(ImGuiKey_UpArrow);                      // history: the last command comes back
  frames(30);
  check(screen_text().find("clear") != std::string::npos, "up arrow brings back the last command");

  check(SD.TERMINAL_THREAD.CELL_REAL_W > 5.0f && SD.TERMINAL_THREAD.CELL_REAL_H > 10.0f, "widget told the terminal the real cell size");

  io.AddKeyEvent(ImGuiMod_Ctrl, true);          // Ctrl+U clears the recalled command line
  press(ImGuiKey_U);
  io.AddKeyEvent(ImGuiMod_Ctrl, false);
  frames(5);
  type("exit");
  press(ImGuiKey_Enter);
  for (int i = 0; i < 60 && !SD.TERMINAL_THREAD.SHELL_EXITED; i++) frames(1, 50);
  check(SD.TERMINAL_THREAD.SHELL_EXITED, "typing exit ends the shell (the program would close)");

  printf("%d checks, %d failed\n", CHECKS, FAILS);
  ImGui::DestroyContext();
  return FAILS == 0 ? 0 : 1;
}
