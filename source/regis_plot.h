// ***************************************************************************************
// *
// *    Core       | Everything within this document is proprietary to Core Dynamics.
// *    Dynamics   | Any unauthorized duplication will be subject to prosecution.
// *
// *    Department : (R+D)^2                        Name: regis_plot.h
// *       Sub Dept: Programming
// *    Location ID: 856-45B
// *                                                      (c) 2856 - 2859 Core Dynamics
// ***************************************************************************************

#ifndef REGIS_PLOT_H
#define REGIS_PLOT_H

// Reads ReGIS (the data of ESC P p ... ESC \) into a list of shapes, to be drawn as white
//  lines on black over the terminal text.  Header only.
//
// The reading of the commands is the ReGIS reader of vtscreen.h (the one vtmux uses), with
//  the drawing of pixels taken out.  What it draws is kept as shapes instead:
//
//    V (vectors)         a line through the points, or a dot.
//    C (circles, arcs)   a line through points on the circle or arc.
//    F (filled shapes)   the points of the area: F(V(B)..(E)) and F(C[..]).
//    W (write)           W(E) erases, W(V), W(R), W(C) draw.  Colors and patterns are ignored.
//    S (screen)          S(E) erases everything, S(A[x0,y0][x1,y1]) sets the coordinates
//                          the program draws in (800 x 480 until told otherwise).
//    P (position)        absolute and relative.
//    Text, loaded characters, macrographs and reports are skipped.
//
// Shapes are kept in the coordinates of the screen, 0.0 to 1.0 from the top left corner to
//  the bottom right one, whatever coordinates the program used, so they can be drawn at any
//  size.
//
// A real ReGIS screen is a bitmap: to move a drawing a program erases it, by drawing it
//  again in erase mode, and then draws it in its new place.  Here a shape drawn in erase mode
//  takes away the same shape drawn before.  A shape in erase mode with no match is kept as a
//  shape to be drawn in black.  (A real screen would also take away the pixels of other
//  shapes that crossed it; this does not.)

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

// ---------------------------------------------------------------------------------------

struct REGIS_POINT
{
  double X = 0.0;
  double Y = 0.0;
};

inline bool operator==(const REGIS_POINT &A, const REGIS_POINT &B)
{
  return A.X == B.X && A.Y == B.Y;
}

struct REGIS_SHAPE
{
  std::vector<REGIS_POINT> POINTS;  // 0.0 to 1.0 across the screen.
  bool FILLED = false;              // false: a line through the points (one point: a dot).
                                    // true:  the area inside the points.
  bool ERASED = false;              // Drawn in erase mode and matched nothing: draw in black.
  bool ALIVE  = true;               // false: taken away, waiting to be cleaned out of the list.
  int REGISTER = -1;                // The colour register it was drawn in (0 to 15); -1: none chosen, the default (white).
  uint64_t HASH = 0;
};

// ---------------------------------------------------------------------------------------

class REGIS_READER;

class REGIS_PLOT
{
  friend class REGIS_READER;

  public:

  // Limits, so a runaway program cannot use up the memory.
  static constexpr size_t MAX_SHAPES        = 50000;
  static constexpr size_t MAX_POINTS        = 400000;
  static constexpr size_t MAX_SHAPE_POINTS  = 20000;

  void decode(std::string_view Data, int Mode);
  // Read the data of one string.  Mode is the number in ESC P Mode p: 1 and 3 start the
  //  position and the write mode over, 0 and 2 go on from where the last string stopped.

  void clear();
  // Take every shape away (S(E), a cleared screen).

  void reset();
  // Everything back to how it started (a terminal reset).

  // The colour map: sixteen registers, as 0xRRGGBB.  (A program sets them with S(M..) and draws in one with W(I..).  They are kept
  //  when the drawing is cleared, and set back to a VT340's when the terminal is reset.)
  uint32_t map_color(int Register) const { return MAP[(size_t)(Register & 15)]; }

  const std::vector<REGIS_SHAPE> &shapes() const { return SHAPES; }
  // In the order they were drawn.  Skip the ones that are not ALIVE.  A shape that is ERASED
  //  is drawn in black, the others in white.

  size_t visible() const { return VISIBLE_COUNT; }
  // How many white shapes there are.  Nothing to show when this is 0.

  size_t dropped() const { return DROPPED; }
  // Shapes thrown away because of the limits.

  void set_grid(int Rows, int Cols)
  {
    // The text grid the screen is divided into (the terminal says it once).
    GRID_ROWS = Rows > 0 ? Rows : 0;
    GRID_COLS = Cols > 0 ? Cols : 0;
    CELL_SHAPES.assign((size_t)GRID_ROWS * (size_t)GRID_COLS, std::vector<uint32_t>());
    rebuild_cells();
  }

  void wipe_cell(int Row, int Col)
  {
    wipe_cells(Row, Col, Col + 1);
  }

  void wipe_cells(int Row, int Col_From, int Col_To)
  {
    // Text was written into (or cleared from) the cells of a row, Col_From up to Col_To.
    //  On a real ReGIS terminal (xterm) that takes the ReGIS pixels in those cells away.
    //  Here every shape that passes through one of the cells is taken away.  A program
    //  that draws a new picture writes letters where the old lines were, which clears
    //  them, and one that writes a letter over a picture draws the picture again.
    if (VISIBLE_COUNT == 0 || Row < 0 || Row >= GRID_ROWS)
    {
      return;
    }

    const int from = std::max(0, Col_From);
    const int to = std::min(GRID_COLS, Col_To);
    for (int col = from; col < to; col++)
    {
      std::vector<uint32_t> &list = CELL_SHAPES[(size_t)Row * (size_t)GRID_COLS + (size_t)col];
      for (uint32_t index : list)
      {
        kill_shape(index);
      }
      list.clear();
    }

    if (DEAD_COUNT > 4096 && DEAD_COUNT > SHAPES.size() / 2)
    {
      compact();
    }
  }

  private:

  // The pen, in the coordinates of the program.
  long POS_X = 0;
  long POS_Y = 0;
  bool ERASE_MODE = false;
  int WRITE_REG = -1;                       // W(I..): the register that is drawn in; -1 until a program chooses one.
  uint32_t MAP[16] = {0x000000, 0x333399, 0xCC2121, 0x33CC33, 0xCC33CC, 0x33CCCC, 0xCCCC33, 0xCCCCCC,
                      0x424242, 0x545499, 0x994242, 0x549954, 0x995499, 0x549999, 0x999954, 0xFFFFFF};   // a VT340's

  static void default_map(uint32_t *Map)
  {
    static const uint32_t vt340[16] = {0x000000, 0x333399, 0xCC2121, 0x33CC33, 0xCC33CC, 0x33CCCC, 0xCCCC33, 0xCCCCCC,
                                       0x424242, 0x545499, 0x994242, 0x549954, 0x995499, 0x549999, 0x999954, 0xFFFFFF};
    for (int i = 0; i < 16; i++)
    {
      Map[i] = vt340[i];
    }
  }

  // A colour as hue, lightness and saturation the DEC way (hue 0 to 359 puts blue at 0, red at 120, green at 240; the others 0 to 100).
  static uint32_t dec_hls(int H, int L, int S)
  {
    const double hh = std::fmod((double)H + 240.0, 360.0) / 360.0;
    const double ll = std::min(std::max(L, 0), 100) / 100.0;
    const double ss = std::min(std::max(S, 0), 100) / 100.0;
    const double q = ll < 0.5 ? ll * (1 + ss) : ll + ss - ll * ss;
    const double pp = 2 * ll - q;
    auto channel = [&](double T) -> uint32_t
    {
      if (T < 0) T += 1;
      if (T > 1) T -= 1;
      const double v = T < 1.0 / 6 ? pp + (q - pp) * 6 * T : T < 0.5 ? q : T < 2.0 / 3 ? pp + (q - pp) * (2.0 / 3 - T) * 6 : pp;
      return (uint32_t)std::lround(std::min(std::max(v, 0.0), 1.0) * 255);
    };
    return (channel(hh + 1.0 / 3) << 16) | (channel(hh) << 8) | channel(hh - 1.0 / 3);
  }

  // The coordinates of the program, S(A[x0,y0][x1,y1]).  A ReGIS screen is 800 by 480.
  long WIN_X0 = 0;
  long WIN_Y0 = 0;
  long WIN_X1 = 799;
  long WIN_Y1 = 479;

  std::vector<REGIS_SHAPE> SHAPES;
  std::unordered_multimap<uint64_t, size_t> INDEX;  // Shapes that can be taken away: HASH -> SHAPES place.
  size_t VISIBLE_COUNT = 0;
  size_t DEAD_COUNT = 0;
  size_t POINT_COUNT = 0;   // Points held, the dead ones too.
  size_t DROPPED = 0;

  // For each text cell, the shapes (places in SHAPES) that pass through it.  An entry may be
  //  for a shape that is gone; look at ALIVE.
  int GRID_ROWS = 0;
  int GRID_COLS = 0;
  std::vector<std::vector<uint32_t>> CELL_SHAPES;

  void kill_shape(size_t Index)
  {
    // Take a white shape away.  (It is cleaned out of SHAPES later.)
    REGIS_SHAPE &shape = SHAPES[Index];
    if (shape.ALIVE == false)
    {
      return;
    }
    shape.ALIVE = false;
    if (shape.ERASED == false)
    {
      VISIBLE_COUNT--;
    }
    DEAD_COUNT++;

    auto range = INDEX.equal_range(shape.HASH);
    for (auto it = range.first; it != range.second; ++it)
    {
      if (it->second == Index)
      {
        INDEX.erase(it);
        break;
      }
    }
  }

  void index_footprint(size_t Index)
  {
    // Note which text cells a white shape passes through (or, if it is filled, covers).
    if (GRID_ROWS <= 0 || GRID_COLS <= 0)
    {
      return;
    }

    const REGIS_SHAPE &shape = SHAPES[Index];
    const size_t count = shape.POINTS.size();
    if (count == 0)
    {
      return;
    }

    auto add_cell = [&](int Row, int Col)
    {
      std::vector<uint32_t> &list = CELL_SHAPES[(size_t)Row * (size_t)GRID_COLS + (size_t)Col];
      if (list.empty() || list.back() != (uint32_t)Index)
      {
        list.push_back((uint32_t)Index);
      }
    };

    int last_cell = -1;
    auto touch = [&](double X, double Y)
    {
      if (X < 0.0 || Y < 0.0 || X > 1.0 || Y > 1.0)
      {
        return;   // Off the screen.
      }
      const int col = std::min(GRID_COLS - 1, (int)std::floor(X * GRID_COLS));
      const int row = std::min(GRID_ROWS - 1, (int)std::floor(Y * GRID_ROWS));
      if (row * GRID_COLS + col != last_cell)
      {
        last_cell = row * GRID_COLS + col;
        add_cell(row, col);
      }
    };

    // The edges (a line; a filled shape has its outline closed), a tenth of a cell at a time.
    const size_t edges = (count == 1) ? 0 : (shape.FILLED ? count : count - 1);
    if (count == 1)
    {
      touch(shape.POINTS[0].X, shape.POINTS[0].Y);
    }
    for (size_t pos = 0; pos < edges; pos++)
    {
      const REGIS_POINT &a = shape.POINTS[pos];
      const REGIS_POINT &b = shape.POINTS[(pos + 1) % count];
      const double cells = std::max(std::fabs(b.X - a.X) * GRID_COLS, std::fabs(b.Y - a.Y) * GRID_ROWS);
      const int steps = std::max(1, std::min(20000, (int)std::ceil(cells * 10.0)));
      for (int step = 0; step <= steps; step++)
      {
        const double t = (double)step / (double)steps;
        touch(a.X + (b.X - a.X) * t, a.Y + (b.Y - a.Y) * t);
      }
    }

    // The inside of a filled shape: the cells whose middle is inside it.
    if (shape.FILLED && count >= 3)
    {
      double min_x = 1e9, max_x = -1e9, min_y = 1e9, max_y = -1e9;
      for (const REGIS_POINT &point : shape.POINTS)
      {
        min_x = std::min(min_x, point.X);
        max_x = std::max(max_x, point.X);
        min_y = std::min(min_y, point.Y);
        max_y = std::max(max_y, point.Y);
      }
      const int col0 = std::max(0, (int)std::floor(min_x * GRID_COLS));
      const int col1 = std::min(GRID_COLS - 1, (int)std::floor(max_x * GRID_COLS));
      const int row0 = std::max(0, (int)std::floor(min_y * GRID_ROWS));
      const int row1 = std::min(GRID_ROWS - 1, (int)std::floor(max_y * GRID_ROWS));
      if (col1 >= col0 && row1 >= row0 && (double)(col1 - col0 + 1) * (double)(row1 - row0 + 1) * (double)count <= 2000000.0)
      {
        for (int row = row0; row <= row1; row++)
        {
          for (int col = col0; col <= col1; col++)
          {
            const double px = ((double)col + 0.5) / GRID_COLS;
            const double py = ((double)row + 0.5) / GRID_ROWS;
            bool inside = false;
            for (size_t pos = 0, prev = count - 1; pos < count; prev = pos++)
            {
              const REGIS_POINT &a = shape.POINTS[pos];
              const REGIS_POINT &b = shape.POINTS[prev];
              if ((a.Y > py) != (b.Y > py) && px < (b.X - a.X) * (py - a.Y) / (b.Y - a.Y) + a.X)
              {
                inside = !inside;
              }
            }
            if (inside)
            {
              add_cell(row, col);
            }
          }
        }
      }
    }
  }

  void rebuild_cells()
  {
    for (std::vector<uint32_t> &list : CELL_SHAPES)
    {
      list.clear();
    }
    for (size_t pos = 0; pos < SHAPES.size(); pos++)
    {
      if (SHAPES[pos].ALIVE && SHAPES[pos].ERASED == false)
      {
        index_footprint(pos);
      }
    }
  }

  static double limit_screen(double Value)
  {
    // Far off the screen is the same as far off the screen: keeps the numbers sane.
    return Value < -16.0 ? -16.0 : (Value > 17.0 ? 17.0 : Value);
  }

  static uint64_t hash_shape(const std::vector<REGIS_POINT> &Points, bool Filled)
  {
    uint64_t hash = 1469598103934665603ULL ^ (Filled ? 0x9E3779B9ULL : 0ULL);
    for (const REGIS_POINT &point : Points)
    {
      uint64_t bits[2];
      std::memcpy(&bits[0], &point.X, sizeof(double));
      std::memcpy(&bits[1], &point.Y, sizeof(double));
      for (int part = 0; part < 2; part++)
      {
        hash = (hash ^ bits[part]) * 1099511628211ULL;
        hash ^= hash >> 29;
      }
    }
    return hash;
  }

  void compact()
  {
    // Clean out the shapes that were taken away.  The order of the rest stays.
    std::vector<REGIS_SHAPE> kept;
    kept.reserve(SHAPES.size() - DEAD_COUNT);
    for (REGIS_SHAPE &shape : SHAPES)
    {
      if (shape.ALIVE)
      {
        kept.push_back(std::move(shape));
      }
    }
    SHAPES = std::move(kept);

    INDEX.clear();
    POINT_COUNT = 0;
    for (size_t pos = 0; pos < SHAPES.size(); pos++)
    {
      POINT_COUNT += SHAPES[pos].POINTS.size();
      if (SHAPES[pos].ERASED == false)
      {
        INDEX.emplace(SHAPES[pos].HASH, pos);
      }
    }
    DEAD_COUNT = 0;

    rebuild_cells();
  }

  void add_shape(std::vector<REGIS_POINT> &Points, bool Filled)
  {
    // Points are already in the coordinates of the screen.
    const uint64_t hash = hash_shape(Points, Filled);

    if (ERASE_MODE)
    {
      // The same shape drawn before is taken away.
      auto range = INDEX.equal_range(hash);
      for (auto it = range.first; it != range.second; ++it)
      {
        REGIS_SHAPE &old = SHAPES[it->second];
        if (old.ALIVE && old.FILLED == Filled && old.POINTS == Points)
        {
          old.ALIVE = false;
          VISIBLE_COUNT--;
          DEAD_COUNT++;
          INDEX.erase(it);
          if (DEAD_COUNT > 4096 && DEAD_COUNT > SHAPES.size() / 2)
          {
            compact();
          }
          return;
        }
      }
    }

    if (ERASE_MODE == false)
    {
      // The same shape drawn again is the same pixels drawn once more: the old one goes, and
      //  the new one is on top of anything that came after it.
      size_t same = SHAPES.size();
      auto range = INDEX.equal_range(hash);
      for (auto it = range.first; it != range.second; ++it)
      {
        const REGIS_SHAPE &old = SHAPES[it->second];
        if (old.ALIVE && old.FILLED == Filled && old.POINTS == Points)
        {
          same = it->second;
          break;
        }
      }
      if (same < SHAPES.size())
      {
        kill_shape(same);
      }
    }

    // Make room, if the lists have grown too big.
    if (SHAPES.size() >= MAX_SHAPES || POINT_COUNT + Points.size() > MAX_POINTS)
    {
      if (DEAD_COUNT > 0)
      {
        compact();
      }
      if (SHAPES.size() >= MAX_SHAPES || POINT_COUNT + Points.size() > MAX_POINTS)
      {
        DROPPED++;
        return;
      }
    }

    REGIS_SHAPE shape;
    shape.POINTS = std::move(Points);
    shape.FILLED = Filled;
    shape.ERASED = ERASE_MODE;
    shape.REGISTER = WRITE_REG;
    shape.HASH = hash;
    POINT_COUNT += shape.POINTS.size();
    SHAPES.push_back(std::move(shape));

    if (ERASE_MODE == false)
    {
      INDEX.emplace(hash, SHAPES.size() - 1);
      VISIBLE_COUNT++;
      index_footprint(SHAPES.size() - 1);
    }
  }

  void add_raw(std::vector<REGIS_POINT> &Raw, bool Filled)
  {
    // Points in the coordinates of the program: put them in those of the screen.
    const double width  = (double)(WIN_X1 - WIN_X0);
    const double height = (double)(WIN_Y1 - WIN_Y0);

    std::vector<REGIS_POINT> points;
    points.reserve(Raw.size());
    for (const REGIS_POINT &raw : Raw)
    {
      REGIS_POINT point;
      point.X = limit_screen((raw.X - (double)WIN_X0) / width) + 0.0;   // (+ 0.0 makes -0.0 into 0.0)
      point.Y = limit_screen((raw.Y - (double)WIN_Y0) / height) + 0.0;

      // The same point twice in a row adds nothing.
      if (points.empty() || !(points.back() == point))
      {
        points.push_back(point);
      }
    }

    if (Filled)
    {
      if (points.size() >= 3)
      {
        add_shape(points, true);
      }
    }
    else if (points.size() >= 1)
    {
      add_shape(points, false);
    }
  }
};

// ---------------------------------------------------------------------------------------

class REGIS_READER
{
  public:

  REGIS_READER(std::string_view Text, REGIS_PLOT &Plot, bool Filling = false)
    : TEXT(Text), PLOT(Plot), FILLING(Filling) {}

  void run()
  {
    while (more())
    {
      skip_space();
      if (!more())
      {
        break;
      }

      const char command = upper(TEXT[POS++]);
      switch (command)
      {
        case ';': break;
        case 'P': positions(); break;
        case 'V': vectors(); break;
        case 'C': circle(); break;
        case 'F': fill(); break;
        case 'W': write(); break;
        case 'S': screen(); break;
        case 'L': while (more() && TEXT[POS] != ';') POS++; break;   // Loaded characters: a long run of hex digits.
        case '@': macrograph(); break;
        default: skip_arguments(); break;                             // T, R and what is not known.
      }
    }

    if (FILLING && FILL_POINTS.size() >= 3)
    {
      PLOT.add_raw(FILL_POINTS, true);
    }
  }

  private:

  std::string_view TEXT;
  size_t POS = 0;
  REGIS_PLOT &PLOT;
  bool FILLING;
  std::vector<REGIS_POINT> FILL_POINTS;   // In the coordinates of the program.

  static constexpr long LIMIT = 1000000000;
  static constexpr size_t MAX_CORNERS = 4096;

  static char upper(char C) { return C >= 'a' && C <= 'z' ? (char)(C - 'a' + 'A') : C; }
  bool more() const { return POS < TEXT.size(); }
  char peek() const { return POS < TEXT.size() ? TEXT[POS] : '\0'; }
  void skip_space() { while (more() && (TEXT[POS] == ' ' || TEXT[POS] == '\n' || TEXT[POS] == '\r' || TEXT[POS] == '\t')) POS++; }

  static REGIS_POINT point_of(long X, long Y)
  {
    REGIS_POINT point;
    point.X = (double)X;
    point.Y = (double)Y;
    return point;
  }

  // ---- Coordinates

  struct COORD
  {
    bool has = false;
    bool relative = false;
    long value = 0;
  };

  COORD coord()
  {
    COORD c;
    skip_space();
    if (peek() == '+' || peek() == '-')
    {
      c.relative = true;
      c.has = true;
      c.value = 0;
    }
    const bool negative = peek() == '-';
    if (c.relative)
    {
      POS++;
    }
    bool digits = false;
    long value = 0;
    while (more() && TEXT[POS] >= '0' && TEXT[POS] <= '9')
    {
      value = std::min(LIMIT, value * 10 + (TEXT[POS] - '0'));
      POS++;
      digits = true;
    }
    if (peek() == '.')
    {
      POS++;
      while (more() && TEXT[POS] >= '0' && TEXT[POS] <= '9')
      {
        POS++;
      }
    }
    if (digits)
    {
      c.has = true;
      c.value = negative ? -value : value;
    }
    else if (c.relative)
    {
      c.value = 0;
    }
    return c;
  }

  static long clamp(long Value) { return std::max(-LIMIT, std::min(LIMIT, Value)); }

  // [x,y] with either part left out; false if there is no [ next.
  bool position(long &X, long &Y, bool &Empty)
  {
    skip_space();
    if (peek() != '[')
    {
      return false;
    }
    POS++;
    const COORD cx = coord();
    COORD cy;
    skip_space();
    if (peek() == ',')
    {
      POS++;
      cy = coord();
    }
    skip_space();
    while (more() && TEXT[POS] != ']')   // Anything else in it is not understood.
    {
      POS++;
    }
    if (more())
    {
      POS++;
    }
    Empty = !cx.has && !cy.has;
    X = cx.has ? (cx.relative ? clamp(PLOT.POS_X + cx.value) : cx.value) : PLOT.POS_X;
    Y = cy.has ? (cy.relative ? clamp(PLOT.POS_Y + cy.value) : cy.value) : PLOT.POS_Y;
    return true;
  }

  // ---- Skipping what is not understood

  // What follows an option letter inside a group: a number, a group, a bracket pair.
  static void skip_value(std::string_view Text, size_t &K)
  {
    while (K < Text.size())
    {
      const char c = Text[K];
      if (c == '(')
      {
        int depth = 0;
        while (K < Text.size())
        {
          depth += Text[K] == '(' ? 1 : Text[K] == ')' ? -1 : 0;
          K++;
          if (depth == 0)
          {
            break;
          }
        }
      }
      else if (c == '[')
      {
        while (K < Text.size() && Text[K] != ']')
        {
          K++;
        }
        if (K < Text.size())
        {
          K++;
        }
      }
      else if ((c >= '0' && c <= '9') || c == '-' || c == '+' || c == '.')
      {
        K++;
      }
      else
      {
        break;
      }
    }
  }

  // A group: at (, to the matching ), with quotes and nested groups inside; returns what is inside.
  std::string_view group()
  {
    skip_space();
    if (peek() != '(')
    {
      return std::string_view();
    }
    const size_t start = ++POS;
    int depth = 1;
    char quote = 0;
    while (more())
    {
      const char c = TEXT[POS];
      if (quote)
      {
        if (c == quote)
        {
          quote = 0;
        }
      }
      else if (c == '\'' || c == '"')
      {
        quote = c;
      }
      else if (c == '(')
      {
        depth++;
      }
      else if (c == ')' && --depth == 0)
      {
        break;
      }
      POS++;
    }
    const std::string_view inner = TEXT.substr(start, POS - start);
    if (more())
    {
      POS++;
    }
    return inner;
  }

  // The arguments of a command that is not understood: groups, positions, quoted text and numbers, up to the next command.
  void skip_arguments()
  {
    for (;;)
    {
      skip_space();
      if (!more())
      {
        return;
      }
      const char c = TEXT[POS];
      if (c == '(')
      {
        group();
      }
      else if (c == '[')
      {
        while (more() && TEXT[POS] != ']')
        {
          POS++;
        }
        if (more())
        {
          POS++;
        }
      }
      else if (c == '\'' || c == '"')
      {
        POS++;
        while (more() && TEXT[POS] != c)
        {
          POS++;
        }
        if (more())
        {
          POS++;
        }
      }
      else if ((c >= '0' && c <= '9') || c == ',' || c == '+' || c == '-' || c == '.')
      {
        POS++;
      }
      else
      {
        return;
      }
    }
  }

  void macrograph()
  {
    if (peek() == ':')   // A definition runs to "@;" and is not run.
    {
      const size_t end = TEXT.find("@;", POS);
      POS = end == std::string_view::npos ? TEXT.size() : end + 2;
    }
    else if (more())
    {
      POS++;   // @A (run it), @. (clear them): nothing is kept.
    }
  }

  // ---- Shapes

  void end_line(std::vector<REGIS_POINT> &Line)
  {
    if (Line.size() >= 2)
    {
      PLOT.add_raw(Line, false);
    }
    Line.clear();
  }

  // ---- The commands

  void positions()   // P: move.
  {
    long x, y;
    bool empty;
    while (position(x, y, empty))
    {
      if (!empty)
      {
        PLOT.POS_X = x;
        PLOT.POS_Y = y;
      }
    }
  }

  void vectors()
  {
    std::vector<REGIS_POINT> line;   // The corners of the line so far, starting at the pen.

    for (;;)
    {
      skip_space();
      if (peek() == '(')   // V(B), V(E), V(W(..)): nothing to do here.
      {
        group();
        continue;
      }

      long x, y;
      bool empty;
      if (!position(x, y, empty))
      {
        break;
      }

      if (FILLING)
      {
        if (FILL_POINTS.empty())
        {
          FILL_POINTS.push_back(point_of(PLOT.POS_X, PLOT.POS_Y));
        }
        if (!empty && FILL_POINTS.size() < MAX_CORNERS)
        {
          FILL_POINTS.push_back(point_of(x, y));
        }
      }
      else if (empty)   // V[]: a dot where the pen is.
      {
        end_line(line);
        std::vector<REGIS_POINT> dot;
        dot.push_back(point_of(PLOT.POS_X, PLOT.POS_Y));
        PLOT.add_raw(dot, false);
      }
      else
      {
        if (line.empty())
        {
          line.push_back(point_of(PLOT.POS_X, PLOT.POS_Y));
        }
        line.push_back(point_of(x, y));
        PLOT.POS_X = x;
        PLOT.POS_Y = y;

        if (line.size() >= REGIS_PLOT::MAX_SHAPE_POINTS)
        {
          end_line(line);   // The next corner starts a new line at the pen.
        }
      }
    }

    end_line(line);
  }

  void circle()
  {
    bool centred = false;
    bool arc = false;
    double sweep = 360;

    while (peek() == '(' || peek() == ' ')
    {
      skip_space();
      if (peek() != '(')
      {
        break;
      }
      const std::string_view inner = group();
      for (size_t k = 0; k < inner.size(); k++)
      {
        const char c = upper(inner[k]);
        if (c == 'C')
        {
          centred = true;
        }
        else if (c == 'A')   // A and a number of degrees: negative is clockwise.
        {
          arc = true;
          size_t m = k + 1;
          bool negative = false;
          if (m < inner.size() && (inner[m] == '-' || inner[m] == '+'))
          {
            negative = inner[m] == '-';
            m++;
          }
          double value = 0;
          bool any = false;
          while (m < inner.size() && inner[m] >= '0' && inner[m] <= '9')
          {
            value = std::min(1e6, value * 10 + (inner[m] - '0'));
            m++;
            any = true;
          }
          if (any)
          {
            sweep = negative ? value : -value;
          }
          k = m - 1;
        }
      }
    }

    long x, y;
    bool empty;
    if (!position(x, y, empty) || empty)
    {
      return;
    }

    // The centre and a point on the circle.
    const long cx = centred ? x : PLOT.POS_X;
    const long cy = centred ? y : PLOT.POS_Y;
    const long px = centred ? PLOT.POS_X : x;
    const long py = centred ? PLOT.POS_Y : y;
    const double radius = std::hypot((double)(px - cx), (double)(py - cy));
    if (radius > 100000)
    {
      return;
    }
    if (!arc || FILLING)
    {
      sweep = 360;
    }

    // Enough points that the corners stay within a quarter of a pixel of the true curve.
    const double a0 = std::atan2((double)(py - cy), (double)(px - cx));
    const double total = std::fabs(sweep) * 3.14159265358979 / 180;
    const double dir = sweep < 0 ? -1.0 : 1.0;
    const double chord = 2.0 * std::acos(1.0 - 0.25 / std::max(radius, 1.0));
    int steps = (int)std::ceil(total / chord);
    steps = std::max(8, std::min(720, steps));

    std::vector<REGIS_POINT> points;
    points.reserve((size_t)steps + 1);
    points.push_back(point_of(px, py));
    for (int k = 1; k <= steps; k++)
    {
      const double angle = a0 + dir * total * k / steps;
      REGIS_POINT point;
      point.X = (double)cx + radius * std::cos(angle);
      point.Y = (double)cy + radius * std::sin(angle);
      points.push_back(point);
    }

    if (FILLING)
    {
      points.pop_back();   // The last point is the first one again.
      PLOT.add_raw(points, true);
    }
    else
    {
      if (std::fabs(sweep) >= 360)
      {
        points.back() = points.front();   // A circle closes exactly.
      }
      PLOT.add_raw(points, false);
    }
  }

  void fill()
  {
    const std::string_view inner = group();
    if (inner.empty())
    {
      return;
    }
    REGIS_READER(inner, PLOT, true).run();
  }

  void write()
  {
    const std::string_view inner = group();
    size_t k = 0;
    while (k < inner.size())
    {
      const char c = upper(inner[k++]);
      if (c == 'V' || c == 'R' || c == 'C')
      {
        PLOT.ERASE_MODE = false;
      }
      else if (c == 'E')
      {
        PLOT.ERASE_MODE = true;
      }
      else if (c == 'I')   // The colour: a register number, or a letter in brackets.
      {
        if (k < inner.size() && inner[k] == '(')
        {
          const size_t close = inner.find(')', k);
          const char name = k + 1 < inner.size() ? upper(inner[k + 1]) : '\0';
          const char *names = "DBRGMCYW";
          const char *at = name ? std::strchr(names, name) : nullptr;
          if (at != nullptr && *at != '\0')
          {
            PLOT.WRITE_REG = (int)(at - names);
          }
          k = close == std::string_view::npos ? inner.size() : close + 1;
        }
        else
        {
          int v = 0;
          bool any = false;
          while (k < inner.size() && inner[k] >= '0' && inner[k] <= '9')
          {
            v = std::min(1000, v * 10 + (inner[k] - '0'));
            k++;
            any = true;
          }
          if (any && v < 16)
          {
            PLOT.WRITE_REG = v;
          }
        }
      }
      else if (c == ',' || c == ' ' || c == '\n' || c == '\r' || c == '\t')
      {
      }
      else   // P (pattern), S, M, N and the like: solid lines.
      {
        skip_value(inner, k);
      }
    }
  }

  // S(A[x0,y0][x1,y1]): the coordinates the program draws in.  Read from K without moving it.
  void screen_size(std::string_view Inner, size_t K)
  {
    long value[4] = {0, 0, 0, 0};
    int got = 0;
    for (int pair = 0; pair < 2; pair++)
    {
      while (K < Inner.size() && Inner[K] == ' ')
      {
        K++;
      }
      if (K >= Inner.size() || Inner[K] != '[')
      {
        return;
      }
      K++;
      for (int part = 0; part < 2; part++)
      {
        while (K < Inner.size() && Inner[K] == ' ')
        {
          K++;
        }
        bool negative = false;
        if (K < Inner.size() && (Inner[K] == '-' || Inner[K] == '+'))
        {
          negative = Inner[K] == '-';
          K++;
        }
        long number = 0;
        bool any = false;
        while (K < Inner.size() && Inner[K] >= '0' && Inner[K] <= '9')
        {
          number = std::min(LIMIT, number * 10 + (Inner[K] - '0'));
          K++;
          any = true;
        }
        if (!any)
        {
          return;
        }
        value[got++] = negative ? -number : number;
        while (K < Inner.size() && Inner[K] == ' ')
        {
          K++;
        }
        if (part == 0)
        {
          if (K >= Inner.size() || Inner[K] != ',')
          {
            return;
          }
          K++;
        }
      }
      while (K < Inner.size() && Inner[K] != ']')
      {
        K++;
      }
      if (K < Inner.size())
      {
        K++;
      }
    }

    if (got == 4 && value[0] != value[2] && value[1] != value[3])
    {
      PLOT.WIN_X0 = value[0];
      PLOT.WIN_Y0 = value[1];
      PLOT.WIN_X1 = value[2];
      PLOT.WIN_Y1 = value[3];
    }
  }

  void screen()
  {
    const std::string_view inner = group();
    size_t k = 0;
    while (k < inner.size())
    {
      while (k < inner.size() && (inner[k] == ' ' || inner[k] == '\n' || inner[k] == '\r' || inner[k] == '\t' || inner[k] == ','))
      {
        k++;
      }
      if (k >= inner.size())
      {
        break;
      }
      const char c = upper(inner[k++]);
      if (c == 'E')   // Erase the screen.
      {
        PLOT.clear();
      }
      else if (c == 'A')
      {
        screen_size(inner, k);
        skip_value(inner, k);
      }
      else if (c == 'M')   // The colour map: n(AH..L..S..)  n(R..G..B..)  n(letter), n being 0 to 15.
      {
        for (;;)
        {
          while (k < inner.size() && (inner[k] == ' ' || inner[k] == '\n' || inner[k] == '\r' || inner[k] == '\t' || inner[k] == ','))
          {
            k++;
          }
          int n = 0;
          bool any_digit = false;
          while (k < inner.size() && inner[k] >= '0' && inner[k] <= '9')
          {
            n = std::min(100000, n * 10 + (inner[k] - '0'));
            k++;
            any_digit = true;
          }
          if (any_digit == false)
          {
            break;
          }
          if (k >= inner.size() || inner[k] != '(')
          {
            continue;
          }
          const size_t close = inner.find(')', k);
          const std::string_view spec = inner.substr(k + 1, (close == std::string_view::npos ? inner.size() : close) - k - 1);
          k = close == std::string_view::npos ? inner.size() : close + 1;
          if (n < 0 || n > 15)
          {
            continue;
          }

          int h = -1, l = -1, s = -1, r = -1, g = -1, b = -1;
          char only = 0;
          int letters = 0;
          for (size_t m = 0; m < spec.size(); m++)
          {
            const char d = upper(spec[m]);
            if (d < 'A' || d > 'Z')
            {
              continue;
            }
            letters++;
            only = d;
            size_t e = m + 1;
            int v = 0;
            bool any = false;
            while (e < spec.size() && spec[e] >= '0' && spec[e] <= '9')
            {
              v = std::min(1000, v * 10 + (spec[e] - '0'));
              e++;
              any = true;
            }
            if (any == false)
            {
              continue;
            }
            if (d == 'H') h = v; else if (d == 'L') l = v; else if (d == 'S') s = v;
            else if (d == 'R') r = v; else if (d == 'G') g = v; else if (d == 'B') b = v;
            m = e - 1;
          }

          if (h >= 0 || l >= 0 || s >= 0)
          {
            PLOT.MAP[n] = REGIS_PLOT::dec_hls(std::max(h, 0), std::max(l, 0), std::max(s, 0));
          }
          else if (r >= 0 || g >= 0 || b >= 0)
          {
            auto pct = [](int V) -> uint32_t { return (uint32_t)(std::min(std::max(V, 0), 100) * 255 / 100); };
            PLOT.MAP[n] = (pct(r) << 16) | (pct(g) << 8) | pct(b);
          }
          else if (letters == 1)    // One letter: a colour of the first eight.
          {
            const char *names = "DBRGMCYW";
            const char *at = std::strchr(names, only);
            if (at != nullptr && *at != '\0')
            {
              uint32_t fresh[16];
              REGIS_PLOT::default_map(fresh);
              PLOT.MAP[n] = fresh[at - names];
            }
          }
        }
      }
      else   // I, T, H...: not needed.
      {
        skip_value(inner, k);
      }
    }
  }
};

// ---------------------------------------------------------------------------------------

inline void REGIS_PLOT::decode(std::string_view Data, int Mode)
{
  if (Mode == 1 || Mode == 3)
  {
    POS_X = 0;
    POS_Y = 0;
    ERASE_MODE = false;
    WRITE_REG = -1;
  }
  REGIS_READER(Data, *this).run();
}

inline void REGIS_PLOT::clear()
{
  SHAPES.clear();
  INDEX.clear();
  for (std::vector<uint32_t> &list : CELL_SHAPES)
  {
    list.clear();
  }
  VISIBLE_COUNT = 0;
  DEAD_COUNT = 0;
  POINT_COUNT = 0;
}

inline void REGIS_PLOT::reset()
{
  clear();
  POS_X = 0;
  POS_Y = 0;
  ERASE_MODE = false;
  WRITE_REG = -1;
  default_map(MAP);
  WIN_X0 = 0;
  WIN_Y0 = 0;
  WIN_X1 = 799;
  WIN_Y1 = 479;
  DROPPED = 0;
}

// ---------------------------------------------------------------------------------------

#endif
