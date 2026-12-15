// A radial menu (see radial_menu.h).

#include "radial_menu.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

namespace
{
  const float PI = 3.14159265f;

  ImVec2 at(ImVec2 Middle, float Radius, float Angle)
  {
    return ImVec2(Middle.x + std::cos(Angle) * Radius, Middle.y + std::sin(Angle) * Radius);
  }

  // The label cut short, with two dots, to fit.
  std::string fitted(const std::string &Label, float Room)
  {
    std::string text = Label;
    if (ImGui::CalcTextSize(text.c_str()).x <= Room)
    {
      return text;
    }
    while (text.size() > 1)
    {
      do
      {
        text.pop_back();
      } while (text.size() > 1 && ((unsigned char)text.back() & 0xC0) == 0x80);      // (not half of a letter)
      if (ImGui::CalcTextSize((text + "..").c_str()).x <= Room)
      {
        break;
      }
    }
    return text + "..";
  }
}

float RADIAL_MENU::far(std::vector<int> &Path) const
{
  const ARC ring = arc(Path, (int)Path.size());
  if (ring.ITEMS == nullptr)
  {
    return 0.0f;
  }
  float most = ring.OUTER;
  for (size_t i = 0; i < ring.ITEMS->size(); i++)
  {
    if ((*ring.ITEMS)[i].ITEMS.empty() == false)
    {
      Path.push_back((int)i);
      most = std::max(most, far(Path));
      Path.pop_back();
    }
  }
  return most;
}

void RADIAL_MENU::open(std::vector<RADIAL_ITEM> Items, ImVec2 Press, ImVec2 Area_Min, ImVec2 Area_Max)
{
  ITEMS = std::move(Items);
  PATH.clear();
  HOVER.clear();
  PRESS = Press;
  MOVED = false;
  STICKY = false;
  WAS_HELD = false;
  OPEN = ITEMS.empty() == false;

  // Round the press, but all of it (every ring it can show) inside the area where that can be.
  std::vector<int> scratch;
  const float reach = OPEN ? far(scratch) : 0.0f;
  auto inside = [reach](float Value, float Low, float High)
  {
    return High - Low < reach * 2.0f ? (Low + High) * 0.5f : std::clamp(Value, Low + reach, High - reach);
  };
  MIDDLE = ImVec2(inside(Press.x, Area_Min.x, Area_Max.x), inside(Press.y, Area_Min.y, Area_Max.y));
  if (HANDED == HAND::BOTH && OPEN)
  {
    // Nothing is drawn below the press, so it may be as low as the area goes.
    MIDDLE.y = Area_Max.y - Area_Min.y < reach ? (Area_Min.y + Area_Max.y) * 0.5f : std::clamp(Press.y, Area_Min.y + reach, Area_Max.y);
  }
}

void RADIAL_MENU::allowed(float &Start, float &Total) const
{
  switch (HANDED)
  {
    case HAND::RIGHT:                           // not the lower right: from straight down, round by the left and the top, to the right
      Start = PI * 0.5f;
      Total = PI * 1.5f;
      break;
    case HAND::LEFT:                            // not the lower left: from the left, over the top and down the right side, to straight down
      Start = PI;
      Total = PI * 1.5f;
      break;
    case HAND::BOTH:                            // the upper half: from the left, over the top, to the right
      Start = PI;
      Total = PI;
      break;
    case HAND::ALL:
      Start = 0.0f;
      Total = PI * 2.0f;
      break;
  }
}

RADIAL_MENU::ARC RADIAL_MENU::arc(const std::vector<int> &Path, int Level) const
{
  // The inner ring: all the way round, the first item on the left (a finger hides what is under it, not what is beside it).
  ARC ring;
  if (ITEMS.empty())
  {
    return ring;
  }
  ring.ITEMS = &ITEMS;
  float allowed_start = 0.0f;
  float allowed_total = 0.0f;
  allowed(allowed_start, allowed_total);
  const bool whole = HANDED == HAND::ALL;
  ring.SPAN = allowed_total / (float)ITEMS.size();
  ring.START = whole ? PI - ring.SPAN * 0.5f : allowed_start;
  // A ring is a ring's width across, and goes far enough out for its items to each be that wide along it.
  ring.INNER = std::max(HOLE, (float)ITEMS.size() * WIDTH / allowed_total - WIDTH * 0.5f);
  ring.OUTER = ring.INNER + WIDTH;

  // Each ring further out: the items of the one before, next to it.
  for (int level = 1; level <= Level; level++)
  {
    if (level > (int)Path.size() || (*ring.ITEMS)[(size_t)Path[(size_t)(level - 1)]].ITEMS.empty())
    {
      return ARC();
    }
    const int parent = Path[(size_t)(level - 1)];
    const float towards = ring.START + ring.SPAN * ((float)parent + 0.5f);

    ARC next;
    next.ITEMS = &(*ring.ITEMS)[(size_t)parent].ITEMS;
    // Each about a ring's width and a bit along, as far as they go round.
    const float count = (float)next.ITEMS->size();
    const float along = WIDTH * 1.2f;
    next.INNER = std::max(ring.OUTER, count * along / allowed_total - WIDTH * 0.5f);
    next.OUTER = next.INNER + WIDTH;
    const float radius = next.INNER + WIDTH * 0.5f;
    next.SPAN = std::min(allowed_total / count, along / radius);
    next.START = towards - next.SPAN * count * 0.5f;
    if (whole == false)
    {
      // Kept inside where rings may be: slid back along the ring if it would reach into the hand's part.
      const float width = next.SPAN * count;
      const float from_start = std::clamp(towards - allowed_start - width * 0.5f, 0.0f, std::max(0.0f, allowed_total - width));
      next.START = allowed_start + from_start;
    }
    ring = next;
  }
  return ring;
}

int RADIAL_MENU::item_at(const ARC &Arc, float Angle)
{
  if (Arc.ITEMS == nullptr)
  {
    return -1;
  }
  float along = std::fmod(Angle - Arc.START, PI * 2.0f);
  if (along < 0.0f)
  {
    along += PI * 2.0f;
  }
  const int item = (int)(along / Arc.SPAN);
  return item < (int)Arc.ITEMS->size() ? item : -1;
}

std::vector<int> RADIAL_MENU::under(ImVec2 Pointer) const
{
  const float dx = Pointer.x - MIDDLE.x;
  const float dy = Pointer.y - MIDDLE.y;
  const float radius = std::sqrt(dx * dx + dy * dy);
  const float angle = std::atan2(dy, dx);

  // Along the items that led here, the deepest ring that has an item at this angle, from the radius inwards.  (Past the last ring
  //  counts as on it: a finger overshoots.)
  for (int level = (int)PATH.size(); level >= 0; level--)
  {
    const ARC ring = arc(PATH, level);
    if (ring.ITEMS == nullptr || radius < ring.INNER)
    {
      continue;
    }
    const int item = item_at(ring, angle);
    if (item >= 0)
    {
      std::vector<int> path(PATH.begin(), PATH.begin() + level);
      path.push_back(item);
      return path;
    }
  }
  return {};
}

int RADIAL_MENU::update(ImVec2 Pointer, bool Held)
{
  if (OPEN == false)
  {
    return 0;
  }
  if (STICKY)
  {
    return tap(Pointer, Held);
  }

  if (std::fabs(Pointer.x - PRESS.x) > STILL || std::fabs(Pointer.y - PRESS.y) > STILL)
  {
    MOVED = true;
  }
  PATH = MOVED ? under(Pointer) : std::vector<int>();
  HOVER = PATH;

  if (Held)
  {
    return 0;
  }

  OPEN = false;
  if (PATH.empty())
  {
    return 0;
  }
  const ARC ring = arc(PATH, (int)PATH.size() - 1);
  const RADIAL_ITEM &item = (*ring.ITEMS)[(size_t)PATH.back()];
  if (item.ENABLED == false)
  {
    return 0;
  }
  if (item.ITEMS.empty() == false)
  {
    // Let go on one with items of its own: they stay up, for taps.
    OPEN = true;
    STICKY = true;
    WAS_HELD = false;
    HOVER.clear();
    return 0;
  }
  return item.ID;
}

int RADIAL_MENU::tap(ImVec2 Pointer, bool Held)
{
  if (Held)
  {
    WAS_HELD = true;
    HOVER = under(Pointer);
    return 0;
  }
  HOVER.clear();
  if (WAS_HELD == false)
  {
    return 0;
  }
  WAS_HELD = false;

  const float dx = Pointer.x - MIDDLE.x;
  const float dy = Pointer.y - MIDDLE.y;
  const float radius = std::sqrt(dx * dx + dy * dy);

  // The middle: back a ring, and from the first one, away.
  if (radius < arc(PATH, 0).INNER)
  {
    if (PATH.empty())
    {
      close();
    }
    else
    {
      PATH.pop_back();
    }
    return 0;
  }
  // Well outside all of it: away.
  if (radius > arc(PATH, (int)PATH.size()).OUTER + WIDTH * 0.5f)
  {
    close();
    return 0;
  }

  const std::vector<int> path = under(Pointer);
  if (path.empty())
  {
    return 0;
  }
  const ARC ring = arc(path, (int)path.size() - 1);
  const RADIAL_ITEM &item = (*ring.ITEMS)[(size_t)path.back()];
  if (item.ENABLED == false)
  {
    return 0;
  }
  if (item.ITEMS.empty() == false)
  {
    PATH = path;
    return 0;
  }
  close();
  return item.ID;
}

ImVec2 RADIAL_MENU::spot(const std::vector<int> &Path) const
{
  if (Path.empty())
  {
    return MIDDLE;
  }
  const int level = (int)Path.size() - 1;
  const ARC ring = arc(Path, level);
  return at(MIDDLE, (ring.INNER + ring.OUTER) * 0.5f, ring.START + ring.SPAN * ((float)Path.back() + 0.5f));
}

void RADIAL_MENU::draw(ImDrawList *List, const RADIAL_STYLE &Style) const
{
  if (OPEN == false)
  {
    return;
  }

  // Up for taps: the middle is a button too, back a ring, or away.
  if (STICKY)
  {
    const float hole = arc(PATH, 0).INNER - 2.0f;
    List->AddCircleFilled(MIDDLE, hole, Style.ITEM, 32);
    List->AddCircle(MIDDLE, hole, Style.EDGE, 32, 1.0f);
    const char *back = PATH.empty() ? "X" : "<";
    const ImVec2 size = ImGui::CalcTextSize(back);
    List->AddText(ImVec2(std::round(MIDDLE.x - size.x * 0.5f), std::round(MIDDLE.y - size.y * 0.5f)), Style.TEXT, back);
  }

  for (int level = 0; level <= (int)PATH.size(); level++)
  {
    const ARC ring = arc(PATH, level);
    if (ring.ITEMS == nullptr)
    {
      break;
    }
    const float inner = ring.INNER + 2.0f;
    const float outer = ring.OUTER - 2.0f;

    for (int i = 0; i < (int)ring.ITEMS->size(); i++)
    {
      const RADIAL_ITEM &item = (*ring.ITEMS)[(size_t)i];
      const bool pointed = item.ENABLED && ((level < (int)PATH.size() && PATH[(size_t)level] == i) ||
                                             (level < (int)HOVER.size() && HOVER[(size_t)level] == i));

      // The piece of the ring, with a little room to its neighbours.
      const float from = ring.START + ring.SPAN * (float)i + 0.02f;
      const float to = ring.START + ring.SPAN * (float)(i + 1) - 0.02f;
      List->PathArcTo(MIDDLE, outer, from, to);
      List->PathArcTo(MIDDLE, inner, to, from);

      // Its edge, kept before the fill takes the path.  (Lines one by one: ImGui's calls for a whole outline differ between versions.)
      const std::vector<ImVec2> edge(List->_Path.Data, List->_Path.Data + List->_Path.Size);
      List->PathFillConcave(item.ENABLED == false ? Style.DISABLED : (pointed ? Style.UNDER : Style.ITEM));
      for (size_t point = 0; point < edge.size(); point++)
      {
        List->AddLine(edge[point], edge[(point + 1) % edge.size()], Style.EDGE, 1.0f);
      }

      const ImVec2 middle_of_it = at(MIDDLE, (inner + outer) * 0.5f, (from + to) * 0.5f);
      const std::string label = fitted(item.LABEL, WIDTH * 1.15f);
      const ImVec2 size = ImGui::CalcTextSize(label.c_str());
      List->AddText(ImVec2(std::round(middle_of_it.x - size.x * 0.5f), std::round(middle_of_it.y - size.y * 0.5f)),
                    item.ENABLED ? Style.TEXT : Style.TEXT_DISABLED, label.c_str());
      if (item.ITEMS.empty() == false)                          // there is more beyond: a dot towards the outside
      {
        List->AddCircleFilled(at(MIDDLE, outer - 7.0f, (from + to) * 0.5f), 3.0f, Style.TEXT);
      }
    }
  }
}
