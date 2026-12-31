// imterm headless check: the real terminal.cpp and widgets_terminal.cpp, a real bash and a real
//  ImGui frame loop, with no window.  Types commands as keys and reads the screen back.
//  Run with tests/run.sh

#include <cstdio>
#include <unistd.h>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <string>
#include <functional>
#include <thread>
#include <chrono>
#include <sys/stat.h>
#include <cstdlib>

#include "imgui_internal.h"
#include "../source/system.h"
#include "../source/command_line.h"
#include "../imterm_remote/imterm_theme.h"
#include "../source/settings.h"
#include "../source/screen4.h"
#include "../source/widgets_terminal.h"
#include "imterm_wire.h"

static int FAILS = 0, CHECKS = 0;
static void check(bool ok, const char *what) { CHECKS++; if (!ok) FAILS++; printf("  [%s] %s\n", ok ? "pass" : "FAIL", what); }

static system_data SD;
static TERMINAL_SCREEN SCREEN;
// The console on the screen.
static TERMINAL& term() { return *SD.TERMINAL_THREADS[(size_t)SD.PANEL_CONTROL.PANELS.TERMINAL_SELECTED]; }

static void frame()
{
  SD.PROGRAM_TIME.update_frame_time();
  SD.PANEL_CONTROL.COLOR_SELECT.set_frame_time(SD.PROGRAM_TIME.current_frame_time());
  static SCREEN4 screen4;
  screen4.set_screen_default_colors(SD);          // (the program's colors, as main.cpp applies them)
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
  std::lock_guard<std::mutex> lock(term().BUF_MUTEX);
  std::string out;
  std::string line, reverse, map;
  for (int r = 0; r < term().rows(); r++)
  {
    term().get_line_text(r, false, line, reverse, map);
    out += line + reverse + '\n';       // (the two layers, so reverse cells are found too)
  }
  return out;
}

// The screen of any terminal as text, one row per line.
static std::string text_of(TERMINAL &t)
{
  std::lock_guard<std::mutex> lock(t.BUF_MUTEX);
  std::string out;
  std::string line, reverse, map;
  for (int r = 0; r < t.rows(); r++)
  {
    t.get_line_text(r, false, line, reverse, map);
    out += line + '\n';
  }
  return out;
}

static bool wait_for(const std::function<bool()> &done, int ms = 5000)
{
  for (int waited = 0; waited < ms; waited += 10)
  {
    if (done()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return done();
}

int main()
{
  ImGui::CreateContext();
  ImGuiIO &io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = ImVec2(900, 520);
#if IMGUI_VERSION_NUM >= 19200
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;   // no renderer: the atlas is never uploaded
#endif
  io.Fonts->AddFontFromFileTTF("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 18.0f);
  SD.PANEL_CONTROL.FONT_CONSOLE = io.Fonts->AddFontFromFileTTF("/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf", 18.0f);
  SD.PANEL_CONTROL.FONT_CONSOLE_BOLD = io.Fonts->AddFontFromFileTTF("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf", 18.0f);
  SD.PROGRAM_TIME.update_frame_time();
  SD.PANEL_CONTROL.COLOR_SELECT.init_and_set_intensity(SD.PROGRAM_TIME.current_frame_time(), 1.0f);
  SD.PANEL_CONTROL.COLOR_SELECT.void_color_set(SD.PROGRAM_TIME.current_frame_time(), RAS_RED);
  SD.PANEL_CONTROL.FONT_CONSOLE_ITALIC = io.Fonts->AddFontFromFileTTF("/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Oblique.ttf", 18.0f);
  check(SD.PANEL_CONTROL.FONT_CONSOLE != nullptr, "console font loaded");
#if IMGUI_VERSION_NUM < 19200
  {
    unsigned char *atlas_pixels = nullptr;                       // (before 1.92 a renderer builds the atlas; here nobody does)
    int atlas_w = 0;
    int atlas_h = 0;
    io.Fonts->GetTexDataAsRGBA32(&atlas_pixels, &atlas_w, &atlas_h);
  }
#endif

  // The animation (animate.h): its places are worked out from the clock, so no frame rate is needed to try it.
  {
    ANIMATE_VALUE move;
    move.set(2.0f);
    check(move.value(0) == 2.0f && move.is_moving(0) == false, "animation: set() puts it there, not moving");
    move.move_to(1000, 3.0f, 1000.0f);
    check(move.value(1000) == 2.0f && move.value(1500) > 2.8f, "animation: whoosh, most of the way in half the time");
    check(move.value(1750) - move.value(1500) < move.value(1250) - move.value(1000), "animation: and slowing to a stop");
    check(move.value(2000) == 3.0f && move.value(9000) == 3.0f && move.is_moving(2000) == false,
          "animation: there on time, however late it is looked at (a slow system)");
    const float part_way = move.value(1500);
    move.move_to(1500, 1.0f, 1000.0f);
    check(move.value(1500) == part_way && move.value(2500) == 1.0f, "animation: turned round part of the way, no jump");
    move.move_to(3000, 2.0f, 1000.0f, ANIMATE_VALUE::CURVE::LINEAR);
    check(std::fabs(move.value(3500) - 1.5f) < 0.001f, "animation: the straight curve is half way at half time");
  }

  // What imterm is told when it starts, and a program run instead of the shell (a desktop shortcut carries one).
  {
    const COMMAND_LINE a = COMMAND_LINE::parse({"--hold", "--title", "Demo", "ssh", "-t", "me@box", "./app"});
    check(a.PROBLEM.empty() && a.HOLD && a.TITLE == "Demo" && a.COMMAND.size() == 4 && a.COMMAND[0] == "ssh" && a.COMMAND[3] == "./app", "command line: options, then the program and its arguments");
    const COMMAND_LINE b = COMMAND_LINE::parse({});
    check(b.PROBLEM.empty() && b.COMMAND.empty() && b.HOLD == false && b.TITLE == "imterm", "command line: nothing given means the shell");
    check(COMMAND_LINE::parse({"--bogus"}).PROBLEM.empty() == false && COMMAND_LINE::parse({"--title"}).PROBLEM.empty() == false, "command line: an unknown option, or --title without a text, is said");
    const COMMAND_LINE c = COMMAND_LINE::parse({"sh", "--hold"});
    check(c.HOLD == false && c.COMMAND.size() == 2 && c.COMMAND[1] == "--hold", "command line: after the program, options are the program's");
    const COMMAND_LINE d = COMMAND_LINE::parse({"--", "--hold"});
    check(d.HOLD == false && d.COMMAND.size() == 1 && d.COMMAND[0] == "--hold" && COMMAND_LINE::parse({"-h"}).HELP, "command line: -- ends the options; -h asks for help");
    check(b.HANDED == COMMAND_LINE::HAND::RIGHT && b.NO_TOUCH == false, "command line: right handed is the default, and there is a long press menu");
    check(COMMAND_LINE::parse({"--left-handed"}).HANDED == COMMAND_LINE::HAND::LEFT && COMMAND_LINE::parse({"--both-handed"}).HANDED == COMMAND_LINE::HAND::BOTH &&
              COMMAND_LINE::parse({"--right-handed", "--hold"}).HANDED == COMMAND_LINE::HAND::RIGHT && COMMAND_LINE::parse({"--right-handed", "--right-handed"}).PROBLEM.empty(),
          "command line: --left-handed, --both-handed, --right-handed");
    check(COMMAND_LINE::parse({"--left-handed", "--right-handed"}).PROBLEM.empty() == false, "command line: two different hands are said, not guessed");
    check(b.NO_SIXEL == false && COMMAND_LINE::parse({"--no-sixel", "--left-handed", "sh"}).NO_SIXEL && COMMAND_LINE::parse({"--no-sixel"}).PROBLEM.empty(), "command line: --no-sixel");
    check(COMMAND_LINE::parse({"--no-touch"}).NO_TOUCH && COMMAND_LINE::parse({"--no-touch", "--left-handed", "sh"}).COMMAND.size() == 1, "command line: --no-touch, with or without a hand");

    {
      TERMINAL t;
      t.set_command({"sh", "-c", "printf '%s|' \"$1\" \"$2\"; echo done_one", "x", "a b", "c  d"}, true);
      t.create();
      check(wait_for([&] { return t.SHELL_EXITED.load(); }) && t.HELD.load() == false, "a program runs instead of the shell, and the console closes when it ends well");
      check(text_of(t).find("a b|c  d|done_one") != std::string::npos, "its arguments arrive whole (spaces kept)");
    }
    {
      TERMINAL t;
      t.set_command({"sh", "-c", "echo said_this; exit 3"}, true);
      t.create();
      check(wait_for([&] { return t.HELD.load(); }), "a program that ends with an error is held (with --hold)");
      const std::string text = text_of(t);
      check(t.SHELL_EXITED.load() == false && text.find("said_this") != std::string::npos && text.find("ended with code 3") != std::string::npos, "what it said stays on the screen with a note, and the console stays");
      t.send_command("x");
      check(wait_for([&] { return t.SHELL_EXITED.load(); }), "a key closes a held console");
    }
    {
      TERMINAL t;
      t.set_command({"sh", "-c", "exit 3"}, false);
      t.create();
      check(wait_for([&] { return t.SHELL_EXITED.load(); }) && t.HELD.load() == false, "without --hold an error closes the console as before");
    }
    {
      TERMINAL t;
      t.set_command({"/no/such/program_imterm"}, true);
      t.create();
      check(wait_for([&] { return t.HELD.load(); }) && text_of(t).find("could not run") != std::string::npos, "a program that cannot be run is said, and held");
    }
  }

  SD.add_terminal();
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
    const int rows_before = term().rows(), cols_before = term().cols();
    io.DisplaySize = ImVec2(1200, 700);
    frames(5);
    const int rows_after = term().rows(), cols_after = term().cols();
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
    auto grid_rows = [&]() { std::lock_guard<std::mutex> l(term().BUF_MUTEX); return term().rows(); };
    auto cursor_row = [&]() { std::lock_guard<std::mutex> l(term().BUF_MUTEX); return term().cursor_row(); };
    auto history = [&]() { std::lock_guard<std::mutex> l(term().BUF_MUTEX); return term().scrollback_lines(); };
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
    auto offset = [&]() { return term().view_offset(); };
    auto rows_now = [&]() { std::lock_guard<std::mutex> l(term().BUF_MUTEX); return term().rows(); };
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
    printf("  (after Shift+Home: offset %d, history %d, rows %d)\n", offset(), [&]() { std::lock_guard<std::mutex> l(term().BUF_MUTEX); return term().scrollback_lines(); }(), rows_now());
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
    std::lock_guard<std::mutex> lock(term().BUF_MUTEX);
    check(term().PLOT.visible() > 0, "a ReGIS line is drawn");
  }
  type("clear");                                 // clear screen: the drawing goes too
  press(ImGuiKey_Enter);
  frames(40);
  {
    std::lock_guard<std::mutex> lock(term().BUF_MUTEX);
    check(term().PLOT.visible() == 0, "clearing the screen takes the ReGIS drawing away");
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
    check(text.find("^[[1;3D") == std::string::npos && text.find("^[[1;3C") == std::string::npos,
          "Alt-Left and Alt-Right change consoles and are not sent to the shell");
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
      std::lock_guard<std::mutex> lock(term().BUF_MUTEX);
      printf("  (vtweather drew %d shapes)\n", (int)term().PLOT.visible());
      check(term().PLOT.visible() > 20, "vtweather draws its ReGIS map");
    }
    // The window gets smaller while vtweather draws (it asked what the window is once, at the start): its pictures are laid out in
    //  cells of the size it was told, so they must still sit exactly on the text cells, covering the new grid and not more or less.
    {
      io.DisplaySize = ImVec2(700, 400);
      for (int i = 0; i < 100; i++) frames(1, 50);
      std::lock_guard<std::mutex> lock(term().BUF_MUTEX);
      double x1 = -9, y1 = -9;
      for (const REGIS_SHAPE &shape : term().PLOT.shapes())
      {
        if (!shape.ALIVE || shape.ERASED) continue;
        for (const REGIS_POINT &point : shape.POINTS) { x1 = std::max(x1, point.X); y1 = std::max(y1, point.Y); }
      }
      int plane_cols = 0, plane_rows = 0, plane_cell_w = 0, plane_cell_h = 0;
      term().plane(plane_cols, plane_rows, plane_cell_w, plane_cell_h);
      const double spans_cols = x1 * plane_cols, spans_rows = y1 * plane_rows;
      printf("  (smaller window: grid %d x %d, the drawing spans %.1f x %.1f cells of the plane)\n", term().rows(), term().cols(), spans_rows, spans_cols);
      check(term().PLOT.visible() > 20, "vtweather still draws its map in the smaller window");
      check(std::fabs(spans_cols - term().cols()) < 1.5, "the drawing is as wide as the text grid");
      check(spans_rows <= term().rows() + 0.5 && spans_rows > term().rows() - 8.0, "and as tall as the text rows it was given");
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

  check(term().CELL_REAL_W > 5.0f && term().CELL_REAL_H > 10.0f, "widget told the terminal the real cell size");

  // The Delete key deletes the character under the cursor (it used to send Ctrl+D, which an empty prompt takes as end of input).
  io.AddKeyEvent(ImGuiMod_Ctrl, true);
  press(ImGuiKey_U);
  io.AddKeyEvent(ImGuiMod_Ctrl, false);
  type("echo delQZ");
  press(ImGuiKey_LeftArrow);
  press(ImGuiKey_Delete);
  frames(5);
  check(screen_text().find("echo delQ") != std::string::npos && screen_text().find("echo delQZ") == std::string::npos,
        "the Delete key deletes the character under the cursor");
  check(term().SHELL_EXITED.load() == false, "and the Delete key does not end the shell");
  io.AddKeyEvent(ImGuiMod_Ctrl, true);          // Ctrl+U clears the recalled command line
  press(ImGuiKey_U);
  io.AddKeyEvent(ImGuiMod_Ctrl, false);
  frames(5);
  // The gesture sorter (gesture.h), with times and places of our own.
  {
    using G = POINTER_GESTURE;
    // Steps of {time, down, x, y}; what comes out, as letters: T tap, L long press, S swipe and its way, B M E a drag.
    struct STEP { unsigned long time; bool down; float x, y; };
    auto sort = [](std::initializer_list<STEP> steps)
    {
      G gesture;
      std::vector<G::EVENT> events;
      for (const STEP &step : steps) gesture.update(step.time, step.down, step.x, step.y, events);
      std::string out;
      for (const G::EVENT &event : events)
      {
        out += "TLSBME"[(int)event.WHAT];
        if (event.WHAT == G::KIND::SWIPE) out += " LRUD"[(int)event.WAY];
      }
      return out;
    };
    check(sort({{0, true, 100, 100}, {80, true, 104, 97}, {120, false, 104, 97}}) == "T", "gesture: down and up is a tap, with a little finger wobble");
    check(sort({{0, true, 100, 100}, {300, true, 100, 100}, {520, true, 101, 100}, {900, true, 300, 100}, {950, false, 300, 100}}) == "L",
          "gesture: held still is a long press, and nothing more comes of it");
    check(sort({{0, true, 100, 100}, {700, false, 100, 100}}) == "L", "gesture: also when the system was too slow to look in between");
    check(sort({{0, true, 300, 100}, {60, true, 200, 105}, {120, false, 120, 110}}) == "SL", "gesture: a quick flick left is a swipe");
    check(sort({{0, true, 100, 300}, {60, true, 105, 200}, {120, false, 108, 100}}) == "SU", "gesture: and up");
    check(sort({{0, true, 100, 100}, {100, true, 160, 100}, {300, true, 220, 100}, {400, true, 220, 100}, {500, true, 260, 100}, {600, false, 260, 100}}) == "BMME",
          "gesture: a slower movement is a drag");
    check(sort({{0, true, 100, 100}, {60, true, 130, 100}, {100, false, 130, 100}}) == "BE", "gesture: quick but short is a drag too, not a swipe");
    check(sort({{0, true, 100, 100}, {60, true, 180, 180}, {100, false, 250, 250}}) == "BE", "gesture: and quick but slanting");
  }

  // The radial menu (radial_menu.h) by itself: where the pointer is and whether it is held go in, a choice comes out.
  {
    const ImVec2 low(0.0f, 0.0f);
    const ImVec2 high(800.0f, 480.0f);
    const ImVec2 press(400.0f, 240.0f);
    RADIAL_MENU menu;
    auto items = []()
    {
      std::vector<RADIAL_ITEM> list;
      list.push_back({"A", 1});
      list.push_back({"More", 2, true, {{"M1", 21}, {"M2", 22, true, {{"N1", 221}, {"N2", 222}}}, {"M3", 23, false}}});
      list.push_back({"Off", 3, false});
      return list;
    };
    auto choose = [&](std::initializer_list<std::vector<int>> way)
    {
      menu.open(items(), press, low, high);
      menu.update(press, true);
      ImVec2 at = press;
      for (const std::vector<int> &step : way)
      {
        at = menu.spot(step);
        menu.update(at, true);
      }
      return menu.update(at, false);
    };
    menu.open(items(), press, low, high);
    check(menu.is_open() && menu.spot({0}).x < press.x - 50.0f, "menu: opens round the press, the first item on the left");
    menu.close();
    check(choose({{0}}) == 1 && menu.is_open() == false, "menu: let go on an item chooses it");
    check(choose({}) == 0 && menu.is_open() == false, "menu: let go without moving chooses nothing");
    check(choose({{0}, {}}) == 0, "menu: nor in the middle");
    check(choose({{2}}) == 0, "menu: nor on one that is off");
    check(choose({{1}}) == 0, "menu: nor on one that only leads further");
    check(choose({{1}, {1, 0}}) == 21, "menu: an item's own items are on the next ring");
    check(choose({{1}, {1, 1}, {1, 1, 1}}) == 222, "menu: and theirs on the one after");
    check(choose({{1}, {1, 2}}) == 0, "menu: off on an outer ring too");
    check(choose({{1}, {1, 0}, {0}}) == 1, "menu: and back in again");

    menu.open(items(), press, low, high);
    const ImVec2 left = menu.spot({0});
    check(menu.update(ImVec2(left.x - 300.0f, left.y), false) == 1, "menu: past the ring counts as on it");

    menu.open(items(), ImVec2(3.0f, 477.0f), low, high);
    bool inside = true;
    for (const std::vector<int> &path : {std::vector<int>{0}, std::vector<int>{1}, std::vector<int>{2}})
    {
      const ImVec2 at = menu.spot(path);
      inside = inside && at.x > 0.0f && at.x < 800.0f && at.y > 0.0f && at.y < 480.0f;
    }
    check(inside && menu.middle().x > 200.0f && menu.middle().y < 300.0f, "menu: pressed in a corner, it moves in so all its rings fit");
  }

  // Where the rings go for each hand: nothing in the part the hand covers, however many items and however deep, and still every item can be reached.
  {
    const ImVec2 low(0.0f, 0.0f), high(1200.0f, 900.0f), press(600.0f, 450.0f);
    auto list = [](int count)
    {
      std::vector<RADIAL_ITEM> items;
      for (int i = 0; i < count; i++)
      {
        items.push_back({"I" + std::to_string(i), 10 + i});
      }
      items[0].ITEMS = {{"a", 100}, {"b", 101, true, {{"c", 200}, {"d", 201}, {"e", 202}}}, {"f", 102}, {"g", 103}, {"h", 104}, {"i", 105}};
      items[(size_t)count - 1].ITEMS = {{"x", 300}, {"y", 301}};
      return items;
    };
    struct WAY { RADIAL_MENU::HAND HAND; const char *NAME; };
    for (const WAY &way : {WAY{RADIAL_MENU::HAND::RIGHT, "right"}, WAY{RADIAL_MENU::HAND::LEFT, "left"}, WAY{RADIAL_MENU::HAND::BOTH, "both"}})
    {
      bool clear = true;                       // nothing in the hand's part
      bool reachable = true;                   // every leaf chosen by going to it
      int leaves = 0;
      for (int count : {1, 2, 3, 5, 8, 12})
      {
        RADIAL_MENU menu;
        menu.HANDED = way.HAND;
        const std::vector<RADIAL_ITEM> items = list(count);
        // Every item, by its place in its list, with its own items under it.
        std::vector<std::vector<int>> paths;
        std::vector<int> ids;
        struct WALK
        {
          static void go(const std::vector<RADIAL_ITEM> &Items, std::vector<int> &Path, std::vector<std::vector<int>> &Paths, std::vector<int> &Ids)
          {
            for (size_t i = 0; i < Items.size(); i++)
            {
              Path.push_back((int)i);
              Paths.push_back(Path);
              Ids.push_back(Items[i].ITEMS.empty() ? Items[i].ID : 0);
              go(Items[i].ITEMS, Path, Paths, Ids);
              Path.pop_back();
            }
          }
        };
        std::vector<int> scratch;
        WALK::go(items, scratch, paths, ids);
        for (size_t n = 0; n < paths.size(); n++)
        {
          menu.open(items, press, low, high);
          menu.update(press, true);
          ImVec2 at = press;
          // To the item through the ones that lead to it (a ring opens while the one before is under the pointer).
          for (size_t depth = 1; depth <= paths[n].size(); depth++)
          {
            std::vector<int> step(paths[n].begin(), paths[n].begin() + (long)depth);
            at = menu.spot(step);
            const float dx = at.x - menu.middle().x, dy = at.y - menu.middle().y;
            const bool in_hand = way.HAND == RADIAL_MENU::HAND::RIGHT ? (dx > 1.0f && dy > 1.0f)
                                 : way.HAND == RADIAL_MENU::HAND::LEFT ? (dx < -1.0f && dy > 1.0f) : dy > 1.0f;
            clear = clear && in_hand == false;
            menu.update(at, true);
          }
          if (ids[n] != 0)
          {
            leaves++;
            reachable = reachable && menu.update(at, false) == ids[n];
          }
        }
      }
      check(clear, (std::string("menu: ") + way.NAME + " handed, nothing is put where the hand covers it (any number of items, any depth)").c_str());
      check(reachable && leaves > 20, (std::string("menu: ") + way.NAME + " handed, every item can still be chosen").c_str());

      // Let go in the hand's part: nothing chosen.
      RADIAL_MENU menu;
      menu.HANDED = way.HAND;
      menu.open(list(3), press, low, high);
      menu.update(press, true);
      const float across = way.HAND == RADIAL_MENU::HAND::LEFT ? -1.0f : 1.0f;
      menu.update(ImVec2(press.x + across * 90.0f, press.y + 90.0f), true);
      check(menu.path().empty() && menu.update(ImVec2(press.x + across * 90.0f, press.y + 90.0f), false) == 0, (std::string("menu: ") + way.NAME + " handed, let go where the hand is chooses nothing").c_str());
    }
    // Both hands: nothing below the press, so it can be as low as the area goes.
    RADIAL_MENU menu;
    menu.HANDED = RADIAL_MENU::HAND::BOTH;
    menu.open(list(3), ImVec2(600.0f, 895.0f), low, high);
    check(menu.middle().y > 890.0f, "menu: both handed, pressed at the bottom edge the ring stays where it was pressed");
    RADIAL_MENU right;
    right.HANDED = RADIAL_MENU::HAND::RIGHT;
    right.open(list(3), ImVec2(600.0f, 895.0f), low, high);
    check(right.middle().y < 800.0f, "menu: (and right handed still moves in from the edge)");
  }

  // A long press on the console puts it up: Copy and Paste.
  {
    SCREEN = TERMINAL_SCREEN();
    io.DisplaySize = ImVec2(900, 520);
    frames(5);
    auto cell = [&](int col, int row)
    {
      const ImVec2 pad = ImGui::GetStyle().WindowPadding;
      return ImVec2(pad.x * 2.0f + ((float)col + 0.5f) * term().CELL_REAL_W, pad.y * 2.0f + ((float)row + 0.5f) * term().CELL_REAL_H);
    };
    auto move = [&](ImVec2 at) { io.AddMousePosEvent(at.x, at.y); frames(1); };
    auto button = [&](bool down) { io.AddMouseButtonEvent(0, down); frames(1); };
    auto clipboard = [&]() { return std::string(ImGui::GetClipboardText() ? ImGui::GetClipboardText() : ""); };
    auto run = [&](const std::string &command) { type(command); press(ImGuiKey_Enter); frames(30); };
    auto has = [&](const char *text) { return screen_text().find(text) != std::string::npos; };
    const RADIAL_MENU &menu = SCREEN.radial_menu();
    bool was_open = false;
    // Press and hold at a place; then to an item (-1: nowhere) and let go.
    auto hold_and_choose = [&](ImVec2 at, int item)
    {
      frames(20);
      move(at);
      button(true);
      frames(35);
      was_open = menu.is_open();
      if (item >= 0) move(menu.spot({item}));
      button(false);
      frames(5);
    };

    run("clear; printf '\\n\\n\\n\\n\\n\\n\\n\\n'; echo menu_words here");
    frames(20);
    move(cell(0, 8));
    button(true);
    frames(20);
    move(cell(9, 8));
    button(false);
    frames(5);
    check(clipboard() == "menu_words", "menu: (something selected)");
    ImGui::SetClipboardText("other");
    hold_and_choose(cell(40, 14), 0);
    check(was_open && menu.is_open() == false && clipboard() == "menu_words", "menu: a long press, moved to Copy and let go, copies the selection");

    ImGui::SetClipboardText("echo menu_$((2+3))");
    hold_and_choose(cell(40, 14), 1);
    press(ImGuiKey_Enter);
    frames(20);
    check(has("menu_5"), "menu: and to Paste, pastes");

    SCREEN = TERMINAL_SCREEN();
    frames(5);
    ImGui::SetClipboardText("echo not_$((4+4))");
    hold_and_choose(cell(40, 14), -1);
    press(ImGuiKey_Enter);
    frames(20);
    check(was_open && menu.is_open() == false && has("not_8") == false, "menu: let go without moving does nothing");
    hold_and_choose(cell(40, 14), 0);
    check(clipboard() == "echo not_$((4+4))", "menu: with nothing selected, Copy is off");

    // Both hands: the console's own menu is in the upper half only.  No touch: a long press opens nothing.
    SCREEN = TERMINAL_SCREEN();
    frames(5);
    SCREEN.set_menu_hand(RADIAL_MENU::HAND::BOTH);
    move(cell(40, 14));
    button(true);
    frames(35);
    bool above = menu.is_open();
    for (const std::vector<int> &item : {std::vector<int>{0}, std::vector<int>{1}})
    {
      above = above && menu.spot(item).y <= menu.middle().y + 1.0f;
    }
    button(false);
    frames(5);
    check(above, "menu: the console's menu, both handed, is drawn in the upper half");
    SCREEN = TERMINAL_SCREEN();
    frames(5);
    SCREEN.set_long_press(false);
    hold_and_choose(cell(40, 14), -1);
    check(was_open == false, "menu: no touch, a long press opens no menu");
  }

  // The rings grow with their items, and a ring opened by letting go on its parent waits for taps.
  {
    RADIAL_MENU menu;
    const ImVec2 low(0.0f, 0.0f), high(1200.0f, 900.0f), press(600.0f, 450.0f);
    auto far = [](ImVec2 a, ImVec2 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); };
    auto many = [](int n)
    {
      std::vector<RADIAL_ITEM> list;
      for (int i = 0; i < n; i++) list.push_back({"I" + std::to_string(i), i + 1});
      return list;
    };
    menu.open(many(3), press, low, high);
    const float radius_3 = far(menu.spot({0}), menu.middle());
    menu.open(many(12), press, low, high);
    const float radius_12 = far(menu.spot({0}), menu.middle());
    check(radius_12 > radius_3 + 40.0f, "menu: the more items in a ring, the bigger the ring");
    check(far(menu.spot({0}), menu.spot({1})) >= menu.WIDTH * 0.95f, "menu: and each is still a finger wide");

    auto items = []()
    {
      std::vector<RADIAL_ITEM> list;
      list.push_back({"A", 1});
      list.push_back({"Sub", 2, true, {{"S1", 21}, {"S2", 22, true, {{"T1", 221}, {"T2", 222}}}, {"S3", 23, false}}});
      list.push_back({"B", 3});
      return list;
    };
    auto sticky_menu = [&]()
    {
      menu.open(items(), press, low, high);
      menu.update(press, true);
      menu.update(menu.spot({1}), true);
      return menu.update(menu.spot({1}), false);
    };
    auto tap = [&](ImVec2 at) { menu.update(at, true); return menu.update(at, false); };

    check(sticky_menu() == 0 && menu.is_open() && menu.sticky() && menu.path() == std::vector<int>{1},
          "menu: let go on one with items of its own: they stay up, for taps");
    check(tap(menu.spot({1, 0})) == 21 && menu.is_open() == false, "menu: a tap on one of them chooses it");
    sticky_menu();
    check(tap(menu.spot({1, 2})) == 0 && menu.is_open(), "menu: one that is off does nothing");
    sticky_menu();
    check(tap(menu.spot({2})) == 3 && menu.is_open() == false, "menu: a tap on an item of the first ring chooses that");
    sticky_menu();
    check(tap(menu.spot({1, 1})) == 0 && menu.path() == std::vector<int>{1, 1}, "menu: a tap on one with items opens them");
    check(tap(menu.spot({1, 1, 1})) == 222 && menu.is_open() == false, "menu: and so on, as deep as they go");
    sticky_menu();
    tap(menu.spot({1, 1}));
    check(tap(menu.middle()) == 0 && menu.path() == std::vector<int>{1} && menu.is_open(), "menu: a tap in the middle goes back a ring");
    tap(menu.middle());
    check(menu.path().empty() && menu.is_open() && menu.sticky(), "menu: and again, to the first ring");
    tap(menu.middle());
    check(menu.is_open() == false, "menu: and once more it is gone");
    sticky_menu();
    check(tap(ImVec2(menu.middle().x + 560.0f, menu.middle().y)) == 0 && menu.is_open() == false, "menu: a tap well outside it is gone");
    sticky_menu();
    check(menu.update(menu.middle(), false) == 0 && menu.is_open(), "menu: with no finger down nothing happens");
  }

  // What the menu holds (radial_config.h): what is typed for an item, and the file.
  {
    RADIAL_CONFIG config;
    check(config.ITEMS.size() == 2 && config.ITEMS[0].ACTION == "copy" && config.ITEMS[1].ACTION == "paste", "config: it starts with Copy and Paste");

    MENU_ENTRY go;
    go.NAME = "CD Source"; go.CD = true; go.CD_PATH = "/home/me/"; go.TEXT = "cd source/";
    MENU_ENTRY play;
    play.NAME = "VTPlay"; play.CD = true; play.CD_PATH = "/home/me/"; play.TEXT = "./source/vtplay/play/play";
    MENU_ENTRY programs;
    programs.NAME = "Programs"; programs.ENTER = false; programs.SUB = true;
    MENU_ENTRY weather;
    weather.NAME = "VTWeather \"quoted\" \\ and é"; weather.CD = true; weather.CD_PATH = "/home/me/";
    weather.TEXT = "./source/vtweather/build/vtweather"; weather.ENTER = false; weather.SUB = true;
    MENU_ENTRY color;
    color.NAME = "color";
    MENU_ENTRY plain;
    plain.NAME = "no-color"; plain.TEXT = "--no-color";
    weather.ITEMS = {color, plain};
    programs.ITEMS = {weather};
    config.ITEMS = {go, play, programs};

    using LINES = std::vector<std::string>;
    check(config.steps({0}) == LINES({"cd /home/me/\r", "cd source/\r"}), "config: a change of directory, then the text, each with its Enter");
    check(config.steps({1}) == LINES({"cd /home/me/\r", "./source/vtplay/play/play\r"}), "config: running a program");
    check(config.steps({2}).empty(), "config: a menu that only holds others types nothing");
    check(config.steps({2, 0, 0}) == LINES({"cd /home/me/\r", "./source/vtweather/build/vtweather\r"}),
          "config: an item under one without Enter ends the line its parent began");
    check(config.steps({2, 0, 1}) == LINES({"cd /home/me/\r", "./source/vtweather/build/vtweather --no-color\r"}),
          "config: or adds to it, with a space between");
    config.ITEMS[1].CD = false;
    config.ITEMS[1].ENTER = false;
    check(config.steps({1}) == LINES({"./source/vtplay/play/play"}), "config: without Enter the line is left for the user to finish");
    config.ITEMS[1].CD_PATH.clear();
    config.ITEMS[1].CD = true;
    config.ITEMS[1].TEXT = "a\nb\x01" "c";
    config.ITEMS[1].ENTER = true;
    check(config.steps({1}) == LINES({"abc\r"}), "config: control characters are not typed, an empty path is no change");
    config.ITEMS[1].TEXT = "./source/vtplay/play/play";

    // JSON, there and back
    const std::string json = config.to_json();
    RADIAL_CONFIG other;
    check(other.from_json(json) && other.to_json() == json, "config: the JSON reads back as it was written");
    check(other.ITEMS[2].ITEMS[0].NAME == weather.NAME && other.ITEMS[2].ITEMS[0].ITEMS[1].TEXT == "--no-color", "config: quotes, accents and sub items too");
    RADIAL_CONFIG broken;
    check(broken.from_json("{\"items\": [") == false && broken.ERROR.empty() == false && broken.ITEMS.size() == 2, "config: broken JSON is refused, and what there is stays");
    check(broken.from_json("{\"items\": 5}") == false, "config: so is JSON without a list of items");
    check(broken.from_json("{\"items\": [{\"type\": \"banana\"}, {\"type\": \"internal\", \"action\": \"copy\"}, 7]}") && broken.ITEMS.size() == 1,
          "config: an item that makes no sense is left out");
    std::string deep = "{\"items\": [";
    for (int i = 0; i < 6; i++) deep += "{\"type\": \"command\", \"name\": \"n\", \"sub\": true, \"items\": [";
    deep += "{\"type\": \"command\", \"name\": \"bottom\"}";
    for (int i = 0; i < 6; i++) deep += "]}";
    deep += "]}";
    int levels = 0;
    if (broken.from_json(deep)) for (const std::vector<MENU_ENTRY> *list = &broken.ITEMS; list->empty() == false; list = &(*list)[0].ITEMS) levels++;
    check(levels == RADIAL_CONFIG::MAX_DEPTH, "config: lists inside lists go no deeper than the menu has room for");

    // The file: made with its folder, read back, and a bad one put aside, not written over.
    char dir_template[] = "/tmp/imterm_menu_XXXXXX";
    const std::string dir = mkdtemp(dir_template);
    RADIAL_CONFIG saved;
    saved.set_file(dir + "/deeper/radial_menu.json");
    saved.ITEMS = config.ITEMS;
    check(saved.save() && access((dir + "/deeper/radial_menu.json").c_str(), R_OK) == 0 && access((dir + "/deeper/radial_menu.json.tmp").c_str(), F_OK) != 0,
          "config: saving makes the folder and the file, and leaves no temporary file");
    RADIAL_CONFIG loaded;
    loaded.set_file(dir + "/deeper/radial_menu.json");
    check(loaded.load() && loaded.to_json() == json, "config: and it is read back");
    RADIAL_CONFIG nothing;
    nothing.set_file(dir + "/not_there.json");
    check(nothing.load() && nothing.ITEMS.size() == 2, "config: no file yet is not a problem");
    FILE *bad = std::fopen((dir + "/deeper/radial_menu.json").c_str(), "wb");
    std::fputs("{ this is not json", bad);
    std::fclose(bad);
    RADIAL_CONFIG unreadable;
    unreadable.set_file(dir + "/deeper/radial_menu.json");
    check(unreadable.load() == false && unreadable.ERROR.find("radial_menu.json") != std::string::npos, "config: a file that cannot be read says so");
    check(unreadable.save() && access((dir + "/deeper/radial_menu.json.bad").c_str(), R_OK) == 0, "config: and is kept as .bad when something new is saved");
    std::string cleanup = "rm -rf " + dir;
    if (system(cleanup.c_str()) != 0) {}
  }

  // The menu on the console, made of what the user has: a command types, one with items opens them, and "+" makes more.
  {
    SCREEN = TERMINAL_SCREEN();
    io.DisplaySize = ImVec2(900, 520);
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;       // (as rasfled has it: the forms are tabbed through)
    frames(5);
    auto cell = [&](int col, int row)
    {
      const ImVec2 pad = ImGui::GetStyle().WindowPadding;
      return ImVec2(pad.x * 2.0f + ((float)col + 0.5f) * term().CELL_REAL_W, pad.y * 2.0f + ((float)row + 0.5f) * term().CELL_REAL_H);
    };
    auto move = [&](ImVec2 at) { io.AddMousePosEvent(at.x, at.y); frames(1); };
    auto button = [&](bool down) { io.AddMouseButtonEvent(0, down); frames(1); };
    auto has = [&](const char *text) { return screen_text().find(text) != std::string::npos; };
    auto run = [&](const std::string &command) { type(command); press(ImGuiKey_Enter); frames(30); };
    const RADIAL_MENU &menu = SCREEN.radial_menu();
    // Press and hold, then to the item at the end of this path and let go.
    auto hold_and_choose = [&](std::vector<int> path)
    {
      frames(20);
      move(cell(40, 14));
      button(true);
      frames(35);
      move(menu.spot(path));
      button(false);
      frames(5);
    };
    auto tap_item = [&](std::vector<int> path)
    {
      move(menu.spot(path));
      button(true);
      button(false);
      frames(10);
    };
    auto tap_at = [&](ImVec2 at) { move(at); button(true); button(false); frames(10); };

    char dir_template[] = "/tmp/imterm_menu_XXXXXX";
    const std::string dir = mkdtemp(dir_template);
    const std::string folder = dir + "/work_here";
    if (mkdir(folder.c_str(), 0755) != 0) {}
    SCREEN.set_menu_file(dir + "/radial_menu.json");

    MENU_ENTRY echo;
    echo.NAME = "Echo"; echo.TEXT = "echo cmd_$((6+1))";
    MENU_ENTRY where;
    where.NAME = "Where"; where.CD = true; where.CD_PATH = folder; where.TEXT = "echo in_$(basename $PWD)";
    MENU_ENTRY group;
    group.NAME = "Group"; group.ENTER = false; group.TEXT = "echo par_$((1+1))"; group.SUB = true;
    MENU_ENTRY plain_child;
    plain_child.NAME = "Plain";
    MENU_ENTRY more_child;
    more_child.NAME = "More"; more_child.TEXT = "kid_$((2+2))";
    group.ITEMS = {plain_child, more_child};
    MENU_ENTRY flag;
    flag.TYPE = MENU_ENTRY::TYPE_OF::INTERNAL; flag.ACTION = "flag";
    MENU_ENTRY missing;
    missing.TYPE = MENU_ENTRY::TYPE_OF::INTERNAL; missing.ACTION = "nothing_like_it";
    SCREEN.menu_config().ITEMS = {echo, where, group, flag, missing};
    bool flagged = false;
    SCREEN.add_action("flag", "Flag", [&]() { flagged = true; });

    run("clear");
    hold_and_choose({0});
    check(has("cmd_7") && menu.is_open() == false, "console menu: a command item types its text and Enter");
    hold_and_choose({1});
    check(has("in_work_here"), "console menu: with a change of directory first");
    hold_and_choose({2});
    check(menu.sticky() && has("par_2") == false, "console menu: one with items opens them, and types nothing yet");
    tap_item({2, 0});
    check(has("par_2") && menu.is_open() == false, "console menu: a tap on its first finishes what it began");
    hold_and_choose({2});
    tap_item({2, 1});
    check(has("par_2 kid_4"), "console menu: a tap on another adds its own text");
    hold_and_choose({3});
    check(flagged, "console menu: an internal item the program added does it");
    flagged = false;
    hold_and_choose({4});
    check(flagged == false && menu.is_open() == false, "console menu: one the program does not have does nothing");

    // "+": a new command, typed in the form.
    hold_and_choose({5});
    check(menu.sticky(), "console menu: the + is last, and opens its own ring");
    tap_item({5, 0});
    check(SCREEN.menu_editor().is_open() && menu.is_open() == false, "console menu: Command brings up the form");
    frames(3);
    type("Hello");
    press(ImGuiKey_Tab);
    press(ImGuiKey_Tab);
    type("echo hi_$((3+3))");
    frames(2);
    const std::string before = screen_text();
    tap_at(SCREEN.menu_editor().OK_MIDDLE);
    check(SCREEN.menu_editor().is_open() == false, "form: OK puts it away");
    check(SCREEN.menu_config().ITEMS.size() == 6 && SCREEN.menu_config().ITEMS.back().NAME == "Hello" &&
          SCREEN.menu_config().ITEMS.back().TEXT == "echo hi_$((3+3))" && SCREEN.menu_config().ITEMS.back().ENTER,
          "form: and the new item is at the end, as typed");
    check(screen_text() == before, "form: none of what was typed reached the shell");
    RADIAL_CONFIG reread;
    reread.set_file(dir + "/radial_menu.json");
    check(reread.load() && reread.ITEMS.size() == 6 && reread.ITEMS.back().NAME == "Hello", "form: it was saved to the file at once");
    hold_and_choose({5});
    check(has("hi_6"), "console menu: and it is in the menu, and works");

    // A command in a menu of its own: "+" there adds to that one.
    hold_and_choose({2});
    tap_item({2, 2});                                   // the + of the Group ring
    tap_item({2, 2, 0});
    check(SCREEN.menu_editor().is_open(), "console menu: the + of a ring that was opened adds to that one");
    frames(3);
    type("Third");
    tap_at(SCREEN.menu_editor().OK_MIDDLE);
    check(SCREEN.menu_config().ITEMS[2].ITEMS.size() == 3 && SCREEN.menu_config().ITEMS[2].ITEMS[2].NAME == "Third" && SCREEN.menu_config().ITEMS.size() == 6,
          "form: and the new one is in it, not in the first ring");

    // Cancel changes nothing; Esc is Cancel.
    hold_and_choose({6});
    tap_item({6, 0});
    frames(3);
    type("Never");
    tap_at(SCREEN.menu_editor().CANCEL_MIDDLE);
    check(SCREEN.menu_editor().is_open() == false && SCREEN.menu_config().ITEMS.size() == 6, "form: Cancel adds nothing");
    hold_and_choose({6});
    tap_item({6, 1});
    frames(3);
    check(SCREEN.menu_editor().is_open(), "console menu: Internal brings up a form for those");
    press(ImGuiKey_Escape);
    frames(3);
    check(SCREEN.menu_editor().is_open() == false && SCREEN.menu_config().ITEMS.size() == 6, "form: Esc is Cancel");

    // The list, and out of it again.
    hold_and_choose({6});
    tap_item({6, 2});
    frames(3);
    check(SCREEN.menu_editor().is_open(), "console menu: Edit brings up the list");
    tap_at(SCREEN.menu_editor().DONE_MIDDLE);
    check(SCREEN.menu_editor().is_open() == false, "list: Done puts it away");

    // A tap away from the menu while it waits puts it away; swipes are not swipes meanwhile.
    hold_and_choose({2});
    const size_t consoles = SD.TERMINAL_THREADS.size();
    move(cell(5, 5));
    io.AddMouseButtonEvent(0, true); frames(1, 10);
    io.AddMousePosEvent(cell(5, 5).x, cell(5, 5).y + 200.0f); frames(1, 10);
    io.AddMouseButtonEvent(0, false); frames(5);
    check(SD.TERMINAL_THREADS.size() == consoles && SCREEN.question_box().is_open() == false, "console menu: a flick while it waits is not a swipe");
    tap_at(cell(5, 5));
    check(menu.is_open() == false, "console menu: a tap away from it puts it away");

    std::string cleanup = "rm -rf " + dir;
    if (system(cleanup.c_str()) != 0) {}
    io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
  }

  // The mouse goes to a program that asks for it.  cat -v shows what it is sent.
  {
    SCREEN = TERMINAL_SCREEN();
    io.DisplaySize = ImVec2(900, 520);
    frames(5);
    auto menu_open = [&]() { return SCREEN.radial_menu().is_open(); };
    // The middle of a cell of the selected console.
    auto cell = [&](int col, int row)
    {
      const ImVec2 pad = ImGui::GetStyle().WindowPadding;
      return ImVec2(pad.x * 2.0f + ((float)col + 0.5f) * term().CELL_REAL_W, pad.y * 2.0f + ((float)row + 0.5f) * term().CELL_REAL_H);
    };
    auto move = [&](ImVec2 at) { io.AddMousePosEvent(at.x, at.y); frames(1); };
    auto button = [&](int which, bool down) { io.AddMouseButtonEvent(which, down); frames(1); };
    auto tap = [&](ImVec2 at, int which = 0) { move(at); button(which, true); button(which, false); frames(20); };
    auto program = [&](const char *modes)
    {
      term().send_command("\x03");                           // (end the one before)
      frames(10);
      type(std::string("clear; printf '") + modes + "'; cat -v");
      press(ImGuiKey_Enter);
      frames(30);
    };
    auto has = [&](const char *text) { return screen_text().find(text) != std::string::npos; };

    program("\\033[?1000h\\033[?1006h");
    tap(cell(10, 8));
    check(has("^[[<0;11;9M^[[<0;11;9m"), "mouse: a tap is a press and a release at that cell");
    check(menu_open() == false, "mouse: and no menu");
    tap(cell(3, 9), 1);
    check(has("^[[<2;4;10M^[[<2;4;10m"), "mouse: the right button");
    move(cell(5, 6));
    io.AddMouseWheelEvent(0.0f, 1.0f);
    frames(5);
    check(has("^[[<64;6;7M"), "mouse: the wheel goes to the program");

    program("\\033[?1000l\\033[?1002h\\033[?1006h");
    move(cell(10, 8));
    button(0, true);
    frames(20);                                               // (long enough not to be a swipe, not so long as a long press)
    move(cell(14, 8));
    move(cell(18, 8));
    button(0, false);
    frames(5);
    check(has("^[[<0;11;9M") && has("^[[<32;19;9M") && has("^[[<0;19;9m"), "mouse: a drag is press, movement, release");

    program("\\033[?1006h\\033[?1002h");
    move(cell(40, 8));
    button(0, true);
    io.AddMousePosEvent(cell(25, 8).x, cell(25, 8).y); frames(1, 10);
    io.AddMousePosEvent(cell(10, 8).x, cell(10, 8).y); frames(1, 10);
    button(0, false);
    frames(5);
    check(has("^[[<") == false, "mouse: a swipe is not passed to the program");
    move(cell(10, 8));
    button(0, true);
    frames(40);
    const bool opened = menu_open();
    button(0, false);
    frames(5);
    check(has("^[[<") == false && opened && menu_open() == false, "mouse: nor a long press, which brings up the menu");

    SCREEN = TERMINAL_SCREEN();
    frames(5);
    io.AddKeyEvent(ImGuiMod_Shift, true);
    frames(1);
    tap(cell(10, 8));
    io.AddKeyEvent(ImGuiMod_Shift, false);
    frames(3);
    check(has("^[[<") == false, "mouse: Shift keeps a tap from the program");

    SCREEN = TERMINAL_SCREEN();
    frames(5);
    program("\\033[?1006l\\033[?1002l\\033[?1000h");
    tap(cell(0, 8));
    check(has("^[[M !)^[[M#!)"), "mouse: the old form of report, for a program that does not ask for the new");

    program("\\033[?1000l");
    tap(cell(10, 8));
    check(has("^[[") == false, "mouse: with no program asking, a tap sends nothing");
    term().send_command("\x03");
    frames(10);
    SCREEN = TERMINAL_SCREEN();
    frames(5);
  }

  // Selecting, copying and pasting.
  {
    SCREEN = TERMINAL_SCREEN();
    io.DisplaySize = ImVec2(900, 520);
    frames(5);
    auto cell = [&](int col, int row)
    {
      const ImVec2 pad = ImGui::GetStyle().WindowPadding;
      return ImVec2(pad.x * 2.0f + ((float)col + 0.5f) * term().CELL_REAL_W, pad.y * 2.0f + ((float)row + 0.5f) * term().CELL_REAL_H);
    };
    auto move = [&](ImVec2 at) { io.AddMousePosEvent(at.x, at.y); frames(1); };
    auto button = [&](int which, bool down) { io.AddMouseButtonEvent(which, down); frames(1); };
    auto tap = [&](ImVec2 at, int which = 0) { move(at); button(which, true); button(which, false); frames(3); };
    auto drag = [&](ImVec2 from, ImVec2 to) { frames(20); move(from); button(0, true); frames(20); move(to); button(0, false); frames(3); };
    auto clipboard = [&]() { return std::string(ImGui::GetClipboardText() ? ImGui::GetClipboardText() : ""); };
    auto run = [&](const std::string &command) { type(command); press(ImGuiKey_Enter); frames(30); };
    auto has = [&](const char *text) { return screen_text().find(text) != std::string::npos; };
    auto key_with = [&](ImGuiKey modifier_a, ImGuiKey modifier_b, ImGuiKey key)
    {
      io.AddKeyEvent(modifier_a, true);
      if (modifier_b != ImGuiKey_None) io.AddKeyEvent(modifier_b, true);
      frames(1);
      press(key);
      io.AddKeyEvent(modifier_a, false);
      if (modifier_b != ImGuiKey_None) io.AddKeyEvent(modifier_b, false);
      frames(20);
    };

    run("clear; printf '\\n\\n\\n\\n\\n'; echo 'alpha beta/gamma.txt delta'; echo second");

    ImGui::SetClipboardText("");
    drag(cell(0, 5), cell(9, 5));
    check(clipboard() == "alpha beta", "select: a drag selects and copies");
    drag(cell(25, 5), cell(21, 5));
    check(clipboard() == "delta", "select: also from right to left");
    drag(cell(21, 5), cell(60, 6));
    check(clipboard() == "delta\nsecond", "select: over two lines, without the blanks after the text");

    frames(20);
    tap(cell(10, 5));
    tap(cell(10, 5));
    check(clipboard() == "beta/gamma.txt", "select: a double tap selects a word, a path whole");
    tap(cell(10, 5));
    check(clipboard() == "alpha beta/gamma.txt delta", "select: a third tap the line");

    ImGui::SetClipboardText("something else");
    key_with(ImGuiMod_Ctrl, ImGuiMod_Shift, ImGuiKey_C);
    check(clipboard() == "alpha beta/gamma.txt delta", "select: Ctrl+Shift+C copies it again");

    run("clear; printf '\\n\\n\\n\\n\\n'; printf 'w%.0s' $(seq 1 150); echo");
    frames(20);
    tap(cell(3, 6));
    tap(cell(3, 6));
    check(clipboard() == std::string(150, 'w'), "select: a word that ran on to the next row is one, with no line break");

    // Text written over a selection takes the mark off.
    run("clear; printf '\\n\\n\\n\\n\\n'; echo keep_me; (sleep 4; printf '\\033[6;1Hchanged') &");
    drag(cell(0, 5), cell(6, 5));
    check(clipboard() == "keep_me", "select: (selected before it is written over)");
    for (int i = 0; i < 400 && screen_text().find("changed") == std::string::npos; i++) frames(1);
    frames(5);
    ImGui::SetClipboardText("untouched");
    key_with(ImGuiMod_Ctrl, ImGuiMod_Shift, ImGuiKey_C);
    check(clipboard() == "untouched", "select: text written over it takes the selection off");

    // Dragging above the text goes back through the scrollback.
    run("clear; seq 1000 1200");
    frames(20);
    move(cell(3, 5));
    button(0, true);
    frames(20);
    move(ImVec2(cell(0, 0).x, 1.0f));
    frames(40);
    button(0, false);
    frames(5);
    {
      const std::string copied = clipboard();
      check(term().view_offset() > 5 && std::count(copied.begin(), copied.end(), '\n') > 10,
            "select: dragging above the text scrolls back and selects on");
    }

    // Pasting.
    ImGui::SetClipboardText("echo pasted_$((6*7))\n");
    key_with(ImGuiMod_Ctrl, ImGuiMod_Shift, ImGuiKey_V);
    frames(20);
    press(ImGuiKey_Enter);
    frames(20);
    check(has("pasted_42"), "paste: Ctrl+Shift+V");
    ImGui::SetClipboardText("echo again_$((6+1))\n");
    key_with(ImGuiMod_Shift, ImGuiKey_None, ImGuiKey_Insert);
    frames(20);
    press(ImGuiKey_Enter);
    frames(20);
    check(has("again_7"), "paste: Shift+Insert");
    ImGui::SetClipboardText("echo middle_$((1+1))\n");
    move(cell(10, 10));
    button(2, true);
    button(2, false);
    frames(30);
    press(ImGuiKey_Enter);
    frames(20);
    check(has("middle_2"), "paste: the middle button");

    run("clear; printf '\\033[?2004h'; cat -v");
    ImGui::SetClipboardText("one\x1B[201~two\x07");
    key_with(ImGuiMod_Ctrl, ImGuiMod_Shift, ImGuiKey_V);
    press(ImGuiKey_Enter);
    frames(20);
    check(has("^[[200~one[201~two^[[201~"), "paste: marked as a paste when asked for, with control characters left out");
    key_with(ImGuiMod_Ctrl, ImGuiMod_Shift, ImGuiKey_C);
    check(has("^C") == false, "paste: Ctrl+Shift+C is not sent to the program as Ctrl+C");
    term().send_command("\x03");
    frames(10);

    // The program has the mouse: Shift+drag still selects.
    run("clear; printf '\\n\\n\\n\\n\\n'; echo shifted; printf '\\033[?1000h\\033[?1006h'; cat -v");
    ImGui::SetClipboardText("");
    io.AddKeyEvent(ImGuiMod_Shift, true);
    drag(cell(0, 5), cell(6, 5));
    io.AddKeyEvent(ImGuiMod_Shift, false);
    frames(5);
    check(clipboard() == "shifted" && has("^[[<") == false, "select: Shift+drag selects while a program has the mouse");
    term().send_command("\x03");
    run("printf '\\033[?1000l\\033[?2004l'");

    // A copy the program asks for.
    run("printf '\\033]52;c;aGVsbG8gdGhlcmU=\\007'");
    check(clipboard() == "hello there", "copy: a program's copy (OSC 52) goes to the clipboard");
    SCREEN = TERMINAL_SCREEN();
    frames(5);
  }

  // Several consoles (nine at most).
  {
    io.DisplaySize = ImVec2(900, 520);
    frames(3);
    auto run = [&](const std::string &command) { type(command); press(ImGuiKey_Enter); frames(30); };

    run("clear; echo in_the_first_$((1))");
    check(SCREEN.new_console(SD), "a second console");
    frames(90, 30);
    check(SD.TERMINAL_THREADS.size() == 2 && SD.PANEL_CONTROL.PANELS.TERMINAL_SELECTED == 1, "is made and shown");
    run("echo in_the_second_$((2))");
    check(screen_text().find("in_the_second_2") != std::string::npos && screen_text().find("in_the_first_1") == std::string::npos,
          "typing goes to the second console, which has its own screen");

    SD.PANEL_CONTROL.PANELS.TERMINAL_SELECTED = 0;
    frames(60, 30);
    check(screen_text().find("in_the_first_1") != std::string::npos, "back on the first console");
    run("echo back_$((3))");
    check(screen_text().find("back_3") != std::string::npos, "and typing goes to it");

    SD.PANEL_CONTROL.PANELS.TERMINAL_SELECTED = 1;
    frames(60, 30);
    for (int i = (int)SD.TERMINAL_THREADS.size(); i < 9; i++) { SCREEN.new_console(SD); frames(60, 30); }
    check(SD.TERMINAL_THREADS.size() == 9, "nine consoles can be opened");
    check(SCREEN.new_console(SD) == false && SD.TERMINAL_THREADS.size() == 9, "and no tenth");

    // Alt and Left or Right slide to the console beside this one.
    {
      int &selected = SD.PANEL_CONTROL.PANELS.TERMINAL_SELECTED;
      auto alt = [&](ImGuiKey key)
      {
        io.AddKeyEvent(ImGuiMod_Alt, true);  io.AddKeyEvent(ImGuiKey_LeftAlt, true);  frames(1, 1);
        io.AddKeyEvent(key, true);           frames(1, 1);
        io.AddKeyEvent(key, false);          frames(1, 1);
        io.AddKeyEvent(ImGuiKey_LeftAlt, false); io.AddKeyEvent(ImGuiMod_Alt, false); frames(1, 1);
      };
      // How many console panels the last frame drew, and where the leftmost starts.
      float leftmost = 0.0f;
      auto panels = [&]()
      {
        int drawn = 0;
        leftmost = 1.0e9f;
        for (const ImGuiWindow *window : ImGui::GetCurrentContext()->Windows)
        {
          if (window->Active && std::strstr(window->Name, "/Console ") != nullptr)
          {
            leftmost = std::min(leftmost, window->Pos.x);
            drawn++;
          }
        }
        return drawn;
      };

      selected = 4;
      frames(80, 30);                                        // (arrive)
      check(panels() == 1, "only the console on the screen is drawn");
      {
        const ImU32 border = ImGui::ColorConvertFloat4ToU32(SD.PANEL_CONTROL.COLOR_SELECT.neo_color_BACKGROUND(RAS_BLUE).Value);
        check(drew_color(border), "and it has a border");
      }
      const float home = leftmost;
      alt(ImGuiKey_RightArrow);
      check(selected == 5, "Alt-Right selects the next console");
      frames(8, 30);
      const bool two = panels() == 2;
      const float part_way = home - leftmost;
      check(two && part_way > 50.0f && part_way < 800.0f, "part of the way there, both are drawn, side by side");
      frames(8, 30);
      panels();
      check(home - leftmost > part_way, "and the view moves along");
      frames(40, 30);
      check(panels() == 1 && std::fabs(leftmost - home) < 0.5f, "after about a second only the new one is left, in place");

      alt(ImGuiKey_LeftArrow);
      check(selected == 4, "Alt-Left selects the one before");
      frames(60, 30);
      selected = 8;
      frames(80, 30);
      alt(ImGuiKey_RightArrow);
      check(selected == 0, "Alt-Right from the last goes round to the first");
      frames(5, 30);
      check(panels() == 2, "sliding back along the row, still only two are drawn");
      type("clear; echo typed_while_$((1+1))_sliding");        // keys go to the console being slid to
      press(ImGuiKey_Enter);
      frames(90, 30);
      check(screen_text().find("typed_while_2_sliding") != std::string::npos, "keys typed during a slide go to the console slid to");

      // The consoles follow a swipe.
      auto swipe = [&](float dx, float dy)
      {
        io.AddMousePosEvent(450.0f, 300.0f);                 frames(1, 10);
        io.AddMouseButtonEvent(0, true);                     frames(1, 10);
        io.AddMousePosEvent(450.0f + dx, 300.0f + dy);       frames(1, 10);
        io.AddMouseButtonEvent(0, false);                    frames(60, 30);
      };
      swipe(200.0f, 0.0f);
      check(selected == 8, "a swipe right selects the one before, round from the first to the last");
      swipe(-200.0f, 0.0f);
      check(selected == 0, "a swipe left the one after");

      // Down makes a console, up closes one, each moving in two steps.
      auto &consoles = SD.TERMINAL_THREADS;
      swipe(0.0f, 200.0f);
      check(consoles.size() == 9 && selected == 0, "a swipe down with nine consoles does nothing");

      // Where the panel of this name is, from where a panel rests: false if there is none this frame.
      auto where = [&](const std::string &name, ImVec2 &at)
      {
        const ImVec2 pad = ImGui::GetStyle().WindowPadding;
        for (const ImGuiWindow *window : ImGui::GetCurrentContext()->Windows)
        {
          const std::string full = window->Name;
          if (window->Active && full.find("/" + name + "_") != std::string::npos)
          {
            at = ImVec2(window->Pos.x - pad.x, window->Pos.y - pad.y);
            return true;
          }
        }
        return false;
      };
      auto start_swipe = [&](float dy)
      {
        io.AddMousePosEvent(450.0f, 300.0f);                 frames(1, 10);
        io.AddMouseButtonEvent(0, true);                     frames(1, 10);
        io.AddMousePosEvent(450.0f, 300.0f + dy);            frames(1, 10);
        io.AddMouseButtonEvent(0, false);                    frames(1, 10);
      };
      auto runs_for = [&](int ms) { for (int t = 0; t < ms; t += 30) frames(1, 30); };
      ImVec2 at;

      TERMINAL *second = consoles[1].get();
      auto asked = [&]()
      {
        ImVec2 unused;
        for (const ImGuiWindow *window : ImGui::GetCurrentContext()->Windows)
        {
          if (window->Active && std::strstr(window->Name, "##ok_cancel") != nullptr) return true;
        }
        return false;
      };
      auto click_at = [&](ImVec2 place)
      {
        io.AddMousePosEvent(place.x, place.y);               frames(1, 10);
        io.AddMouseButtonEvent(0, true);                     frames(1, 10);
        io.AddMouseButtonEvent(0, false);                    frames(1, 10);
      };
      auto agree = [&]() { frames(3, 10); press(ImGuiKey_Enter); };

      // Swiping up asks; Cancel, Esc, and keys and gestures meanwhile.
      start_swipe(-200.0f);
      frames(5, 10);
      check(asked() && consoles.size() == 9, "a swipe up asks before it closes");
      type("typed_at_the_question");
      alt(ImGuiKey_RightArrow);
      start_swipe(200.0f);
      check(asked() && selected == 0 && consoles.size() == 9, "while asking, Alt and swipes do nothing");
      click_at(ImVec2(450.0f, 60.0f));                       // beside the box
      check(asked(), "nor does a click beside it");
      click_at(SCREEN.question_box().CANCEL_MIDDLE);
      frames(5);
      check(asked() == false && consoles.size() == 9, "Cancel leaves everything as it was");
      check(screen_text().find("typed_at_the_question") == std::string::npos, "and what was typed at it went nowhere");
      start_swipe(-200.0f);
      frames(3, 10);
      press(ImGuiKey_Escape);
      frames(5);
      check(asked() == false && consoles.size() == 9, "Esc is Cancel too");
      start_swipe(-200.0f);
      frames(5, 10);
      click_at(SCREEN.question_box().OK_MIDDLE);
      check(consoles.size() == 8 && selected == 0 && consoles[0].get() == second, "OK closes the one on the screen");
      runs_for(500);
      check(where("Console leaving", at) && at.y < -20.0f && std::fabs(at.x) < 20.0f && where("Console 0", at) == false,
            "first the closed one goes up and out, alone");
      runs_for(400);
      check(where("Console 0", at) && at.x > 20.0f && where("Console leaving", at) == false, "then the next comes in from the right");
      runs_for(900);
      check(where("Console 0", at) && std::fabs(at.x) < 20.0f && std::fabs(at.y) < 20.0f, "and comes to rest");
      start_swipe(200.0f);
      agree();
      check(consoles.size() == 9 && selected == 1 && consoles[0].get() == second, "a swipe down puts a new console after the one shown");
      runs_for(500);
      check(where("Console 0", at) && at.x < -20.0f && where("Console 1", at) == false, "first the old one is pushed off to the left");
      runs_for(400);
      check(where("Console 1", at) && at.y < -20.0f && std::fabs(at.x) < 20.0f && where("Console 0", at) == false,
            "then the new one comes down from the top");
      runs_for(900);
      check(where("Console 1", at) && std::fabs(at.y) < 20.0f, "and comes to rest");
      type("clear; echo new_one_$((4+5))");
      press(ImGuiKey_Enter);
      frames(30, 30);
      check(screen_text().find("new_one_9") != std::string::npos, "and the new shell works");

      swipe(0.0f, -200.0f);
      agree();
      runs_for(1800);
      check(consoles.size() == 8 && selected == 0 && consoles[0].get() == second, "closing a middle one shows the one to its left");

      // A console whose shell exits goes the same way.
      selected = 3;
      frames(90, 30);
      TERMINAL *left_of_it = consoles[2].get();
      consoles[3]->send_command("exit\n");
      for (int i = 0; i < 60 && !consoles[3]->SHELL_EXITED; i++) frames(1, 50);
      SCREEN.close_exited(SD);
      runs_for(500);
      check(consoles.size() == 7 && consoles[selected].get() == left_of_it && where("Console leaving", at) && at.y < -20.0f && asked() == false,
            "a console that exits on the screen goes up and out, without asking");
      runs_for(1300);

      // Choosing another one while it is moving ends it.
      start_swipe(200.0f);
      agree();
      runs_for(300);
      alt(ImGuiKey_RightArrow);
      runs_for(2000);
      check(consoles.size() == 8 && SCREEN.is_sliding() == false, "choosing another console during the movement ends it");
    }

    // The middle one of three closes: the tab goes, and the same console stays on the screen.
    while (SD.TERMINAL_THREADS.size() > 3) { SD.TERMINAL_THREADS.pop_back(); }
    SD.PANEL_CONTROL.PANELS.TERMINAL_SELECTED = 2;
    TERMINAL *third = SD.TERMINAL_THREADS[2].get();
    SD.TERMINAL_THREADS[1]->send_command("exit\n");
    for (int i = 0; i < 60 && !SD.TERMINAL_THREADS[1]->SHELL_EXITED; i++) frames(1, 50);
    SCREEN.close_exited(SD);
    frames(3);
    check(SD.TERMINAL_THREADS.size() == 2 && &term() == third, "a console that exits loses its tab; the one shown stays shown");
  }

  while (SD.TERMINAL_THREADS.size() > 1) { SD.TERMINAL_THREADS.pop_back(); SD.PANEL_CONTROL.PANELS.TERMINAL_SELECTED = 0; }
  frames(3);
  {
    io.AddMousePosEvent(450.0f, 400.0f);                 frames(1, 10);
    io.AddMouseButtonEvent(0, true);                     frames(1, 10);
    io.AddMousePosEvent(450.0f, 200.0f);                 frames(1, 10);
    io.AddMouseButtonEvent(0, false);                    frames(5);
    check(SD.TERMINAL_THREADS.size() == 1, "a swipe up does not close the only console");
  }
  io.AddKeyEvent(ImGuiMod_Ctrl, true);          // clear whatever is on the command line
  press(ImGuiKey_U);
  io.AddKeyEvent(ImGuiMod_Ctrl, false);
  frames(5);
  type("exit");
  press(ImGuiKey_Enter);
  for (int i = 0; i < 60 && !term().SHELL_EXITED; i++) frames(1, 50);
  check(term().SHELL_EXITED, "typing exit ends the shell");
  SCREEN.close_exited(SD);
  frames(3);
  check(SD.TERMINAL_THREADS.empty(), "the last console going leaves none (the program closes)");

  // A program that does not close then (rasfled) can still get one back.
  io.AddMousePosEvent(450.0f, 200.0f);                 frames(1, 10);
  io.AddMouseButtonEvent(0, true);                     frames(1, 10);
  io.AddMousePosEvent(450.0f, 400.0f);                 frames(1, 10);
  io.AddMouseButtonEvent(0, false);                    frames(5, 10);
  press(ImGuiKey_Enter);
  frames(30);
  check(SD.TERMINAL_THREADS.size() == 1, "with none left, a swipe down and OK makes one");


  // ---- The ImGui layer: an app in the console sends its draw list; the console draws it, and keeps its own counsel about anything wrong.
  {
    static int made = 0, put = 0, freed = 0;
    static uint64_t next_handle = 100;
    LAYER_TEXTURES fake;
    fake.CREATE = [](int, int) -> uint64_t { made++; return next_handle++; };
    fake.UPDATE = [](uint64_t, int, int, int, int, const uint8_t *) { put++; };
    fake.DESTROY = [](uint64_t) { freed++; };
    SCREEN.set_layer_textures(fake);

    const char *tmp = getenv("TMPDIR");
    const std::string file = std::string(tmp != nullptr && *tmp != '\0' ? tmp : "/tmp") + "/imterm_test/layer.bin";
    auto send = [&](const std::string &bytes)
    {
      FILE *out = fopen(file.c_str(), "wb");
      fwrite(bytes.data(), 1, bytes.size(), out);
      fclose(out);
      io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_U);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
      type("cat " + file);
      press(ImGuiKey_Enter);
      frames(12);
    };
    IMGUI_LAYER &layer = term().imgui_layer();

    const uint32_t red = IM_COL32(201, 17, 33, 255);
    const uint32_t backdrop = IM_COL32(3, 5, 7, 255);
    const uint8_t white[16] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255};
    auto good_frame = [&](uint32_t number)
    {
      imterm_wire::FRAME f;
      f.NUMBER = number; f.WIDTH = 400; f.HEIGHT = 300; f.CLEAR = backdrop;
      f.VERTICES = {{10, 10, 0.5f, 0.5f, red}, {110, 10, 0.5f, 0.5f, red}, {110, 60, 0.5f, 0.5f, red}, {10, 60, 0.5f, 0.5f, red}};
      f.INDICES = {0, 1, 2, 0, 2, 3};
      imterm_wire::COMMAND c;
      c.CLIP[0] = 0; c.CLIP[1] = 0; c.CLIP[2] = 400; c.CLIP[3] = 300;
      c.TEXTURE = 1; c.INDEX_FIRST = 0; c.INDEX_COUNT = 6; c.VERTEX_FIRST = 0; c.VERTEX_COUNT = 4;
      f.COMMANDS = {c};
      return f;
    };

    check(layer.active() == false, "layer: nothing showing at first");
    send(imterm_wire::encode_hello(1, imterm_wire::FLAG_CLAIMS_VERTICAL) + imterm_wire::encode_texture(1, 0, 2, 2, 0, 0, 2, 2, white) +
         imterm_wire::encode_frame(good_frame(1)));
    check(layer.active() && layer.frame() != nullptr && layer.frame()->NUMBER == 1, "layer: a good frame shows");
    check(layer.streaming(std::chrono::steady_clock::now()), "layer: a frame just came: the screen is to draw at its own rate");
    std::this_thread::sleep_for(std::chrono::milliseconds(450));
    check(layer.active() && layer.streaming(std::chrono::steady_clock::now()) == false, "layer: and when no frames come, it is not asked to (the screen may sleep)");
    check(layer.claims_vertical(), "layer: the hello's claim of vertical drags is heard");
    check(made == 1 && put == 1, "layer: its texture was made and filled where the graphics are");
    check(drew_color(red) && drew_color(backdrop), "layer: the frame is drawn (its rectangle and its backdrop)");

    // Frames that are wrong are dropped, and the app is not shown.
    send(imterm_wire::encode_bye());
    check(layer.active() == false && freed == 1, "layer: bye brings the text back and lets go of the texture");
    send(imterm_wire::encode_texture(1, 0, 2, 2, 0, 0, 2, 2, white));
    const uint64_t dropped_before = layer.FRAMES_DROPPED.load();
    {
      std::string bad;
      imterm_wire::FRAME f = good_frame(2);
      f.INDICES[2] = 4;                                      // an index past the vertices of its command
      bad += imterm_wire::encode_frame(f);
      f = good_frame(3); f.VERTICES[1].X = NAN;
      bad += imterm_wire::encode_frame(f);
      f = good_frame(4); f.COMMANDS[0].TEXTURE = 9;           // a texture it never made
      bad += imterm_wire::encode_frame(f);
      f = good_frame(5); f.COMMANDS[0].INDEX_COUNT = 5;       // not whole triangles
      bad += imterm_wire::encode_frame(f);
      f = good_frame(6); f.COMMANDS[0].VERTEX_COUNT = 70000;  // more vertices than there are
      bad += imterm_wire::encode_frame(f);
      f = good_frame(7); f.COMMANDS[0].CLIP[0] = 500;         // a clip rectangle turned inside out
      bad += imterm_wire::encode_frame(f);
      bad += "\x1bP2iAAAA\x1b\\";                            // too short to be a frame
      bad += "\x1bP2i!!!!\x1b\\";                            // not base64
      send(bad);
    }
    check(layer.active() == false, "layer: frames that are wrong show nothing");
    check(layer.FRAMES_DROPPED.load() > dropped_before, "layer: and are counted as dropped");
    send(imterm_wire::encode_frame(good_frame(8)));
    check(layer.active() && layer.frame()->NUMBER == 8, "layer: a good frame after them is shown");

    // Counts that are far too big are refused before anything is made of them.
    send(imterm_wire::encode_bye() + imterm_wire::encode_texture(1, 0, 2, 2, 0, 0, 2, 2, white));
    {
      std::vector<uint8_t> huge;
      imterm_wire::put_u32(huge, imterm_wire::FRAME_MAGIC);
      imterm_wire::put_u32(huge, 1); imterm_wire::put_u32(huge, 400); imterm_wire::put_u32(huge, 300);
      imterm_wire::put_u32(huge, 4000000000u); imterm_wire::put_u32(huge, 4000000000u); imterm_wire::put_u32(huge, 4000000000u);
      imterm_wire::put_u32(huge, 0); imterm_wire::put_u32(huge, 0);
      send(imterm_wire::wrap(imterm_wire::T_FRAME, huge));
    }
    check(layer.active() == false, "layer: counts of four thousand million are refused");

    // The user's way out, and what an app sends after it.
    send(imterm_wire::encode_frame(good_frame(9)));
    check(layer.active(), "layer: shown again");
    layer.leave();
    frames(3);
    check(layer.active() == false, "layer: Leave app lets go of it");
    send(imterm_wire::encode_frame(good_frame(10)));
    check(layer.active() == false, "layer: and what the app sends after is ignored");
    send(imterm_wire::encode_hello(1, 0) + imterm_wire::encode_texture(1, 0, 2, 2, 0, 0, 2, 2, white) + imterm_wire::encode_frame(good_frame(11)));
    check(layer.active() && layer.frame()->NUMBER == 11, "layer: until it says hello again");

    // A frame that packs: a great many rectangles go as a packed string, and are unpacked here.  What is wrong with a packed string is refused.
    {
      imterm_wire::FRAME f = good_frame(30);
      for (int i = 0; i < 300; i++)
      {
        const uint32_t first = (uint32_t)f.VERTICES.size();
        const float x = (float)(i % 20) * 18.0f;
        const float y = (float)(i / 20) * 14.0f;
        f.VERTICES.push_back({x, y, 0.5f, 0.5f, red});
        f.VERTICES.push_back({x + 12, y, 0.5f, 0.5f, red});
        f.VERTICES.push_back({x + 12, y + 10, 0.5f, 0.5f, red});
        f.VERTICES.push_back({x, y + 10, 0.5f, 0.5f, red});
        for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) f.INDICES.push_back(first + k);
      }
      f.COMMANDS[0].INDEX_COUNT = (uint32_t)f.INDICES.size();
      f.COMMANDS[0].VERTEX_COUNT = (uint32_t)f.VERTICES.size();
      const std::string packed = imterm_wire::encode_frame(f);
      check(packed.rfind("\x1bP6i", 0) == 0 && packed.size() < 20000, "packed: a frame of a thousand vertices (42 thousand bytes) goes as a packed string, and a small one");
      send(imterm_wire::encode_bye() + imterm_wire::encode_hello(1, 0) + imterm_wire::encode_texture(1, 0, 2, 2, 0, 0, 2, 2, white) + packed);
      check(layer.active() && layer.frame()->NUMBER == 30 && layer.frame()->VERTICES.size() == 1204, "packed: and it is unpacked here, every vertex");

      const uint64_t dropped = layer.FRAMES_DROPPED.load();
      std::vector<uint8_t> lie;                                 // says it unpacks to a million bytes, and does not
      imterm_wire::put_u32(lie, imterm_wire::T_FRAME);
      imterm_wire::put_u32(lie, 1000000);
      for (int i = 0; i < 40; i++) lie.push_back((uint8_t)(i * 7));
      std::vector<uint8_t> nested;                              // a packed string inside a packed string
      imterm_wire::put_u32(nested, imterm_wire::T_COMPRESSED);
      imterm_wire::put_u32(nested, 100);
      for (int i = 0; i < 20; i++) nested.push_back(1);
      std::vector<uint8_t> huge;                                // a size no frame has
      imterm_wire::put_u32(huge, imterm_wire::T_FRAME);
      imterm_wire::put_u32(huge, 4000000000u);
      for (int i = 0; i < 20; i++) huge.push_back(1);
      std::vector<uint8_t> short_one(5, 0);                     // too short to say anything
      send(imterm_wire::wrap(imterm_wire::T_COMPRESSED, lie) + imterm_wire::wrap(imterm_wire::T_COMPRESSED, nested) +
           imterm_wire::wrap(imterm_wire::T_COMPRESSED, huge) + imterm_wire::wrap(imterm_wire::T_COMPRESSED, short_one));
      check(layer.FRAMES_DROPPED.load() >= dropped + 4, "packed: a lie about the size, a packed one in a packed one, a size no frame has, one cut short: all refused");
      check(layer.active() && layer.frame()->NUMBER == 30, "packed: and the app that was showing goes on showing");
    }

    // The main thread does not wait for a big frame: while 160 thousand vertices (and a string of rubbish of 7 MiB) come in, no frame takes long.
    {
      imterm_wire::FRAME f = good_frame(40);
      for (int i = 0; i < 40000; i++)
      {
        const uint32_t first = (uint32_t)f.VERTICES.size();
        const float x = (float)(i % 100) * 4.0f, y = (float)(i / 100) * 0.7f;
        f.VERTICES.push_back({x, y, 0.5f, 0.5f, (uint32_t)(i * 2654435761u) | 0xFF000000u});
        f.VERTICES.push_back({x + 3, y, 0.5f, 0.5f, (uint32_t)(i * 40503u) | 0xFF000000u});
        f.VERTICES.push_back({x + 3, y + 3, 0.5f, 0.5f, (uint32_t)(i * 69069u) | 0xFF000000u});
        f.VERTICES.push_back({x, y + 3, 0.5f, 0.5f, red});
        for (uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) f.INDICES.push_back(first + k);
      }
      f.COMMANDS.clear();
      for (uint32_t first = 0; first < f.VERTICES.size(); first += 60000)   // (a command takes up to 65535 vertices)
      {
        imterm_wire::COMMAND c;
        c.CLIP[0] = 0; c.CLIP[1] = 0; c.CLIP[2] = 400; c.CLIP[3] = 300;
        c.TEXTURE = 1;
        c.VERTEX_FIRST = first;
        c.VERTEX_COUNT = std::min<uint32_t>(60000, (uint32_t)f.VERTICES.size() - first);
        c.INDEX_FIRST = first / 4 * 6;
        c.INDEX_COUNT = c.VERTEX_COUNT / 4 * 6;
        f.COMMANDS.push_back(c);
      }
      const std::string big = imterm_wire::encode_frame(f);
      std::string rubbish = "\x1bP2i";                       // base64 that decodes and is no frame, as long as a string may be
      rubbish.append((8u << 20) - 16, 'A');
      rubbish += "\x1b\\";

      FILE *out = fopen(file.c_str(), "wb");
      fwrite(big.data(), 1, big.size(), out);
      fwrite(rubbish.data(), 1, rubbish.size(), out);
      fwrite(big.data(), 1, big.size(), out);
      fclose(out);
      io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_U);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
      type("cat " + file);
      press(ImGuiKey_Enter);
      double longest = 0.0;
      for (int i = 0; i < 150; i++)
      {
        const auto began = std::chrono::steady_clock::now();
        frame();
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - began).count();
        longest = std::max(longest, ms);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
      std::printf("  (longest frame while %zu KiB of frames and 8 MiB of rubbish came in: %.1f ms)\n", (2 * big.size() + rubbish.size()) / 1024, longest);
      check(layer.frame() != nullptr && layer.frame()->NUMBER == 40 && layer.frame()->VERTICES.size() == 160004, "stream: the big frame was shown");
      check(longest < 150.0, "stream: no frame of the main thread took more than 150 ms while the big strings came in and were checked");
    }

    // An app that runs here and is gone.
    send(imterm_wire::encode_bye());
    io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_U);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
    type("sleep 2 & echo pid_is_$!");
    press(ImGuiKey_Enter);
    frames(15);
    {
      const std::string shown = screen_text();
      const size_t at = shown.rfind("pid_is_");
      const long pid = at == std::string::npos ? 0 : atol(shown.c_str() + at + 7);
      check(pid > 1, "layer: (a program to stand for the app was started)");
      send(imterm_wire::encode_hello((uint32_t)pid, imterm_wire::FLAG_LOCAL) + imterm_wire::encode_texture(1, 0, 2, 2, 0, 0, 2, 2, white) +
           imterm_wire::encode_frame(good_frame(12)));
      check(layer.active(), "layer: an app that runs here shows");
      for (int i = 0; i < 80 && layer.active(); i++) frames(1, 50);
      check(layer.active() == false, "layer: and when that program is gone, so is the app");
    }

    // An app that goes quiet.
    send(imterm_wire::encode_hello(1, 0) + imterm_wire::encode_texture(1, 0, 2, 2, 0, 0, 2, 2, white) + imterm_wire::encode_frame(good_frame(13)));
    check(layer.active(), "layer: shown");
    for (int i = 0; i < 40; i++) frames(1, 100);               // four seconds: heard of nothing, but not long enough
    check(layer.active(), "layer: quiet for four seconds is not gone");
    send(imterm_wire::encode_heartbeat());
    for (int i = 0; i < 40; i++) frames(1, 100);
    check(layer.active(), "layer: a heartbeat keeps it");
    for (int i = 0; i < 90 && layer.active(); i++) frames(1, 100);
    check(layer.active() == false, "layer: quiet for more than five seconds is gone");

    // The console itself still works.
    io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_U);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
    type("echo back_to_text_$((6*7))");
    press(ImGuiKey_Enter);
    frames(20);
    check(screen_text().find("back_to_text_42") != std::string::npos, "layer: the text is back once the app is gone");
    check(made > 0 && made == freed, "layer: every texture made was let go of");
    SCREEN.set_layer_textures(LAYER_TEXTURES());
  }


  // ---- The theme and ImGui's style: a style to a theme and back keeps every colour and number the theme holds.
  {
    ImGuiStyle from;
    from.Colors[ImGuiCol_Button] = ImVec4(0.2f, 0.4f, 0.6f, 0.8f);
    from.Colors[ImGuiCol_Text] = ImVec4(1.0f, 1.0f, 0.0f, 1.0f);
    from.FrameRounding = 9.0f;
    from.ScrollbarSize = 22.0f;
    from.ItemSpacing = ImVec2(3.0f, 7.0f);
    from.AntiAliasedLines = false;
    const imterm_theme::THEME theme = imterm_theme::from_style(from);
    check(theme.COLORS.size() == (size_t)imterm_theme::C_COUNT && theme.NUMBERS.size() == (size_t)imterm_theme::N_COUNT, "theme: a style gives every colour and number");
    ImGuiStyle to;
    imterm_theme::apply_style(theme, to);
    check(ImGui::ColorConvertFloat4ToU32(to.Colors[ImGuiCol_Button]) == ImGui::ColorConvertFloat4ToU32(from.Colors[ImGuiCol_Button]) &&
          ImGui::ColorConvertFloat4ToU32(to.Colors[ImGuiCol_Text]) == ImGui::ColorConvertFloat4ToU32(from.Colors[ImGuiCol_Text]) &&
          to.FrameRounding == 9.0f && to.ScrollbarSize == 22.0f && to.ItemSpacing.x == 3.0f && to.ItemSpacing.y == 7.0f && to.AntiAliasedLines == false,
          "theme: applied to another style, colours and numbers come out the same");
    int differ = 0;
    for (int slot = 0; slot < ImGuiCol_COUNT; slot++)
    {
      bool ours = false;
      for (int id = 0; id < imterm_theme::C_COUNT; id++) ours = ours || imterm_theme::imgui_slot(id) == slot;
      if (ours && ImGui::ColorConvertFloat4ToU32(to.Colors[slot]) != ImGui::ColorConvertFloat4ToU32(from.Colors[slot])) differ++;
    }
    check(differ == 0, "theme: every colour slot the theme holds came out the same");

    // The app's corpo colours are the host's own arithmetic: the same as corpo_color (the host's letters) for every colour and blend.
    {
      bool same = true;
      for (int blend_step = 0; blend_step <= 4 && same; blend_step++)
      {
        CORPO_PALETTE palette;
        palette.THEME = IM_COL32(200, 30, 60, 255);
        palette.WHITE = IM_COL32(250, 250, 240, 255);
        palette.BLEND = (float)blend_step / 4.0f;
        for (uint32_t r = 0; r < 256 && same; r += 15)
          for (uint32_t g = 0; g < 256 && same; g += 17)
            for (uint32_t b = 0; b < 256 && same; b += 51)
            {
              const uint32_t color = r | (g << 8) | (b << 16) | 0x80000000u;      // (half opaque: the opacity is kept)
              const uint32_t host = (corpo_color(color, palette) & 0x00FFFFFFu) | (color & 0xFF000000u);
              same = same && imterm_theme::corpo::map(color, palette.THEME, palette.WHITE, palette.BLEND) == host;
            }
      }
      check(same, "theme: an app's corpo colour is the same as the host's, for every colour and blend");
      imterm_theme::THEME corpo = imterm_theme::default_theme();
      corpo.CORPO_BLEND = 1.0f;
      corpo.CORPO_THEME = IM_COL32(200, 30, 60, 255);
      check(corpo.corpo_colour(IM_COL32(10, 200, 10, 255)) != IM_COL32(10, 200, 10, 255) && imterm_theme::default_theme().corpo_colour(IM_COL32(10, 200, 10, 255)) == IM_COL32(10, 200, 10, 255),
            "theme: corpo_colour changes a colour in corpo mode and leaves it alone otherwise");
    }

    imterm_theme::THEME wild = theme;
    wild.NUMBERS[imterm_theme::N_FRAME_ROUNDING] = 1.0e9f;
    wild.NUMBERS[imterm_theme::N_ALPHA] = -3.0f;
    wild.NUMBERS[imterm_theme::N_CURVE_TESSELLATION_TOL] = 0.0f;
    ImGuiStyle limited;
    imterm_theme::apply_style(wild, limited);
    check(limited.FrameRounding <= 512.0f && limited.Alpha >= 0.2f && limited.CurveTessellationTol > 0.0f, "theme: numbers are limited to what ImGui can live with");
  }

  // ---- An ImGui app really running in the console (tests/layer_probe.cpp, built with the library): drawn, and the pointer and keys reach it.
  if (getenv("LAYER_PROBE") != nullptr)
  {
    static int made = 0;
    static uint64_t next_handle = 500;
    LAYER_TEXTURES fake;
    fake.CREATE = [](int, int) -> uint64_t { made++; return next_handle++; };
    fake.UPDATE = [](uint64_t, int, int, int, int, const uint8_t *) {};
    fake.DESTROY = [](uint64_t) {};
    SCREEN.set_layer_textures(fake);

    // The look the program hands down: a distinctive style and table, so that what reaches the app can be told from its own.
    imterm_theme::THEME handed_down;
    handed_down.COLORS.assign(imterm_theme::C_COUNT, 0xFF112233u);
    handed_down.COLORS[imterm_theme::C_BUTTON] = 0xFF445566u;
    handed_down.NUMBERS.assign(imterm_theme::N_COUNT, 3.0f);
    handed_down.NUMBERS[imterm_theme::N_FRAME_ROUNDING] = 11.0f;
    handed_down.NUMBERS[imterm_theme::N_ALPHA] = 1.0f;
    handed_down.BASES = imterm_theme::BASE_COUNT;
    handed_down.ROLES_PER_BASE = imterm_theme::ROLE_COUNT;
    handed_down.ROLES = imterm_theme::default_roles();
    handed_down.ROLES[(size_t)imterm_theme::BASE_BLUE * imterm_theme::ROLE_COUNT + imterm_theme::ROLE_STANDARD] = 0xFFAABBCCu;
    SCREEN.set_theme(handed_down);

    const char *tmp = getenv("TMPDIR");
    const std::string log_file = std::string(tmp != nullptr && *tmp != '\0' ? tmp : "/tmp") + "/imterm_test/probe.log";
    auto log_text = [&]()
    {
      std::string all;
      if (FILE *in = fopen(log_file.c_str(), "r"))
      {
        char line[256];
        while (fgets(line, sizeof line, in) != nullptr) all += line;
        fclose(in);
      }
      return all;
    };
    auto count_of = [&](const std::string &what)
    {
      const std::string all = log_text();
      int n = 0;
      for (size_t at = all.find(what); at != std::string::npos; at = all.find(what, at + 1)) n++;
      return n;
    };
    IMGUI_LAYER &layer = term().imgui_layer();

    io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_U);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
    type(std::string(getenv("LAYER_PROBE")) + " " + log_file);
    press(ImGuiKey_Enter);
    for (int i = 0; i < 80 && layer.active() == false; i++) frames(1, 50);
    frames(10);
    check(layer.active(), "app: an ImGui app run in the console is shown");
    check(log_text().find("started") != std::string::npos, "app: it found it was inside imterm and started");
    check(log_text().find("size ") != std::string::npos && log_text().find("size 0x") == std::string::npos, "app: it was told how big its window is");
    check(made >= 2, "app: its font texture and its own picture were made on this side");

    // The theme: told before the first frame, set as the app's style, and its table there for the app's own drawing.
    check(log_text().find("theme 1 rounding=11.0 button=FF445566 standard=FFAABBCC hook=9.0") != std::string::npos,
          "theme: the app's style and its table of colours were set from the console's, before its first frame, and its own hook had the last word");
    {
      imterm_theme::THEME changed = handed_down;
      changed.NUMBERS[imterm_theme::N_FRAME_ROUNDING] = 5.0f;
      changed.COLORS[imterm_theme::C_BUTTON] = 0xFF778899u;
      changed.ROLES[(size_t)imterm_theme::BASE_BLUE * imterm_theme::ROLE_COUNT + imterm_theme::ROLE_STANDARD] = 0xFF010203u;
      SCREEN.set_theme(changed);
      frames(15, 30);
      check(log_text().find("theme 2 rounding=5.0 button=FF778899 standard=FF010203 hook=9.0") != std::string::npos,
            "theme: a change reaches the app that is running");
      const int told = count_of("theme ");
      SCREEN.set_theme(changed);                     // (the same again)
      frames(10, 30);
      check(count_of("theme ") == told, "theme: the same theme again is not sent");
    }

    // The window changing size: the app is told.
    {
      const int told = count_of("size ");
      io.DisplaySize = ImVec2(700, 420);
      frames(15, 30);
      check(count_of("size ") > told, "app: told again when the window changes size");
      io.DisplaySize = ImVec2(900, 520);
      frames(15, 30);
    }

    const ImVec2 origin = SCREEN.text_origin();
    auto point = [&](float x, float y) { io.AddMousePosEvent(origin.x + x, origin.y + y); frames(2, 20); };
    auto click = [&](float x, float y)
    {
      point(x, y);
      io.AddMouseButtonEvent(0, true);  frames(3, 20);
      io.AddMouseButtonEvent(0, false); frames(8, 20);
    };

    click(100, 55);                                  // the button
    check(count_of("button 1") == 1, "app: a click on its button reached it");
    click(500, 300);                                 // nowhere
    check((count_of("button 1") == 1 && count_of("button 2") == 0), "app: a click that is not on the button does not press it");

    // A press is held back until it is known what it is.  A tap reaches the app when the button comes up.
    {
      const int held_before = count_of("button held");
      point(100, 55);
      io.AddMouseButtonEvent(0, true);  frames(5, 20);
      check(count_of("button held") == held_before, "app: a finger still down is not yet told (it may be a swipe or a long press)");
      io.AddMouseButtonEvent(0, false); frames(10, 20);
      check(count_of("button held") == held_before + 1 && count_of("button 2") == 1, "app: and is a click when it lifts");

      // A slow drag is told once it has gone on too long to be a swipe, from where it began.
      point(100, 55);
      io.AddMouseButtonEvent(0, true);  frames(2, 20);
      point(130, 55);
      frames(14, 25);
      check(count_of("button held") == held_before + 2, "app: a slow drag that began on the button holds it, while still down");
      io.AddMouseButtonEvent(0, false); frames(10, 20);
      check(count_of("button 3") == 1, "app: and let go on it, presses it");
    }

    // A swipe or a long press is never told at all.
    const int held_so_far = count_of("button held");

    // A press that the console takes (a swipe) is not a click.
    point(100, 55);
    io.AddMouseButtonEvent(0, true);  frames(1, 10);
    io.AddMousePosEvent(origin.x + 260, origin.y + 55);  frames(1, 10);
    io.AddMouseButtonEvent(0, false); frames(10, 20);
    check(count_of("button held") == held_so_far && count_of("button 4") == 0, "app: a swipe that began on its button is not told to it at all");

    // A long press is the console's (its menu): held on the button and let go over it, the app must not take it for a click.
    point(100, 55);
    io.AddMouseButtonEvent(0, true);  frames(45, 20);
    io.AddMouseButtonEvent(0, false); frames(10, 20);
    {
      // (It never heard of the press.)
      check(count_of("button held") == held_so_far && count_of("button 4") == 0, "app: a long press on its button is not told to it at all");
    }
    click(700, 450);                                  // (closes the menu, if it is still open; and is nothing to the app)
    frames(10);

    click(100, 100);                                 // the text box
    type("hi");
    frames(10);
    check(log_text().find("text hi") != std::string::npos, "app: keys typed reached its text box");

    press(ImGuiKey_F5);
    frames(10);
    check(count_of("key F5") == 1, "app: a function key reached it");

    point(100, 55);
    io.AddMouseWheelEvent(0.0f, 1.0f);
    frames(10);
    check(log_text().find("wheel") != std::string::npos, "app: the wheel reached it");

    // Ctrl+C ends it, the text comes back.
    io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_C);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
    for (int i = 0; i < 60 && log_text().find("bye") == std::string::npos; i++) frames(1, 50);
    frames(15);
    check(log_text().find("bye") != std::string::npos, "app: Ctrl+C asked it to end, and it said bye");
    check(layer.active() == false, "app: and the text is back");

    // A swipe up or down is the console's (it asks before closing), whatever the app says about vertical drags.
    {
      SD.add_terminal();
      frames(20);
      SD.PANEL_CONTROL.PANELS.TERMINAL_SELECTED = 0;
      frames(5);
      IMGUI_LAYER &first = SD.TERMINAL_THREADS[0]->imgui_layer();
      auto asking = [&]()
      {
        for (const ImGuiWindow *window : ImGui::GetCurrentContext()->Windows)
        {
          if (window->Active && std::strstr(window->Name, "##ok_cancel") != nullptr) return true;
        }
        return false;
      };
      auto swipe_up = [&]()
      {
        io.AddMousePosEvent(450.0f, 300.0f);       frames(1, 10);
        io.AddMouseButtonEvent(0, true);           frames(1, 10);
        io.AddMousePosEvent(450.0f, 100.0f);       frames(1, 10);
        io.AddMouseButtonEvent(0, false);          frames(5, 10);
      };
      auto start_probe = [&](bool claims)
      {
        io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_U);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
        type(std::string(getenv("LAYER_PROBE")) + " " + log_file + (claims ? " claim" : ""));
        press(ImGuiKey_Enter);
        for (int i = 0; i < 80 && first.active() == false; i++) frames(1, 50);
        frames(10);
      };
      auto stop_probe = [&]()
      {
        io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_C);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
        for (int i = 0; i < 60 && first.active(); i++) frames(1, 50);
        frames(10);
      };

      start_probe(false);
      check(first.active() && first.claims_vertical() == false, "app: (an app that does not claim vertical drags)");
      swipe_up();
      check(asking(), "app: a swipe up on it is the console's: it asks before closing");
      press(ImGuiKey_Escape);
      frames(5);
      check(asking() == false, "app: (and Esc answers no)");
      stop_probe();

      start_probe(true);
      check(first.active() && first.claims_vertical(), "app: (an app that claims them)");
      swipe_up();
      check(asking(), "app: a swipe up on an app that claims vertical drags is the console's all the same");
      press(ImGuiKey_Escape);
      frames(5);
      stop_probe();

      while (SD.TERMINAL_THREADS.size() > 1) { SD.TERMINAL_THREADS.pop_back(); }
      SD.PANEL_CONTROL.PANELS.TERMINAL_SELECTED = 0;
      frames(5);
    }

    // An app that is not told by its environment that it is in imterm (as over ssh, or after sudo) asks the terminal, and is answered.
    {
      IMGUI_LAYER &here = term().imgui_layer();
      io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_U);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
      type("env -u IMTERM_IMGUI " + std::string(getenv("LAYER_PROBE")) + " " + log_file);
      press(ImGuiKey_Enter);
      for (int i = 0; i < 100 && here.active() == false; i++) frames(1, 50);
      frames(10);
      check(here.active() && log_text().find("started") != std::string::npos, "asked: an app with no word in its environment asked the terminal, and was answered");
      check(log_text().find("size ") != std::string::npos && log_text().find("size 0x") == std::string::npos, "asked: and knows how big its window is");
      click(100, 55);
      check(count_of("button 1") == 1, "asked: and the pointer reaches it as for any other");
      io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_C);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
      for (int i = 0; i < 60 && here.active(); i++) frames(1, 50);
      frames(10);
      check(here.active() == false, "asked: (and it ends as the others do)");
    }

    // Through a relay that stands in for ssh: bytes pass in small pieces, slowly, both ways, and the environment does not cross
    //  (a real ssh cannot be had here).  The frames must come through whole, the question is answered, and keys and the pointer go back.
    {
      IMGUI_LAYER &here = term().imgui_layer();
      io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_U);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
      std::remove(log_file.c_str());
      type("env -u IMTERM_IMGUI python3 " + std::string(getenv("RELAY")) + " 61 2 " + std::string(getenv("LAYER_PROBE")) + " " + log_file);
      press(ImGuiKey_Enter);
      for (int i = 0; i < 300 && here.active() == false; i++) frames(1, 50);
      frames(20);
      check(here.active(), "relay: an app behind a slow relay that cuts it into pieces is shown");
      click(100, 55);
      frames(20);
      check(count_of("button 1") == 1, "relay: and its button is pressed through it");
      click(100, 100);
      type("ssh");
      for (int i = 0; i < 40 && log_text().find("text ssh") == std::string::npos; i++) frames(1, 50);
      check(log_text().find("text ssh") != std::string::npos, "relay: and keys typed reach it");
      io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_C);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
      for (int i = 0; i < 100 && here.active(); i++) frames(1, 50);
      frames(20);
      check(here.active() == false, "relay: Ctrl+C ends it, and the text is back");
    }

    // Nothing is sent to an app that has gone: with no app reading, the tty would echo what is sent (a change of theme, of corpo mode,
    //  of the window's size) as letters at the prompt, and the shell would take it as typing.
    {
      imterm_theme::THEME later = handed_down;
      later.NUMBERS[imterm_theme::N_FRAME_ROUNDING] = 7.0f;
      SCREEN.set_theme(later);
      io.DisplaySize = ImVec2(760, 440);
      frames(20, 30);
      io.DisplaySize = ImVec2(900, 520);
      frames(20, 30);
      const std::string shown = screen_text();
      check(shown.find("It;") == std::string::npos && shown.find("Is;") == std::string::npos && shown.find("VEhF") == std::string::npos,
            "app: after it has gone, a change of theme or of window size is not sent (nothing is printed at the prompt)");
    }

    io.AddKeyEvent(ImGuiMod_Ctrl, true);  press(ImGuiKey_U);  io.AddKeyEvent(ImGuiMod_Ctrl, false);
    type("echo after_the_app_$((6*7))");
    press(ImGuiKey_Enter);
    frames(20);
    check(screen_text().find("after_the_app_42") != std::string::npos, "app: the shell has the terminal back, as it was (echo and all)");
    SCREEN.set_layer_textures(LAYER_TEXTURES());
  }

  // ---- Sixel pictures: a picture the shell prints takes the cells it covers, is drawn from a texture of its own, scrolls with the text, and goes
  //  with the screen.
  {
    static int made = 0, put = 0, freed = 0, made_w = 0, made_h = 0;
    static uint8_t first_pixel[4] = {0, 0, 0, 0};
    static uint64_t next_handle = 500;
    static uint64_t handle = 0;
    LAYER_TEXTURES fake;
    fake.CREATE = [](int w, int h) -> uint64_t { made++; made_w = w; made_h = h; handle = next_handle++; return handle; };
    fake.UPDATE = [](uint64_t, int x, int y, int, int, const uint8_t *pixels) { put++; if (x == 0 && y == 0) memcpy(first_pixel, pixels, 4); };
    fake.DESTROY = [](uint64_t) { freed++; };
    SCREEN.set_layer_textures(fake);
    io.DisplaySize = ImVec2(900, 520);
    frames(5);

    const char *tmp = getenv("TMPDIR");
    const std::string file = std::string(tmp != nullptr && *tmp != '\0' ? tmp : "/tmp") + "/imterm_test/sixel.txt";
    // A red picture 40 pixels wide and 7 bands (42 pixels) high, and a line of text after it.
    std::string picture = "\x1bPq#0;2;100;0;0";
    for (int band = 0; band < 7; band++) picture += std::string("#0!40~") + (band < 6 ? "-" : "");
    picture += "\x1b\\";
    {
      FILE *out = fopen(file.c_str(), "wb");
      fwrite(picture.data(), 1, picture.size(), out);
      fclose(out);
    }
    // Drawn with this texture handle?  (A picture is an image command of the draw list.)
    auto drew_handle = [&](uint64_t wanted)
    {
      ImDrawData *data = ImGui::GetDrawData();
      for (int list = 0; data != nullptr && list < data->CmdListsCount; list++)
      {
        for (const ImDrawCmd &cmd : data->CmdLists[list]->CmdBuffer)
        {
#if IMGUI_VERSION_NUM >= 19200
          const uint64_t id = cmd.TexRef._TexData == nullptr ? (uint64_t)(uintptr_t)cmd.TexRef._TexID : 0;      // (the font's texture has no id in a test)
#else
          const uint64_t id = (uint64_t)(uintptr_t)cmd.TextureId;
#endif
          if (id == wanted) return true;
        }
      }
      return false;
    };
    auto run = [&](const std::string &command) { type(command); press(ImGuiKey_Enter); frames(25); };

    run("clear; cat " + file + "; echo after_picture");
    int cell_w = 0, cell_h = 0;
    {
      std::lock_guard<std::mutex> lock(term().BUF_MUTEX);
      term().picture_cell(cell_w, cell_h);
    }
    check(cell_w > 4 && cell_h > 8, "sixel: programs are told the real size of a cell, so pictures can be made to fit");
    check(made == 1 && made_w == 40 && made_h == 42 && put >= 1, "sixel: a picture is made into a texture of its own size, once");
    check(first_pixel[0] == 255 && first_pixel[1] == 0 && first_pixel[2] == 0 && first_pixel[3] == 255, "sixel: with the picture's pixels (red)");
    check(drew_handle(handle), "sixel: and drawn on the screen");
    check(screen_text().find("after_picture") != std::string::npos, "sixel: the text goes on below the picture");

    // Scrolls with the text: lines of output push it up into the scrollback, and looking back finds it there.
    run("printf '\\n%.0s' $(seq 1 60)");
    check(drew_handle(handle) == false && freed == 1, "sixel: a picture scrolled out of the screen is not drawn, and its texture is let go of");
    term().scroll_view_to_top();
    frames(3);
    const bool back = drew_handle(handle);
    check(back && made == 2, "sixel: looking back at it in the scrollback shows it again (the texture made again)");
    term().scroll_view_to_live();
    frames(3);

    // A new picture, then the screen is reset: the picture goes from the screen, and its texture with it.
    run("clear; cat " + file);
    check(made == 3 && drew_handle(handle), "sixel: the next picture gets its own texture");
    const int freed_before = freed;
    run("printf '\\033c'");
    frames(5);
    check(freed > freed_before && drew_handle(handle) == false, "sixel: a reset takes the picture and its texture away");

    // Off: programs are told no cell size and nothing is drawn.
    term().set_sixel(false);
    run("clear; cat " + file);
    {
      std::lock_guard<std::mutex> lock(term().BUF_MUTEX);
      term().picture_cell(cell_w, cell_h);
    }
    check(cell_w == 0 && cell_h == 0 && made == 3, "sixel: switched off, a picture is dropped and no texture is made");
    term().set_sixel(true);
    run("clear; cat " + file);
    check(made == 4 && drew_handle(handle), "sixel: and on again");

    // A big picture takes a long time to decode (tens of milliseconds, half a second at the biggest).  The drawing thread must not have to wait
    //  for that: here the screen is asked for again and again while one decodes, and no wait may come near the decoding time.
    {
      std::string big = "\x1bPq#0;2;0;100;0#1;2;100;0;100";
      std::string band;
      for (int i = 0; i < 2048; i++) band += "#0~#1~";                                                         // (a colour for every pixel: slow to decode)
      for (int n = 0; n < 683; n++) big += band + (n < 682 ? "-" : "");                                       // 4096 wide, 4098 high
      big += "\x1b\\";
      FILE *out = fopen((file + ".big").c_str(), "wb");
      fwrite(big.data(), 1, big.size(), out);
      fclose(out);

      SCREEN.set_layer_textures(fake);
      type("clear; cat " + file + ".big; echo big_$((40+2))");
      io.AddKeyEvent(ImGuiKey_Enter, true);  frames(1, 0);
      io.AddKeyEvent(ImGuiKey_Enter, false);
      double longest = 0.0;
      const auto start = std::chrono::steady_clock::now();
      bool done = false;
      while (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < 6.0 && done == false)
      {
        const auto before = std::chrono::steady_clock::now();
        {
          const std::unique_lock<std::mutex> lock = term().lock_screen();
          longest = std::max(longest, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count());
        }
        done = text_of(term()).find("big_42") != std::string::npos;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
      }
      printf("  (the longest wait for the screen: %.1f ms, the whole picture took %.0f ms)\n", longest,
             std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
      check(done, "sixel: a picture of the biggest size is taken in");
      check(longest < 60.0, "sixel: and the drawing thread never waits for it to be decoded");
      frames(5);
      run("clear");
    }

    // No way to make a texture: the picture is not drawn, and that is all.
    SCREEN.set_layer_textures(LAYER_TEXTURES());
    run("clear; cat " + file + "; echo still_here_$((3+4))");
    check(screen_text().find("still_here_7") != std::string::npos, "sixel: without textures nothing is drawn and nothing breaks");
    run("clear");
  }

  // ---- The user's settings (settings.h): presets, limits, the file, and the button height in the theme.
  {
    using namespace imterm_settings;
    const SETTINGS t = touch();
    const SETTINGS m = mouse();
    check(t.TEXT == 18.0f && t.SCROLLBAR == 20.0f && t.SPACING == 1.0f && t.PRESET == "touch", "settings: the touch preset is the look imterm has always had");
    check(m.TEXT < t.TEXT && m.SCROLLBAR < t.SCROLLBAR && m.BUTTON < t.BUTTON && m.SPACING < t.SPACING && m.SCROLLBAR == 17.0f,
          "settings: the mouse preset is smaller, with the scrollbar Windows makes");
    check(t.button_height() == 41.0f && m.button_height() == 27.0f, "settings: a button's height in pixels is the text size times the factor");
    check(preset_of(t) == "touch" && preset_of(m) == "mouse", "settings: a preset's numbers are known again");
    SETTINGS odd = t;
    odd.TEXT = 20.0f;
    check(preset_of(odd) == "custom", "settings: other numbers are custom");

    // The JSON, both ways.
    SETTINGS back;
    check(from_json(to_json(odd), back) && back == odd, "settings: a file written is read back the same");
    SETTINGS custom;
    custom.PRESET = "custom";
    custom.TEXT = 22.0f;
    custom.SCROLLBAR = 12.0f;
    custom.BUTTON = 3.1f;
    custom.SPACING = 1.5f;
    check(from_json(to_json(custom), back) && back == custom, "settings: custom numbers are kept");

    SETTINGS read = t;
    check(from_json("{\n  \"version\": 1,\n  \"preset\": \"mouse\"\n}\n", read) && read == m, "settings: a file that only names the mouse preset gives the preset");
    check(from_json("{\"preset\": \"touch\", \"text\": 24}", read) && read.TEXT == 24.0f && read.SCROLLBAR == 20.0f && read.PRESET == "touch",
          "settings: a number overrides the preset, and the rest stays as it was");
    check(from_json("{\"text\": 9999, \"scrollbar\": -5, \"button\": 100, \"spacing\": 0.01}", read) &&
          read.TEXT == TEXT_MAX && read.SCROLLBAR == SCROLLBAR_MIN && read.BUTTON == BUTTON_MAX && read.SPACING == SPACING_MIN,
          "settings: every number is held to what is allowed");
    check(from_json("{\"text\": \"big\", \"scrollbar\": nan, \"button\": inf, \"zzz\": 4}", read) && read.TEXT == platform_default().TEXT &&
          read.SCROLLBAR == platform_default().SCROLLBAR && read.BUTTON == platform_default().BUTTON,
          "settings: words, nan, inf and unknown keys change nothing");
    check(from_json("{\"preset\": \"gaming\"}", read) && read.PRESET == "custom", "settings: a preset that is not known is custom");
    SETTINGS untouched = custom;
    check(from_json("this is not json", untouched) == false && untouched == custom, "settings: what is not a JSON object is refused, and nothing changes");
    check(from_json("", untouched) == false && from_json("[1,2]", untouched) == false && from_json("{\"text\": 3", untouched) == false,
          "settings: empty, a list and a cut-off file are refused");

    // The file.
    const char *tmp = getenv("TMPDIR");
    const std::string dir = std::string(tmp != nullptr && *tmp != '\0' ? tmp : "/tmp") + "/imterm_settings_test_" + std::to_string((long)getpid());
    const std::string file = dir + "/imterm/settings.json";
    SETTINGS loaded;
    check(load(file, loaded) == false && loaded == platform_default(), "settings: no file gives the platform's default");
    std::string why;
    check(save(file, custom, &why) && load(file, loaded) && loaded == custom, "settings: saved (the folder made) and loaded again");
    check(access((file + ".tmp").c_str(), F_OK) != 0, "settings: no temporary file is left behind");
    check(save(file, odd, &why) && load(file, loaded) && loaded == odd, "settings: saved over");
    {
      FILE *bad = fopen(file.c_str(), "wb");
      fputs("garbage", bad);
      fclose(bad);
    }
    check(load(file, loaded) == false && loaded == platform_default(), "settings: a file that is garbage gives the default");
    {
      FILE *big = fopen(file.c_str(), "wb");
      const std::string filler(70000, ' ');
      fputs(("{\"text\": 30}" + filler).c_str(), big);
      fclose(big);
    }
    check(load(file, loaded) == false, "settings: a file too big to be one of ours is not read");
    check(save(file + "/below_a_file/settings.json", custom, &why) == false && why.empty() == false, "settings: a place that cannot be written says so");
    check(save("", custom, &why) == false, "settings: nowhere to keep it says so");
    {
      std::string cleanup = "rm -rf '" + dir + "'";
      if (system(cleanup.c_str()) != 0)
      {
        printf("  (could not remove %s)\n", dir.c_str());
      }
    }

    // The button height in the theme.
    ImGuiStyle plain;
    imterm_theme::THEME theme = imterm_theme::from_style(plain);
    check(theme.button_height(33.0f) == 33.0f, "theme: a host that says nothing leaves the app its own button height");
    theme.NUMBERS[imterm_theme::N_BUTTON_HEIGHT] = 41.0f;
    check(theme.button_height(33.0f) == 41.0f, "theme: the host's button height is used");
    imterm_theme::THEME through;
    check(imterm_theme::decode_payload(imterm_theme::encode_payload(theme).data(), imterm_theme::encode_payload(theme).size(), through) &&
          through.button_height(33.0f) == 41.0f && through == theme, "theme: and it comes through the wire");
    theme.NUMBERS[imterm_theme::N_BUTTON_HEIGHT] = 1.0e9f;
    check(theme.button_height(33.0f) == 256.0f, "theme: a button is never more than 256 pixels, whoever asks");
    theme.NUMBERS[imterm_theme::N_BUTTON_HEIGHT] = 0.4f;
    check(theme.button_height(33.0f) == 33.0f, "theme: nor nothing at all");
    imterm_theme::THEME old_host = imterm_theme::from_style(plain);
    old_host.NUMBERS.resize((size_t)imterm_theme::N_BUTTON_HEIGHT);       // (a host from before: its list stops short of the new number)
    check(old_host.button_height(33.0f) == 33.0f, "theme: an older host's shorter list leaves the app its own height");
    ImGuiStyle target;
    const float scrollbar = target.ScrollbarSize;
    imterm_theme::THEME newer = imterm_theme::from_style(plain);
    newer.NUMBERS[imterm_theme::N_BUTTON_HEIGHT] = 50.0f;
    imterm_theme::apply_style(newer, target);
    check(target.ScrollbarSize == plain.ScrollbarSize && scrollbar == plain.ScrollbarSize, "theme: applying the longer list to a style is as before");
  }

  printf("%d checks, %d failed\n", CHECKS, FAILS);
  ImGui::DestroyContext();
  return FAILS == 0 ? 0 : 1;
}
