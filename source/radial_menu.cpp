// A radial menu (see radial_menu.h).

#include "radial_menu.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace
{
  const float PI = 3.14159265f;

  // How many rings the items need.
  int depth(const std::vector<RADIAL_ITEM> &Items)
  {
    int deepest = 0;
    for (const RADIAL_ITEM &item : Items)
    {
      deepest = std::max(deepest, depth(item.ITEMS));
    }
    return Items.empty() ? 0 : deepest + 1;
  }

  ImVec2 at(ImVec2 Middle, float Radius, float Angle)
  {
    return ImVec2(Middle.x + std::cos(Angle) * Radius, Middle.y + std::sin(Angle) * Radius);
  }
}

void RADIAL_MENU::open(std::vector<RADIAL_ITEM> Items, ImVec2 Press, ImVec2 Area_Min, ImVec2 Area_Max)
{
  ITEMS = std::move(Items);
  PATH.clear();
  PRESS = Press;
  MOVED = false;
  OPEN = ITEMS.empty() == false;

  // Round the press, but all of it (every ring it can show) inside the area where that can be.
  const float reach = HOLE + WIDTH * (float)depth(ITEMS);
  auto inside = [reach](float Value, float Low, float High)
  {
    return High - Low < reach * 2.0f ? (Low + High) * 0.5f : std::clamp(Value, Low + reach, High - reach);
  };
  MIDDLE = ImVec2(inside(Press.x, Area_Min.x, Area_Max.x), inside(Press.y, Area_Min.y, Area_Max.y));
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
  ring.SPAN = PI * 2.0f / (float)ITEMS.size();
  ring.START = PI - ring.SPAN * 0.5f;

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
    const float radius = HOLE + WIDTH * ((float)level + 0.5f);
    const float count = (float)next.ITEMS->size();
    next.SPAN = std::min(PI * 2.0f / count, WIDTH * 1.2f / radius);
    next.START = towards - next.SPAN * count * 0.5f;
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
  if (radius < HOLE)
  {
    return {};
  }
  const float angle = std::atan2(dy, dx);
  const int ring = (int)((radius - HOLE) / WIDTH);

  // Further out: along the items that led here, the deepest ring that has an item at this angle.  (Past the last ring counts as
  //  on it: a finger overshoots.)
  for (int level = std::min(ring, (int)PATH.size()); level > 0; level--)
  {
    const int item = item_at(arc(PATH, level), angle);
    if (item >= 0)
    {
      std::vector<int> path(PATH.begin(), PATH.begin() + level);
      path.push_back(item);
      return path;
    }
  }

  const int item = item_at(arc(PATH, 0), angle);
  return item >= 0 ? std::vector<int>{item} : std::vector<int>();
}

int RADIAL_MENU::update(ImVec2 Pointer, bool Held)
{
  if (OPEN == false)
  {
    return 0;
  }

  if (std::fabs(Pointer.x - PRESS.x) > STILL || std::fabs(Pointer.y - PRESS.y) > STILL)
  {
    MOVED = true;
  }
  PATH = MOVED ? under(Pointer) : std::vector<int>();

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
  return item.ENABLED && item.ITEMS.empty() ? item.ID : 0;
}

ImVec2 RADIAL_MENU::spot(const std::vector<int> &Path) const
{
  if (Path.empty())
  {
    return MIDDLE;
  }
  const int level = (int)Path.size() - 1;
  const ARC ring = arc(Path, level);
  return at(MIDDLE, HOLE + WIDTH * ((float)level + 0.5f), ring.START + ring.SPAN * ((float)Path.back() + 0.5f));
}

void RADIAL_MENU::draw(ImDrawList *List, const RADIAL_STYLE &Style) const
{
  if (OPEN == false)
  {
    return;
  }

  for (int level = 0; level <= (int)PATH.size(); level++)
  {
    const ARC ring = arc(PATH, level);
    if (ring.ITEMS == nullptr)
    {
      break;
    }
    const float inner = HOLE + WIDTH * (float)level + 2.0f;
    const float outer = HOLE + WIDTH * (float)(level + 1) - 2.0f;

    for (int i = 0; i < (int)ring.ITEMS->size(); i++)
    {
      const RADIAL_ITEM &item = (*ring.ITEMS)[(size_t)i];
      const bool pointed = level < (int)PATH.size() && PATH[(size_t)level] == i && item.ENABLED;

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
      const ImVec2 size = ImGui::CalcTextSize(item.LABEL.c_str());
      List->AddText(ImVec2(std::round(middle_of_it.x - size.x * 0.5f), std::round(middle_of_it.y - size.y * 0.5f)),
                    item.ENABLED ? Style.TEXT : Style.TEXT_DISABLED, item.LABEL.c_str());
      if (item.ITEMS.empty() == false)                          // there is more beyond: a dot towards the outside
      {
        List->AddCircleFilled(at(MIDDLE, outer - 7.0f, (from + to) * 0.5f), 3.0f, Style.TEXT);
      }
    }
  }
}
