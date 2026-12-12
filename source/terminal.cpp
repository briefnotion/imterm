// ***************************************************************************************
//  imterm : terminal.cpp   (generation 3)   See terminal.h.
// ***************************************************************************************

#include "terminal.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>

#include <fcntl.h>
#include <poll.h>
#include <pty.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

// ---------------------------------------------------------------------------------------
// Helpers

static void set_cloexec(int Fd)
{
  const int flags = fcntl(Fd, F_GETFD);
  if (flags >= 0)
  {
    fcntl(Fd, F_SETFD, flags | FD_CLOEXEC);
  }
}

// In the child: close every descriptor above 2.  Whatever the launcher left open is nothing the shell should hold on to.
static void close_inherited_descriptors()
{
#ifdef SYS_close_range
  if (syscall(SYS_close_range, 3u, ~0u, 0u) == 0)
  {
    return;
  }
#endif
  long limit = sysconf(_SC_OPEN_MAX);
  if (limit < 0 || limit > 65536)
  {
    limit = 65536;
  }
  for (int fd = 3; fd < limit; fd++)
  {
    ::close(fd);
  }
}

// ---------------------------------------------------------------------------------------

TERMINAL::TERMINAL() : EMU(DEFAULT_ROWS, DEFAULT_COLS)
{
  PLOT.set_grid(DEFAULT_ROWS, DEFAULT_COLS);
}

TERMINAL::~TERMINAL()
{
  STOPPING = true;

  // Wake the reader thread, then hang the shell up.
  if (WAKE_FD[1] >= 0)
  {
    const char wake = 1;
    if (::write(WAKE_FD[1], &wake, 1) < 0) {}
  }
  // (One read for the test and the use: the reader thread sets PID to -1 when it collects the shell, and kill(-1) would signal every
  //  process the user owns.)
  const pid_t hang_up = PID.load();
  if (hang_up > 0)
  {
    kill(hang_up, SIGHUP);
  }

  if (T.joinable())
  {
    T.join();
  }

  const pid_t child = PID.load();             // (The reader thread has ended: nothing changes it now.)
  if (child > 0)
  {
    int status = 0;
    bool gone = false;
    for (int i = 0; i < 40 && gone == false; i++)       // Up to 200 ms to leave on its own.
    {
      const pid_t r = ::waitpid(child, &status, WNOHANG);
      gone = (r == child || (r < 0 && errno != EINTR));
      if (gone == false)
      {
        ::usleep(5000);
      }
    }
    if (gone == false)
    {
      kill(child, SIGKILL);
      ::waitpid(child, &status, 0);
    }
  }

  if (MASTER_FD >= 0)
  {
    ::close(MASTER_FD);
  }
  if (WAKE_FD[0] >= 0)
  {
    ::close(WAKE_FD[0]);
  }
  if (WAKE_FD[1] >= 0)
  {
    ::close(WAKE_FD[1]);
  }
}

std::mutex& TERMINAL::get_mutex()
{
  return BUF_MUTEX;
}

std::unique_lock<std::mutex> TERMINAL::lock_screen()
{
  SCREEN_WANTED++;
  std::unique_lock<std::mutex> lock(BUF_MUTEX);
  SCREEN_WANTED--;
  return lock;
}

// ---------------------------------------------------------------------------------------
// Size

int TERMINAL::rows()
{
  return EMU.rows();
}

int TERMINAL::cols()
{
  return EMU.cols();
}

void TERMINAL::plot_cell_size(int &Cell_W, int &Cell_H)
{
  const int term_rows = std::max(1, EMU.rows());
  const int term_cols = std::max(1, EMU.cols());

  // The real cell, or a guess until the screen has drawn the console once.
  const double real_w = CELL_REAL_W > 1.0f ? (double)CELL_REAL_W : 10.0;
  const double real_h = CELL_REAL_H > 1.0f ? (double)CELL_REAL_H : 18.0;

  // A ReGIS screen is 800 x 480 pixels unless a program says otherwise.  Programs are
  //  told a screen of whole cells, no bigger than that, with the shape of the real cells.
  const double scale = std::min(1.0, std::min(800.0 / (term_cols * real_w), 480.0 / (term_rows * real_h)));
  Cell_H = std::max(1, (int)std::floor(real_h * scale));
  Cell_W = std::max(1, (int)std::lround((double)Cell_H * real_w / real_h));
  Cell_W = std::min(Cell_W, std::max(1, 800 / term_cols));
  Cell_H = std::min(Cell_H, std::max(1, 480 / term_rows));
}

void TERMINAL::tell_size()
{
  int cell_w = 0;
  int cell_h = 0;
  plot_cell_size(cell_w, cell_h);

  // What programs are told about the cells and the window (CSI 14, 16, 18 t, and DA1 naming ReGIS).
  EMU.set_graphics(cell_w, cell_h, false);

  // Until a program asks what the window is, the ReGIS plane is the grid.
  if (PLANE_TOLD == false)
  {
    PLANE_COLS = EMU.cols();
    PLANE_ROWS = EMU.rows();
    PLANE_CELL_W = cell_w;
    PLANE_CELL_H = cell_h;
  }
  follow_plane();

  TOLD_ROWS = EMU.rows();
  TOLD_COLS = EMU.cols();

  if (MASTER_FD >= 0)
  {
    struct winsize ws;
    std::memset(&ws, 0, sizeof(ws));
    ws.ws_row = (unsigned short)EMU.rows();
    ws.ws_col = (unsigned short)EMU.cols();
    ws.ws_xpixel = (unsigned short)std::min(65535, EMU.cols() * cell_w);
    ws.ws_ypixel = (unsigned short)std::min(65535, EMU.rows() * cell_h);
    ioctl(MASTER_FD, TIOCSWINSZ, &ws);      // The shell gets SIGWINCH.
  }
}

void TERMINAL::follow_plane()
{
  // The ReGIS shapes are kept by the cell of the plane they pass through (to take them away when a letter lands on the cell).
  PLOT.set_grid(PLANE_ROWS, PLANE_COLS);
}

void TERMINAL::plane(int &Cols, int &Rows, int &Cell_W, int &Cell_H)
{
  Cols = PLANE_COLS;
  Rows = PLANE_ROWS;
  Cell_W = PLANE_CELL_W;
  Cell_H = PLANE_CELL_H;
}

void TERMINAL::resize(int Rows, int Cols)
{
  Rows = std::max(2, std::min(Rows, 500));
  Cols = std::max(10, std::min(Cols, 1000));

  const std::unique_lock<std::mutex> lock = lock_screen();

  if (Rows != EMU.rows() || Cols != EMU.cols())
  {
    EMU.resize(Rows, Cols);
    tell_size();
    VIEW_OFFSET = std::min(VIEW_OFFSET.load(), (int)EMU.scrollback_size());
  }
}

void TERMINAL::set_cell_real_size(float Width, float Height)
{
  const std::unique_lock<std::mutex> lock = lock_screen();

  if (Width != CELL_REAL_W || Height != CELL_REAL_H)
  {
    CELL_REAL_W = Width;
    CELL_REAL_H = Height;
    tell_size();
  }
}

// ---------------------------------------------------------------------------------------
// The shell

void TERMINAL::start_shell()
{
  int cell_w = 0;
  int cell_h = 0;
  plot_cell_size(cell_w, cell_h);

  struct winsize ws;
  std::memset(&ws, 0, sizeof(ws));
  ws.ws_row = (unsigned short)EMU.rows();
  ws.ws_col = (unsigned short)EMU.cols();
  ws.ws_xpixel = (unsigned short)(EMU.cols() * cell_w);
  ws.ws_ypixel = (unsigned short)(EMU.rows() * cell_h);

  if (pipe(WAKE_FD) != 0)
  {
    std::cerr << "imterm: pipe failed: " << std::strerror(errno) << std::endl;
    SHELL_EXITED = true;
    return;
  }
  set_cloexec(WAKE_FD[0]);
  set_cloexec(WAKE_FD[1]);

  // The shell's environment is made here, before the fork: between fork() and exec() a child of a program with several threads must
  //  not call things that take locks, setenv() among them.
  std::vector<std::string> environment;
  for (char **entry = environ; entry != nullptr && *entry != nullptr; entry++)
  {
    const std::string_view line = *entry;
    const std::string_view name = line.substr(0, line.find('='));
    if (name != "TERM" && name != "COLORTERM" && name != "IMTERM" && name != "IMTERM_IMGUI" && name != "LINES" && name != "COLUMNS")
    {
      environment.emplace_back(line);
    }
  }
  environment.emplace_back("TERM=xterm-256color");
  environment.emplace_back("COLORTERM=truecolor");
  environment.emplace_back("IMTERM=1");
  environment.emplace_back("IMTERM_IMGUI=1");       // (an ImGui app may draw in this console: see imterm_remote)
  std::vector<char*> envp;
  for (std::string &line : environment)
  {
    envp.push_back(line.data());
  }
  envp.push_back(nullptr);

  const char *shell = std::getenv("SHELL");
  if (shell == nullptr || *shell == '\0')
  {
    shell = "/bin/bash";
  }
  const std::string shell_path = shell;
  std::string shell_name = shell_path;
  char *argv[] = {shell_name.data(), nullptr};

  const pid_t forked = forkpty(&MASTER_FD, nullptr, nullptr, &ws);
  PID = forked;

  if (forked < 0)
  {
    std::cerr << "imterm: forkpty failed: " << std::strerror(errno) << std::endl;
    SHELL_EXITED = true;
    return;
  }

  if (forked == 0)
  {
    // The shell.
    close_inherited_descriptors();
    // Signals back to normal: a program started in the background has Ctrl+C and Ctrl+\ ignored, which the shell and everything
    //  it runs would inherit.
    for (int number : {SIGINT, SIGQUIT, SIGTERM, SIGHUP, SIGPIPE, SIGTSTP, SIGTTIN, SIGTTOU, SIGCHLD})
    {
      signal(number, SIG_DFL);
    }
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, nullptr);

    execvpe(shell_path.c_str(), argv, envp.data());

    const char *message = "imterm: could not run the shell\r\n";
    if (::write(STDERR_FILENO, message, std::strlen(message)) < 0) {}
    _exit(127);
  }

  set_cloexec(MASTER_FD);
  // Not blocking: a program that does not read what is typed must not stop the whole program (see write_all).
  const int flags = fcntl(MASTER_FD, F_GETFL);
  if (flags >= 0)
  {
    fcntl(MASTER_FD, F_SETFL, flags | O_NONBLOCK);
  }
}

void TERMINAL::create()
{
  {
    std::lock_guard<std::mutex> lock(BUF_MUTEX);
    EMU.set_listener(this);
    EMU.set_regis(true);
    EMU.set_layer(true);
    EMU.set_pull_back_on_grow(true);      // A taller window brings the scrollback back onto the screen.
    tell_size();
  }

  start_shell();

  if (PID > 0)
  {
    T = std::thread([this] { reader_thread(); });
  }
}

void TERMINAL::write_all(const char *Data, size_t Size)
{
  if (MASTER_FD < 0)
  {
    return;
  }

  // If the program reads nothing for this long, the rest is dropped.
  int stalls_left = 2;                        // of 50 ms each

  while (Size > 0)
  {
    const ssize_t n = ::write(MASTER_FD, Data, Size);
    if (n < 0)
    {
      if (errno == EINTR)
      {
        continue;
      }
      if (errno == EAGAIN && stalls_left-- > 0)
      {
        pollfd p {MASTER_FD, POLLOUT, 0};
        ::poll(&p, 1, 50);
        continue;
      }
      return;
    }
    Data += n;
    Size -= (size_t)n;
    stalls_left = 2;                          // (it is reading: a long paste fills the buffer many times)
  }
}

void TERMINAL::send_command(const std::string& Characters)
{
  VIEW_OFFSET = 0;                      // Typing shows you the live screen.
  write_all(Characters.data(), Characters.size());
}

bool TERMINAL::send_event(const std::string& Data)
{
  if (MASTER_FD < 0)
  {
    return false;
  }
  // One write, never waited for: an app that reads nothing (it hangs) must not hold up the screen.  What does not fit is lost.
  for (int tries = 0; tries < 3; tries++)
  {
    const ssize_t n = ::write(MASTER_FD, Data.data(), Data.size());
    if (n < 0 && errno == EINTR)
    {
      continue;
    }
    return n == (ssize_t)Data.size();
  }
  return false;
}

void TERMINAL::paste(const std::string& Text)
{
  std::string clean;
  clean.reserve(Text.size() + 12);
  for (size_t i = 0; i < Text.size(); i++)
  {
    const unsigned char c = (unsigned char)Text[i];
    if (c == '\r' || c == '\n')
    {
      if (c == '\n' && i > 0 && Text[i - 1] == '\r')
      {
        continue;
      }
      clean += '\r';
    }
    else if (c == '\t' || (c >= 0x20 && c != 0x7F))
    {
      // (U+0080 to U+009F are control characters too: C2 80 to C2 9F.)
      if (c == 0xC2 && i + 1 < Text.size() && (unsigned char)Text[i + 1] < 0xA0)
      {
        i++;
        continue;
      }
      clean += (char)c;
    }
  }
  if (clean.empty())
  {
    return;
  }

  bool bracketed = false;
  {
    const std::unique_lock<std::mutex> lock = lock_screen();
    bracketed = EMU.bracketed_paste();
  }
  if (bracketed)
  {
    clean = "\x1B[200~" + clean + "\x1B[201~";      // (no ESC is left inside: the end mark cannot be faked)
  }
  send_command(clean);
}

uint64_t TERMINAL::view_first_line()
{
  const int offset = EMU.alt_screen() ? 0 : std::min(VIEW_OFFSET.load(), (int)EMU.scrollback_size());
  return EMU.scrollback_pushed() - (uint64_t)offset;
}

bool TERMINAL::read_line(uint64_t Line, std::u32string &Chars, bool &Wrapped)
{
  Chars.clear();
  Wrapped = false;

  const uint64_t pushed = EMU.scrollback_pushed();
  const std::vector<vtmux::Cell> *history_line = nullptr;
  int width = EMU.cols();
  int row = 0;
  if (Line < pushed)
  {
    const uint64_t back = pushed - Line;                      // 1 is the newest line of the scrollback
    if (back > EMU.scrollback_size())
    {
      return false;
    }
    history_line = &EMU.scrollback_line(EMU.scrollback_size() - (size_t)back);
    width = (int)history_line->size();
  }
  else
  {
    if (Line - pushed >= (uint64_t)EMU.rows())
    {
      return false;
    }
    row = (int)(Line - pushed);
  }

  for (int col = 0; col < width; col++)
  {
    const vtmux::Cell &cell = history_line ? (*history_line)[(size_t)col] : EMU.cell(row, col);
    char32_t ch = cell.ch;
    if (cell.attrs & vtmux::ATTR_WIDE_TAIL)
    {
      ch = 0;
    }
    else if ((cell.attrs & vtmux::ATTR_HIDDEN) || ch < 0x20)
    {
      ch = U' ';
    }
    Chars.push_back(ch);
    if (col == width - 1)
    {
      Wrapped = (cell.attrs & vtmux::ATTR_WRAPPED) != 0;
    }
  }
  return true;
}

bool TERMINAL::take_clipboard(std::string &Text)
{
  std::vector<std::string> writes;
  {
    const std::unique_lock<std::mutex> lock = lock_screen();
    if (EMU.has_clipboard() == false)
    {
      return false;
    }
    writes = EMU.take_clipboard();
  }

  // The newest:  ESC ] 52 ; selection ; base64 BEL
  const std::string &sequence = writes.back();
  const size_t start = sequence.find(';', 5);
  if (start == std::string::npos)
  {
    return false;
  }

  Text.clear();
  unsigned int bits = 0;
  int count = 0;
  for (size_t i = start + 1; i < sequence.size(); i++)
  {
    const char c = sequence[i];
    int value = 0;
    if (c >= 'A' && c <= 'Z')      value = c - 'A';
    else if (c >= 'a' && c <= 'z') value = c - 'a' + 26;
    else if (c >= '0' && c <= '9') value = c - '0' + 52;
    else if (c == '+')             value = 62;
    else if (c == '/')             value = 63;
    else break;                                               // padding, or the end
    bits = (bits << 6) | (unsigned int)value;
    count += 6;
    if (count >= 8)
    {
      count -= 8;
      Text += (char)((bits >> count) & 0xFF);
    }
  }
  return Text.empty() == false;
}

void TERMINAL::reader_thread()
{
  char buf[65536];
  std::chrono::steady_clock::time_point looked_for_shell {};
  bool shell_ended = false;
  int reads_after_end = 0;

  for (;;)
  {
    pollfd fds[2] = {{MASTER_FD, POLLIN, 0}, {WAKE_FD[0], POLLIN, 0}};
    const int n = ::poll(fds, 2, shell_ended ? 20 : 500);

    if (n < 0)
    {
      if (errno == EINTR)
      {
        continue;
      }
      break;
    }

    if (fds[1].revents & POLLIN)
    {
      break;                                  // Told to stop.
    }

    LAYER.tick(std::chrono::steady_clock::now());      // Is the ImGui app still there?

    // The shell may end while something it started in the background still holds the terminal: no end of file comes then.
    if (shell_ended == false && std::chrono::steady_clock::now() - looked_for_shell > std::chrono::milliseconds(500))
    {
      looked_for_shell = std::chrono::steady_clock::now();
      siginfo_t info {};
      const pid_t child = PID.load();
      // (WNOWAIT: only look.  It is collected below, as when the terminal closes.)
      if (child > 0 && ::waitid(P_PID, (id_t)child, &info, WEXITED | WNOHANG | WNOWAIT) == 0 && info.si_pid == child)
      {
        shell_ended = true;
        continue;                             // Once more round: it may have written just before it ended.
      }
    }
    if (shell_ended && (fds[0].revents & POLLIN) == 0)
    {
      break;                                  // It has ended and what it wrote has been read.
    }
    if (shell_ended && ++reads_after_end > 256)
    {
      break;                                  // (What holds the terminal goes on writing: enough.)
    }

    if (fds[0].revents & (POLLIN | POLLHUP | POLLERR))
    {
      const ssize_t got = ::read(MASTER_FD, buf, sizeof buf);

      if (got < 0 && (errno == EINTR || errno == EAGAIN))
      {
        continue;
      }
      if (got <= 0)
      {
        break;                                // EOF or EIO: the shell closed its terminal (it ended).
      }

      std::string reply;
      while (SCREEN_WANTED.load() > 0 && STOPPING == false)
      {
        ::usleep(50);                         // The screen is being drawn: that goes first (see lock_screen).
      }
      {
        std::lock_guard<std::mutex> lock(BUF_MUTEX);
        EMU.feed(buf, (size_t)got);
        reply = EMU.take_reply();
        reply += LAYER_REPLY;                   // (an app asked if it is in imterm)
        LAYER_REPLY.clear();

        if (EMU.rows() != TOLD_ROWS || EMU.cols() != TOLD_COLS)
        {
          tell_size();                        // (A program switched to 80 or 132 columns.)
        }

        // A view looking back stays on the same lines while new ones scroll off the top.
        const uint64_t pushed = EMU.scrollback_pushed();
        const int offset = VIEW_OFFSET.load();
        if (offset > 0)
        {
          const int moved = (int)std::min<uint64_t>(pushed - LAST_PUSHED, (uint64_t)INT32_MAX / 2);
          VIEW_OFFSET = std::min(offset + moved, (int)EMU.scrollback_size());
          if (EMU.alt_screen())
          {
            VIEW_OFFSET = 0;
          }
        }
        LAST_PUSHED = pushed;
      }

      reply += LAYER.process(PID.load());       // (an ImGui app's strings, decoded and checked now that the screen is free)

      if (reply.empty() == false)
      {
        write_all(reply.data(), reply.size());
      }
      tell_output();
    }
  }

  if (STOPPING == false)
  {
    // It ended by itself: collect how, then let the program know.
    int status = 0;
    for (int i = 0; i < 200; i++)             // (It may take a moment to be a zombie.)
    {
      const pid_t child = PID.load();
      const pid_t r = ::waitpid(child, &status, WNOHANG);
      if (r == child || (r < 0 && errno != EINTR))
      {
        PID = -1;
        break;
      }
      ::usleep(5000);
    }
    SHELL_EXITED = true;
    tell_output();
  }
}

void TERMINAL::set_on_output(std::function<void()> Callback)
{
  std::lock_guard<std::mutex> lock(ON_OUTPUT_MUTEX);
  ON_OUTPUT = std::move(Callback);
}

void TERMINAL::tell_output()
{
  std::lock_guard<std::mutex> lock(ON_OUTPUT_MUTEX);
  if (ON_OUTPUT)
  {
    ON_OUTPUT();
  }
}

// ---------------------------------------------------------------------------------------
// ReGIS, kept in step with the text (called from inside EMU.feed, BUF_MUTEX held)

void TERMINAL::regis(int Mode, std::string_view Data)
{
  PLOT.decode(Data, std::min(1000, Mode));
}

void TERMINAL::layer(int Type, std::string_view Data)
{
  LAYER.push(Type, Data);                     // (copied; the work is done after the screen is let go of)
}

void TERMINAL::layer_query()
{
  // Yes: and the size of the window an app would have, in pixels, and of a character.
  const int cell_w = std::max(1, (int)std::lround(CELL_REAL_W > 0.0f ? CELL_REAL_W : 9.0f));
  const int cell_h = std::max(1, (int)std::lround(CELL_REAL_H > 0.0f ? CELL_REAL_H : 18.0f));
  LAYER_REPLY += "\x1b_I!;" + std::to_string(imterm_wire::VERSION) + ";" + std::to_string(EMU.cols() * cell_w) + ";" +
                 std::to_string(EMU.rows() * cell_h) + ";" + std::to_string(cell_w) + ";" + std::to_string(cell_h) + "\x1b\\";
}

void TERMINAL::cells_wiped(int Row, int From, int To)
{
  // (As on a ReGIS terminal, a letter takes the picture in its cell away.)
  PLOT.wipe_cells(Row, From, To);
}

void TERMINAL::screen_cleared()
{
  PLOT.clear();                               // The whole screen: the ReGIS drawing goes too.
}

void TERMINAL::screen_reset()
{
  PLOT.reset();
  PLANE_TOLD = false;                         // Whatever asked before is forgotten: the plane follows the grid again.
  PLANE_COLS = EMU.cols();
  PLANE_ROWS = EMU.rows();
  int cell_w = 0;
  int cell_h = 0;
  plot_cell_size(cell_w, cell_h);
  PLANE_CELL_W = cell_w;
  PLANE_CELL_H = cell_h;
  follow_plane();
}

void TERMINAL::window_reported(int Cols, int Rows, int Cell_W, int Cell_H)
{
  // A program was just told how big the window and a cell are.  From now on its drawing is in those units.
  const bool changed = (Cols != PLANE_COLS || Rows != PLANE_ROWS || Cell_W != PLANE_CELL_W || Cell_H != PLANE_CELL_H);

  PLANE_TOLD = true;

  if (changed)
  {
    // A new size for the drawing: what was drawn in the old one means something else now, and the program is about to draw again.
    PLANE_COLS = Cols;
    PLANE_ROWS = Rows;
    PLANE_CELL_W = Cell_W;
    PLANE_CELL_H = Cell_H;
    PLOT.clear();
    follow_plane();
  }
}

// ---------------------------------------------------------------------------------------
// The scrollback view

int TERMINAL::scrollback_lines()
{
  return EMU.alt_screen() ? 0 : (int)EMU.scrollback_size();
}

void TERMINAL::scroll_view(int Lines)
{
  const std::unique_lock<std::mutex> lock = lock_screen();

  const int limit = scrollback_lines();
  const long target = (long)VIEW_OFFSET.load() + (long)Lines;
  VIEW_OFFSET = (int)std::max(0L, std::min(target, (long)limit));
}

void TERMINAL::scroll_view_to_top()
{
  const std::unique_lock<std::mutex> lock = lock_screen();

  VIEW_OFFSET = scrollback_lines();
}

void TERMINAL::scroll_view_to_live()
{
  VIEW_OFFSET = 0;
}

// ---------------------------------------------------------------------------------------
// What the widget reads

bool TERMINAL::application_cursor_keys()
{
  return EMU.application_cursor_keys();
}

int TERMINAL::mouse_tracking()
{
  return EMU.mouse_tracking();
}

bool TERMINAL::mouse_sgr()
{
  return EMU.mouse_sgr();
}

bool TERMINAL::cursor_visible()
{
  return EMU.cursor().visible;
}

int TERMINAL::cursor_row()
{
  return EMU.cursor().row;
}

int TERMINAL::cursor_col()
{
  return EMU.cursor().col;
}

void TERMINAL::get_row(int Row, bool Cursor_On, std::vector<TERMINAL_CELL> &Cells)
{
  Cells.clear();

  if (Row < 0 || Row >= EMU.rows())
  {
    return;
  }

  const int term_cols = EMU.cols();
  Cells.resize((size_t)term_cols);

  const vtmux::Cursor cursor = EMU.cursor();
  const bool whole_screen_reversed = EMU.reverse_video();     // DECSCNM

  // The row of the screen this row of the view shows: looking back, the top rows are lines of the scrollback (a negative number:
  //  -1 is the newest line of it).  The scrollback lines keep the width they had.
  const int offset = EMU.alt_screen() ? 0 : std::min(VIEW_OFFSET.load(), (int)EMU.scrollback_size());
  const int source_row = Row - offset;
  const std::vector<vtmux::Cell> *history_line = nullptr;
  if (source_row < 0)
  {
    history_line = &EMU.scrollback_line(EMU.scrollback_size() - (size_t)(-source_row));
  }
  static const vtmux::Cell blank_cell;

  // DECSCUSR: 0, 1, 2 block; 3, 4 underline; 5, 6 bar.
  const int shape = cursor.shape;

  for (int col = 0; col < term_cols; col++)
  {
    const vtmux::Cell &cell = (history_line == nullptr) ? EMU.cell(source_row, col)
                                                        : ((size_t)col < history_line->size() ? (*history_line)[(size_t)col] : blank_cell);
    TERMINAL_CELL &out = Cells[(size_t)col];

    out.CH = cell.ch;
    if ((cell.attrs & vtmux::ATTR_HIDDEN) || cell.ch < 0x20)
    {
      out.CH = U' ';
    }
    out.FG = cell.fg;
    out.BG = cell.bg;
    out.ATTRS = cell.attrs;

    out.REVERSE = (cell.attrs & vtmux::ATTR_REVERSE) != 0;
    if (whole_screen_reversed)
    {
      out.REVERSE = !out.REVERSE;
    }

    out.CURSOR = 0;
    if (offset == 0 && cursor.visible && Cursor_On && cursor.row == Row && cursor.col == col)
    {
      if (shape >= 3 && shape <= 4)
      {
        out.CURSOR = 2;
      }
      else if (shape >= 5 && shape <= 6)
      {
        out.CURSOR = 3;
      }
      else
      {
        out.REVERSE = !out.REVERSE;               // A block: the cell is shown in reverse.
      }
    }
  }
}

void TERMINAL::get_line_text(int Row, bool Cursor_On, std::string &Line, std::string &Line_Reverse, std::string &Line_Reverse_Map)
{
  // The three one-color layers of rasfled's console, made from the cells.  (The widget draws from get_row now; this is kept for the tests
  //  and for anything that wants the screen as text.)
  Line.clear();
  Line_Reverse.clear();
  Line_Reverse_Map.clear();

  std::vector<TERMINAL_CELL> cells;
  get_row(Row, Cursor_On, cells);

  for (const TERMINAL_CELL &cell : cells)
  {
    // One character per column: the second column of a wide character is a space.
    const char32_t code_point = (cell.ATTRS & vtmux::ATTR_WIDE_TAIL) ? U' ' : cell.CH;

    if (cell.REVERSE || cell.BG.kind != vtmux::Color::Default)
    {
      terminal_append_utf8(Line_Reverse, code_point);
      Line += ' ';
      Line_Reverse_Map += "\xE2\x96\x88";     // U+2588 full block
    }
    else
    {
      terminal_append_utf8(Line, code_point);
      Line_Reverse += ' ';
      Line_Reverse_Map += ' ';
    }
  }
}
