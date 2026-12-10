// imterm_stress: puts a heavy load on a terminal, for watching its CPU use and speed.
//
// Stands on its own: the C++ library and POSIX, nothing of imterm's.  It runs in any terminal (the ReGIS part shows only in one that
// draws ReGIS).
//
//   ./imterm_stress                  every test, 10 seconds each, as fast as the terminal takes it
//   ./imterm_stress --seconds 30     longer tests
//   ./imterm_stress --fps 30         at a fixed rate, for comparing CPU use between versions
//   ./imterm_stress cells scroll     only these tests:  cells palette attrs scroll glyphs regis
//   ./imterm_stress --loop           over and over, until Ctrl-C
//
// Speed is how fast the terminal takes the data in: after each frame the program asks where the cursor is and waits for the answer, so a
// frame is counted when the terminal has read all of it.  It is not how many frames the terminal drew; a terminal may draw fewer.

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <poll.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

namespace
{

volatile std::sig_atomic_t stop_asked = 0;
void ask_stop(int) { stop_asked = 1; }

using Clock = std::chrono::steady_clock;
double since(Clock::time_point start) { return std::chrono::duration<double>(Clock::now() - start).count(); }

int columns = 80;
int rows = 24;

void read_size()
{
  winsize size{};
  if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &size) == 0 && size.ws_col > 0 && size.ws_row > 0)
  {
    columns = size.ws_col;
    rows = size.ws_row;
  }
}

bool write_all(const std::string &data)
{
  size_t done = 0;
  while (done < data.size())
  {
    const ssize_t n = ::write(STDOUT_FILENO, data.data() + done, data.size() - done);
    if (n <= 0)
    {
      if (stop_asked) return false;
      pollfd p{STDOUT_FILENO, POLLOUT, 0};
      poll(&p, 1, 100);
      continue;
    }
    done += (size_t)n;
  }
  return true;
}

// Ask for the cursor position and wait for the answer: the terminal has then read everything sent before.  A terminal that does not
// answer is not asked again.
bool answers = true;
void wait_for_terminal()
{
  if (!answers || !write_all("\x1b[6n")) return;
  const Clock::time_point start = Clock::now();
  while (since(start) < 5.0 && !stop_asked)
  {
    pollfd p{STDIN_FILENO, POLLIN, 0};
    if (poll(&p, 1, 100) > 0)
    {
      char buffer[256];
      const ssize_t n = ::read(STDIN_FILENO, buffer, sizeof buffer);
      for (ssize_t i = 0; i < n; i++)
      {
        if (buffer[i] == 3) stop_asked = 1;       // Ctrl-C, in raw mode
        if (buffer[i] == 'R') return;
      }
    }
  }
  if (!stop_asked) answers = false;
}

// A small fast random generator, the same sequence every run.
unsigned random_state = 2463534242u;
unsigned random_number(unsigned below)
{
  random_state ^= random_state << 13;
  random_state ^= random_state >> 17;
  random_state ^= random_state << 5;
  return random_state % below;
}

void append_number(std::string &out, int value) { out += std::to_string(value); }

void move_to(std::string &out, int row, int column)
{
  out += "\x1b[";
  append_number(out, row);
  out += ';';
  append_number(out, column);
  out += 'H';
}

// A smooth color wheel: position 0..767.
void wheel(int position, int &r, int &g, int &b)
{
  position %= 768;
  const int part = position / 256, step = position % 256;
  if (part == 0)      { r = 255 - step; g = step;       b = 0; }
  else if (part == 1) { r = 0;          g = 255 - step; b = step; }
  else                { r = step;       g = 0;          b = 255 - step; }
}

// Every cell its own 24-bit foreground and background: the worst case for a terminal that draws in runs of one color.
void frame_cells(std::string &out, int frame)
{
  for (int row = 0; row < rows; row++)
  {
    move_to(out, row + 1, 1);
    for (int column = 0; column < columns; column++)
    {
      int r, g, b, br, bg, bb;
      wheel(column * 6 + row * 14 + frame * 11, r, g, b);
      wheel(column * 6 + row * 14 + frame * 11 + 384, br, bg, bb);
      out += "\x1b[38;2;"; append_number(out, r); out += ';'; append_number(out, g); out += ';'; append_number(out, b);
      out += ";48;2;";     append_number(out, br / 2); out += ';'; append_number(out, bg / 2); out += ';'; append_number(out, bb / 2);
      out += 'm';
      out += (char)('!' + (column + row + frame) % 94);
    }
  }
}

// Random letters in random 256-color pairs.
void frame_palette(std::string &out, int)
{
  for (int row = 0; row < rows; row++)
  {
    move_to(out, row + 1, 1);
    for (int column = 0; column < columns; column++)
    {
      out += "\x1b[38;5;"; append_number(out, (int)random_number(256));
      out += ";48;5;";     append_number(out, (int)random_number(256));
      out += 'm';
      out += (char)('!' + random_number(94));
    }
  }
}

// Words with changing attributes: bold, dim, italic, underline, blink, reverse, strike.
void frame_attrs(std::string &out, int frame)
{
  static const int attributes[] = {0, 1, 2, 3, 4, 5, 7, 9};
  for (int row = 0; row < rows; row++)
  {
    move_to(out, row + 1, 1);
    for (int column = 0; column < columns;)
    {
      const int length = std::min(columns - column, 3 + (int)random_number(6));
      out += "\x1b[0;"; append_number(out, attributes[random_number(8)]);
      out += ';';       append_number(out, 31 + (int)random_number(7));
      out += 'm';
      for (int i = 0; i < length; i++) out += (char)('a' + (column + i + frame) % 26);
      column += length;
    }
  }
}

// Line after line, so that the screen scrolls and the scrollback fills.
void frame_scroll(std::string &out, int frame)
{
  move_to(out, rows, 1);
  for (int line = 0; line < rows; line++)
  {
    out += "\r\n\x1b[0;"; append_number(out, 31 + (frame + line) % 7);
    out += "m";
    std::string text = std::to_string(frame * rows + line) + "  the quick brown fox jumps over the lazy dog  ";
    while ((int)text.size() < columns - 1) text += (char)('0' + random_number(10));
    text.resize((size_t)std::max(0, columns - 1));
    out += text;
  }
}

// Characters outside ASCII: box drawing, blocks, braille, arrows, half-width katakana, Greek.
void frame_glyphs(std::string &out, int frame)
{
  static const char *const glyphs[] =
  {
    "─", "│", "┌", "┐", "└", "┘", "├", "┤", "┼", "═", "║", "╬", "█", "▓", "▒", "░", "▀", "▄", "⠁", "⠿", "⣿", "←", "↑", "→", "↓",
    "ｱ", "ｲ", "ｳ", "ｴ", "ｵ", "ｶ", "ｷ", "ｸ", "ﾝ", "α", "β", "γ", "π", "Ω", "∑", "√", "∞", "●", "■", "▲",
  };
  const unsigned count = sizeof glyphs / sizeof glyphs[0];
  for (int row = 0; row < rows; row++)
  {
    move_to(out, row + 1, 1);
    out += "\x1b[0;"; append_number(out, 91 + (row + frame / 4) % 6);
    out += 'm';
    for (int column = 0; column < columns; column++) out += glyphs[random_number(count)];
  }
}

// ReGIS vectors: the screen erased, then colored lines turning around the middle.  (A terminal without ReGIS shows nothing.)
void frame_regis(std::string &out, int frame)
{
  static const char colors[] = {'R', 'G', 'B', 'Y', 'C', 'M', 'W'};
  out += "\x1bP0pS(E)";
  const int lines = 400;
  for (int i = 0; i < lines; i++)
  {
    out += "W(I("; out += colors[(i / 8) % 7]; out += "))";
    auto corner = [&](int step, int x_size, int y_size)
    {
      // a point on a rectangle's edge, walked round by step (no math library needed)
      const int around = 2 * (x_size + y_size);
      int at = ((step % around) + around) % around;
      int x = 0, y = 0;
      if (at < x_size)                      { x = at; }
      else if (at < x_size + y_size)        { x = x_size; y = at - x_size; }
      else if (at < 2 * x_size + y_size)    { x = x_size - (at - x_size - y_size); y = y_size; }
      else                                  { y = y_size - (at - 2 * x_size - y_size); }
      out += '['; append_number(out, (799 - x_size) / 2 + x); out += ','; append_number(out, (479 - y_size) / 2 + y); out += ']';
    };
    out += 'P'; corner(i * 7 + frame * 9, 780, 460);
    out += 'V'; corner(i * 13 - frame * 5, 300, 180);
  }
  out += "\x1b\\";
}

struct Test
{
  const char *name;
  const char *what;
  void (*frame)(std::string &, int);
};

const Test tests[] =
{
  {"cells",   "every cell its own 24-bit color",    frame_cells},
  {"palette", "random letters, 256 colors",         frame_palette},
  {"attrs",   "bold, italic, blink, reverse...",    frame_attrs},
  {"scroll",  "scrolling text",                     frame_scroll},
  {"glyphs",  "box drawing, braille, katakana",     frame_glyphs},
  {"regis",   "400 ReGIS vectors per frame",        frame_regis},
};

struct Result
{
  const Test *test;
  int frames;
  double seconds;
  double megabytes;
};

termios saved_mode;

void leave_screen()
{
  write_all("\x1bP0pS(E)\x1b\\\x1b[0m\x1b[?25h\x1b[?7h\x1b[?1049l");
  tcsetattr(STDIN_FILENO, TCSAFLUSH, &saved_mode);
}

} // namespace

int main(int argc, char **argv)
{
  double seconds = 10.0;
  double fps = 0.0;                 // 0: as fast as it goes
  bool loop = false;
  std::vector<const Test *> chosen;

  for (int i = 1; i < argc; i++)
  {
    const std::string argument = argv[i];
    if (argument == "--seconds" && i + 1 < argc)      seconds = std::atof(argv[++i]);
    else if (argument == "--fps" && i + 1 < argc)     fps = std::atof(argv[++i]);
    else if (argument == "--loop")                    loop = true;
    else
    {
      const Test *found = nullptr;
      for (const Test &test : tests) if (argument == test.name) found = &test;
      if (found == nullptr)
      {
        std::printf("usage: %s [--seconds N] [--fps N] [--loop] [test ...]\ntests:\n", argv[0]);
        for (const Test &test : tests) std::printf("  %-8s %s\n", test.name, test.what);
        return (argument == "--help" || argument == "-h") ? 0 : 2;
      }
      chosen.push_back(found);
    }
  }
  if (chosen.empty()) for (const Test &test : tests) chosen.push_back(&test);

  if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO) || tcgetattr(STDIN_FILENO, &saved_mode) != 0)
  {
    std::fprintf(stderr, "imterm_stress: run it in a terminal\n");
    return 1;
  }

  std::signal(SIGINT, ask_stop);
  std::signal(SIGTERM, ask_stop);
  std::signal(SIGHUP, ask_stop);

  termios raw = saved_mode;
  raw.c_lflag &= ~(tcflag_t)(ICANON | ECHO | ISIG);
  raw.c_cc[VMIN] = 0;
  raw.c_cc[VTIME] = 0;
  tcsetattr(STDIN_FILENO, TCSAFLUSH, &raw);
  write_all("\x1b[?1049h\x1b[?25l\x1b[?7l");       // the other screen, no cursor, no wrapping

  std::vector<Result> results;
  do
  {
    results.clear();
    for (const Test *test : chosen)
    {
      if (stop_asked) break;
      write_all("\x1bP0pS(E)\x1b\\\x1b[0m\x1b[2J");
      wait_for_terminal();

      Result result{test, 0, 0.0, 0.0};
      std::string out;
      size_t bytes = 0;
      const Clock::time_point start = Clock::now();
      while (since(start) < seconds && !stop_asked)
      {
        read_size();                               // the window may be resized while it runs
        out.clear();
        test->frame(out, result.frames);
        // What is running, on the last line.
        out += "\x1b[0;30;47m";
        move_to(out, rows, 1);
        std::string label = std::string(" ") + test->name + "  frame " + std::to_string(result.frames) + "  Ctrl-C stops ";
        if ((int)label.size() > columns) label.resize((size_t)columns);
        out += label;
        out += "\x1b[0m";

        if (!write_all(out)) break;
        wait_for_terminal();
        bytes += out.size();
        result.frames++;

        if (fps > 0.0)
        {
          const double wait = result.frames / fps - since(start);
          if (wait > 0.0) std::this_thread::sleep_for(std::chrono::duration<double>(wait));
        }
      }
      result.seconds = since(start);
      result.megabytes = (double)bytes / (1024.0 * 1024.0);
      results.push_back(result);
    }
  } while (loop && !stop_asked);

  leave_screen();

  std::printf("imterm_stress, %d x %d%s\n", columns, rows, fps > 0.0 ? ", at a fixed rate" : "");
  for (const Result &result : results)
  {
    const double time = result.seconds > 0.0 ? result.seconds : 1.0;
    std::printf("  %-8s %7.1f frames/s %7.1f MB/s   %s\n", result.test->name, result.frames / time, result.megabytes / time,
                result.test->what);
  }
  if (!answers) std::printf("  (the terminal did not answer cursor requests: the figures are how fast it could be written to)\n");
  return 0;
}
