// ***************************************************************************************
//  imterm : terminal.h   (generation 3)
//
//  TERMINAL is one terminal: a shell on a pseudo-terminal, and the screen its output makes.
//  It keeps the public face of rasfled2's TERMINAL (create, send_command, get_mutex, get_line_text,
//  SHELL_EXITED, CELL_REAL_W/H, plot_cell_size, PLOT) so that the widget, and rasfled itself, can use it
//  the same way.  Inside, the old hand-written parser and screen are gone: the parser and the screen
//  are vtmux's (engine/src, in namespace vtmux), and this class only
//    - runs the shell and the reader thread,
//    - draws nothing (the widget reads the cells under BUF_MUTEX),
//    - keeps rasfled's ReGIS vector shapes (PLOT) in step with the text, through the emulator's listener.
// ***************************************************************************************

#ifndef TERMINAL_H
#define TERMINAL_H

#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <string>
#include <thread>
#include <functional>
#include <vector>

#include "platform.h"

#include "../engine/src/emulator.h"
#include "regis_plot.h"
#include "imgui_layer.h"

using namespace std;

// One cell of the screen as the widget draws it.  (The colors are the engine's: default, palette or RGB; cell_colors.h turns them into
//  what is shown.)
struct TERMINAL_CELL
{
  char32_t CH = U' ';
  vtmux::Color FG;
  vtmux::Color BG;
  uint16_t ATTRS = 0;                 // vtmux::ATTR_*  (bold, dim, italic, underline, blink, strike, wide, wide tail ...)
  bool REVERSE = false;               // The cell is shown in reverse: its own reverse, the whole screen reversed, or the block cursor on it.
  int CURSOR = 0;                     // A cursor that is not a block, on this cell: 2 underline, 3 bar.
};

// Append a code point as UTF-8.  (Anything that is not a code point is skipped.)
inline void terminal_append_utf8(std::string &Out, char32_t Code_Point)
{
  if (Code_Point <= 0x7F)
  {
    Out += (char)Code_Point;
  }
  else if (Code_Point <= 0x7FF)
  {
    Out += (char)(0xC0 | (Code_Point >> 6));
    Out += (char)(0x80 | (Code_Point & 0x3F));
  }
  else if (Code_Point <= 0xFFFF)
  {
    Out += (char)(0xE0 | (Code_Point >> 12));
    Out += (char)(0x80 | ((Code_Point >> 6) & 0x3F));
    Out += (char)(0x80 | (Code_Point & 0x3F));
  }
  else if (Code_Point <= 0x10FFFF)
  {
    Out += (char)(0xF0 | (Code_Point >> 18));
    Out += (char)(0x80 | ((Code_Point >> 12) & 0x3F));
    Out += (char)(0x80 | ((Code_Point >> 6) & 0x3F));
    Out += (char)(0x80 | (Code_Point & 0x3F));
  }
}

// A Sixel picture on the screen, as the widget (the drawing thread) keeps it: the texture made for it, and the pixels it was made from.
struct PICTURE_TEXTURE
{
  uint64_t HANDLE = 0;
  int W = 0;                          // the picture's size in pixels
  int H = 0;
  std::shared_ptr<const void> KEEP;   // (holds the pixels while the texture is being filled)
};

class TERMINAL : private vtmux::EmulatorListener
{
  private:

  std::atomic<pid_t> PID {-1};        // The shell.  -1: none, or it has been collected.  (Written by the reader thread too.)
  std::mutex ON_OUTPUT_MUTEX;
  std::function<void()> ON_OUTPUT;
  void tell_output();
  std::thread T;
  std::atomic<bool> STOPPING {false};
  std::atomic<int> SCREEN_WANTED {0};  // How many are waiting in lock_screen().  The reader thread lets them go first.

  vtmux::Emulator EMU;                // The screen.  Protected by BUF_MUTEX.
  IMGUI_LAYER LAYER;                  // What an ImGui app in the console sent.

  // The scrollback view: how many lines back from the live screen the widget is showing (0: the live screen).  Atomic so that typing
  //  (which snaps back to the live screen) needs no lock.  The reader thread keeps it on the same lines while the program prints.
  std::atomic<int> VIEW_OFFSET {0};
  uint64_t LAST_PUSHED = 0;           // EMU.scrollback_pushed() when the reader thread last looked.

  // The ReGIS "plane": the grid and the cell size a program was told about.  A program that asks once (vtweather, vtshow) and then
  //  lays its pictures out by what it was told goes on drawing in those units after the window changes size.  So the plane is the
  //  size the program believes in, drawn at the top left, one of its cells on one text cell; a window that is smaller shows part
  //  of it, and one that is bigger leaves the rest to the text.  Until some program asks, the plane is the grid (a drawing then
  //  fills the text area, as in rasfled).
  bool PLANE_TOLD = false;
  int PLANE_COLS = 0;
  int PLANE_ROWS = 0;
  int PLANE_CELL_W = 0;
  int PLANE_CELL_H = 0;
  void follow_plane();                // Call with BUF_MUTEX held.

  static inline std::atomic<bool> SIXEL_DEFAULT {true};
  bool SIXEL = SIXEL_DEFAULT.load();  // Sixel pictures are on (BUF_MUTEX).
  int TOLD_ROWS = 0;                  // What the shell was last told its size is.
  int TOLD_COLS = 0;

  std::vector<std::string> COMMAND;   // The program to run instead of the shell (empty: the shell).
  bool HOLD_ON_FAILURE = false;
  int EXIT_CODE = 0;                  // How it ended (set by os_collect): 0 is fine.
  void hold_open(const std::string &Why);   // Keep the console: show Why, and wait for a key.
  void start_shell();
  void reader_thread();
  void tell_size();                   // The shell's window size (os_set_size) and the ReGIS grid.  Call with BUF_MUTEX held.
  void write_all(const char *Data, size_t Size);

  // ---- The part that differs by system.  terminal_posix.inc (a pty: forkpty, poll) and terminal_win.inc (a Windows pseudo console).
  //  The rest of terminal.cpp is the same on both.
  enum class OS_WAIT { NOTHING, READABLE, STOP, FAILED };     // what os_wait found
  enum class OS_READ { DATA, AGAIN, END };                    // what os_read got
  void os_start(int Cols, int Rows, int Cell_W, int Cell_H);  // Run the shell.  Sets PID, or SHELL_EXITED if it could not.
  void os_set_size(int Cols, int Rows, int Cell_W, int Cell_H);   // Tell the shell its window is this size.
  void os_hang_up();                  // Destructor, first: wake the reader thread, and hang the shell up.
  void os_release();                  // Destructor, last (the reader thread has ended): collect the shell, close what is open.
  OS_WAIT os_wait(int Timeout_Ms);    // Reader thread: wait for output, or to be told to stop.
  OS_READ os_read(char *Buffer, size_t Size, size_t &Got);    // Reader thread: take what has come.
  bool os_shell_ended();              // Reader thread: has the shell ended?  (Only a look.)
  void os_collect();                  // Reader thread, at its end: the shell ended by itself; collect how.
  bool os_has_terminal() const;       // Is there a terminal to write to?
#ifdef _WIN32
  struct OS_DATA;                     // The pseudo console and its handles (terminal_win.inc).
  OS_DATA *OS = nullptr;
#else
  int MASTER_FD = -1;
  int WAKE_FD[2] = {-1, -1};          // The reader thread waits on this too, so it can be told to stop.
#endif

  // vtmux::EmulatorListener: what the ReGIS drawing needs to hear.  Called inside feed(), with BUF_MUTEX held.
  void regis(int Mode, std::string_view Data) override;
  void layer(int Type, std::string_view Data) override;           // an ImGui app's string: copied, and decoded later (see IMGUI_LAYER)
  void layer_query() override;                                     // an app asks if it is in imterm: the answer goes to it after this feed
  std::string LAYER_REPLY;                                         // (the answer, until the reader thread writes it.  BUF_MUTEX.)
  void cells_wiped(int Row, int From, int To) override;
  void screen_cleared() override;
  void screen_reset() override;
  void window_reported(int Cols, int Rows, int Cell_W, int Cell_H) override;
  void decoding_begins() override;                                 // a big picture is being decoded: the drawing thread may have the screen meanwhile
  void decoding_ends() override;

  public:

  // The size a new terminal starts with, and the smallest one a window may make.
  static constexpr int DEFAULT_ROWS = 26;
  static constexpr int DEFAULT_COLS = 87;

  std::mutex BUF_MUTEX;               // Protects the screen and PLOT while the reader thread and the widget both use them.

  REGIS_PLOT PLOT;                    // The ReGIS shapes drawn so far.  Protected by BUF_MUTEX.

  // An ImGui app running in this console (its own locks: not BUF_MUTEX).
  IMGUI_LAYER &imgui_layer() { return LAYER; }

  // The textures of the Sixel pictures, by the engine's number for the picture.  The drawing thread's alone (TERMINAL_SCREEN makes and
  //  frees them, with BUF_MUTEX held).
  std::unordered_map<uint32_t, PICTURE_TEXTURE> PICTURE_TEXTURES;

  std::atomic<bool> SHELL_EXITED {false};
  std::atomic<bool> HELD {false};     // The program ended with an error and the console is being kept: a key closes it.

  // The size of one text cell on the screen in pixels.  The widget sets it each time it draws
  //  (under BUF_MUTEX).  0 until it has.
  float CELL_REAL_W = 0.0f;
  float CELL_REAL_H = 0.0f;

  TERMINAL();
  ~TERMINAL();

  TERMINAL(const TERMINAL&) = delete;
  TERMINAL& operator=(const TERMINAL&) = delete;

  // Before create(): run this program (and its arguments) instead of the shell.  Hold: if it ends with an error, keep the console, with
  //  what it said and a note, until a key is pressed (send_command), then it is closed.  Empty: the shell.
  void set_command(std::vector<std::string> Command, bool Hold);
  void create();                                      // Start the shell and the reader thread.

  // Called by the reader thread when the screen may have changed (output came, or the shell ended), without BUF_MUTEX held.  A program
  //  that sleeps while nothing happens uses it to wake up.  nullptr: nobody is told.  (Setting it waits for a call in progress.)
  void set_on_output(std::function<void()> Callback);
  void send_command(const std::string& Characters);   // Keys typed, to the shell.
  // An event for an ImGui app (mouse, size: see imterm_remote): a single write that is never waited for.  False if it did not go.
  bool send_event(const std::string& Data);
  // Pasted text, to the shell: line ends become Enter, control characters are left out, and it is marked as a paste if the program
  //  asked for that (mode 2004).  Do not hold BUF_MUTEX.
  void paste(const std::string& Text);
  std::mutex& get_mutex();

  // BUF_MUTEX, for anyone but the reader thread (the thread that draws).  Use this, not the mutex itself: a std::mutex does not take
  //  turns, so the reader thread, feeding a flood of output, would take it back as soon as it let it go, and a frame could wait
  //  hundreds of milliseconds.  This tells the reader to wait.
  std::unique_lock<std::mutex> lock_screen();

  // The size of the grid.  Call with BUF_MUTEX held, or from the widget between frames.
  int rows();
  int cols();

  // The widget's window changed: make the grid this size.  Takes BUF_MUTEX itself.
  void resize(int Rows, int Cols);

  // The size of one cell of the ReGIS screen programs are told about (see rasfled2: cols x rows of them make a screen of no more
  //  than 800 x 480 pixels, in the shape of the real cells).  Call with BUF_MUTEX held.
  void plot_cell_size(int &Cell_W, int &Cell_H);

  // The widget has measured the cells: programs are told the cell and window sizes from now on.  Takes BUF_MUTEX itself.
  void set_cell_real_size(float Width, float Height);

  // Sixel pictures.  On, programs are told the terminal draws them (and the real size of a cell in pixels, which they need to make a picture
  //  fit); a picture then takes the cells it covers, scrolls with the text, and a letter written over it wipes its cell.  On by default.
  //  Takes BUF_MUTEX itself.
  void set_sixel(bool On);
  static void set_sixel_default(bool On) { SIXEL_DEFAULT = On; }      // for the consoles made from now on
  // The pixels one cell of a picture covers (what programs were told), 0 if pictures are off.  Call with BUF_MUTEX held.
  void picture_cell(int &Cell_W, int &Cell_H);
  // One row of the view (as get_row) as the pieces of pictures its cells hold: one for every column, or empty if the row has none.
  //  Call with BUF_MUTEX held.
  void get_row_pictures(int Row, std::vector<vtmux::Tile> &Tiles);
  // A picture's pixels (RGBA, W x H) for a texture.  False if there is no such picture (any more).  Call with BUF_MUTEX held.
  bool picture(uint32_t Id, PICTURE_TEXTURE &Out, const uint8_t *&Pixels);

  // The plane ReGIS is drawn on.  Call with BUF_MUTEX held.
  void plane(int &Cols, int &Rows, int &Cell_W, int &Cell_H);

  // --- The scrollback view ---

  // Move the view back (positive) or forward (negative) by that many lines, within the scrollback.  The alternate screen (vim, less)
  //  has no scrollback to look at.  Takes BUF_MUTEX itself.
  void scroll_view(int Lines);
  void scroll_view_to_top();          // The oldest line.
  void scroll_view_to_live();         // Back to the live screen.  (send_command does this too: typing shows you the screen.)
  int view_offset() const { return VIEW_OFFSET.load(); }
  int scrollback_lines();             // How many lines there are to look back at.  Call with BUF_MUTEX held.

  // --- What the widget reads (call with BUF_MUTEX held) ---

  // Lines by a number that stays with them as they scroll up into the scrollback (for selecting text).  view_first_line is the number
  //  of the top row of the view.  read_line: one character for each column (0 for the second column of a wide one), and whether the
  //  line ran on into the next.  False if there is no such line (any more).
  uint64_t view_first_line();
  bool read_line(uint64_t Line, std::u32string &Chars, bool &Wrapped);

  // A copy the program asked for (OSC 52), decoded.  False if there is none.
  bool take_clipboard(std::string &Text);

  bool application_cursor_keys();
  int mouse_tracking();                               // 0: the program wants no mouse.  9, 1000: clicks; 1002: and drags; 1003: all movement
  bool mouse_sgr();                                   // reports in the extended form (mode 1006)
  bool cursor_visible();
  int cursor_row();
  int cursor_col();

  // One row of the view (the live screen, or the scrollback while looking back) as cells: every cell with its colors and attributes.
  //  Cursor_On is the blink phase of the cursor.  Call with BUF_MUTEX held.
  void get_row(int Row, bool Cursor_On, std::vector<TERMINAL_CELL> &Cells);

  // One row of the screen as three strings of one UTF-8 character per column, the layers the widget draws:
  //  Line: the text; Line_Reverse: the text of the cells shown in reverse (black, over the map); Line_Reverse_Map: a block
  //  where the cell is reverse or has a background, so the text over it can be read.
  void get_line_text(int Row, bool Cursor_On, std::string &Line, std::string &Line_Reverse, std::string &Line_Reverse_Map);
};

#endif
