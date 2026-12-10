// ***************************************************************************************
// *
// *    Core       | Everything within this document is proprietary to Core Dynamics.
// *    Dynamics   | Any unauthorized duplication will be subject to prosecution.
// *
// *    Department : (R+D)^2                        Name: regis_draw.h
// *       Sub Dept: Programming
// *    Location ID: 856-45B
// *                                                      (c) 2856 - 2859 Core Dynamics
// ***************************************************************************************

#ifndef REGIS_DRAW_H
#define REGIS_DRAW_H

// Draws the shapes of a REGIS_PLOT (regis_plot.h) with ImGui: a black screen over the
//  terminal text, and the shapes on it in white.  Header only.
//
// ImGui draws everything again every frame, so this is called every frame, with the whole
//  list.  Nothing is drawn when there are no white shapes, and the text shows through.

#include <algorithm>
#include <vector>

#include <functional>

#include "imgui.h"

#include "regis_plot.h"

// ---------------------------------------------------------------------------------------

inline bool regis_is_convex(const std::vector<ImVec2> &Points)
{
  // Every turn goes the same way.
  const size_t count = Points.size();
  int side = 0;
  for (size_t pos = 0; pos < count; pos++)
  {
    const ImVec2 &a = Points[pos];
    const ImVec2 &b = Points[(pos + 1) % count];
    const ImVec2 &c = Points[(pos + 2) % count];
    const float cross = (b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x);
    if (cross > 0.0f)
    {
      if (side < 0)
      {
        return false;
      }
      side = 1;
    }
    else if (cross < 0.0f)
    {
      if (side > 0)
      {
        return false;
      }
      side = -1;
    }
  }
  return true;
}

// ---------------------------------------------------------------------------------------

// A shape that is not convex, cut into triangles and drawn with AddTriangleFilled.
//  (ImGui's own AddConcavePolyFilled is not in the older versions of ImGui.)
//  Corners are taken off one at a time ("ear clipping").  A shape that crosses itself
//  has no ears left at some point: what is left is drawn as a fan.
inline void regis_fill_concave(ImDrawList *Draw_List, const std::vector<ImVec2> &Points, ImU32 Color)
{
  const int count = (int)Points.size();
  if (count < 3)
  {
    return;
  }
  if (count > 1000)
  {
    // Too many corners to work out each frame: a convex fill is better than a slow frame.
    Draw_List->AddConvexPolyFilled(Points.data(), count, Color);
    return;
  }

  // Which way round the corners go.
  float area = 0.0f;
  for (int pos = 0; pos < count; pos++)
  {
    const ImVec2 &a = Points[pos];
    const ImVec2 &b = Points[(pos + 1) % count];
    area += a.x * b.y - b.x * a.y;
  }
  const float turn = area >= 0.0f ? 1.0f : -1.0f;

  std::vector<int> left;
  left.reserve((size_t)count);
  for (int pos = 0; pos < count; pos++)
  {
    left.push_back(pos);
  }

  while (left.size() > 3)
  {
    const int remaining = (int)left.size();
    bool clipped = false;

    for (int at = 0; at < remaining && !clipped; at++)
    {
      const ImVec2 &a = Points[left[(size_t)((at + remaining - 1) % remaining)]];
      const ImVec2 &b = Points[left[(size_t)at]];
      const ImVec2 &c = Points[left[(size_t)((at + 1) % remaining)]];

      // The corner has to turn the same way as the shape does.
      const float cross = ((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x)) * turn;
      if (cross < 0.0f)
      {
        continue;
      }

      // And no other corner may be inside the triangle it would cut off.
      bool empty = true;
      for (int other = 0; other < remaining && empty; other++)
      {
        const int index = left[(size_t)other];
        if (other == at || other == (at + remaining - 1) % remaining || other == (at + 1) % remaining)
        {
          continue;
        }
        const ImVec2 &p = Points[index];
        if ((p.x == a.x && p.y == a.y) || (p.x == b.x && p.y == b.y) || (p.x == c.x && p.y == c.y))
        {
          continue;
        }
        const float d1 = ((b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x)) * turn;
        const float d2 = ((c.x - b.x) * (p.y - b.y) - (c.y - b.y) * (p.x - b.x)) * turn;
        const float d3 = ((a.x - c.x) * (p.y - c.y) - (a.y - c.y) * (p.x - c.x)) * turn;
        if (d1 >= 0.0f && d2 >= 0.0f && d3 >= 0.0f)
        {
          empty = false;
        }
      }

      if (empty)
      {
        Draw_List->AddTriangleFilled(a, b, c, Color);
        left.erase(left.begin() + at);
        clipped = true;
      }
    }

    if (!clipped)
    {
      // No corner can be taken off: the shape crosses itself.  Draw what is left as a fan.
      for (size_t pos = 1; pos + 1 < left.size(); pos++)
      {
        Draw_List->AddTriangleFilled(Points[left[0]], Points[left[pos]], Points[left[pos + 1]], Color);
      }
      return;
    }
  }

  Draw_List->AddTriangleFilled(Points[left[0]], Points[left[1]], Points[left[2]], Color);
}

// ---------------------------------------------------------------------------------------

// Area_Position, Area_Size: the part of the screen to cover (the text), in screen pixels.
// Surface_Width, Surface_Height: the size of the ReGIS screen programs were told about.  It is
//  stretched to fill the area exactly, each way on its own: the screen programs are told about
//  is a whole number of pixels per cell, the text cells are not, so one scale for both ways
//  would leave the lines a few pixels away from the letters.  This way cell (column, row) of
//  the drawing is exactly on cell (column, row) of the text.
inline void regis_draw(ImDrawList *Draw_List, const REGIS_PLOT &Plot,
                        ImVec2 Area_Position, ImVec2 Area_Size,
                        float Surface_Width, float Surface_Height,
                        bool Use_Colors = false, bool Fill_Screen = true,
                        const std::function<ImU32(ImU32)> &Remap = nullptr)
{
  // Use_Colors: shapes are drawn in the colour register they were drawn in (the map the program set), not all in white.
  // Fill_Screen: the area is first filled black, as a ReGIS screen is, hiding what is under it.  Without it only the lines are drawn,
  //  over what is there (a cell's background color shows through).
  if (Draw_List == nullptr || Plot.visible() == 0 ||
      Area_Size.x <= 0.0f || Area_Size.y <= 0.0f || Surface_Width <= 0.0f || Surface_Height <= 0.0f)
  {
    return;
  }

  const ImU32 color_black = IM_COL32(0, 0, 0, 255);
  const ImU32 color_white = IM_COL32(255, 255, 255, 255);

  const float scale_x = Area_Size.x / Surface_Width;
  const float scale_y = Area_Size.y / Surface_Height;
  const ImVec2 size(Area_Size.x, Area_Size.y);
  const ImVec2 origin(Area_Position.x, Area_Position.y);
  const float thickness = std::max(1.0f, (scale_x + scale_y) / 2.0f);

  // Filled shapes with hard edges: shapes that touch (vtpen fills with strips) then meet
  //  without a seam.
  const ImDrawListFlags saved_flags = Draw_List->Flags;
  Draw_List->Flags = saved_flags & ~ImDrawListFlags_AntiAliasedFill;

  Draw_List->PushClipRect(Area_Position, ImVec2(Area_Position.x + Area_Size.x, Area_Position.y + Area_Size.y), true);

  // The black screen.
  if (Fill_Screen)
  {
    Draw_List->AddRectFilled(Area_Position, ImVec2(Area_Position.x + Area_Size.x, Area_Position.y + Area_Size.y), color_black);
  }

  static std::vector<ImVec2> points;
  for (const REGIS_SHAPE &shape : Plot.shapes())
  {
    if (shape.ALIVE == false || shape.POINTS.empty())
    {
      continue;
    }

    points.clear();
    for (const REGIS_POINT &point : shape.POINTS)
    {
      points.push_back(ImVec2(origin.x + (float)point.X * size.x, origin.y + (float)point.Y * size.y));
    }

    if (shape.ERASED && Fill_Screen == false)
    {
      continue;                 // Something erased that was never drawn, over a screen that is not filled: nothing to take away.
    }

    ImU32 color = shape.ERASED ? color_black : color_white;
    if (Use_Colors && shape.ERASED == false && shape.REGISTER >= 0)
    {
      const uint32_t rgb = Plot.map_color(shape.REGISTER);
      color = IM_COL32((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF, 255);
    }

    if (Remap && shape.ERASED == false)
    {
      color = Remap(color);     // (corpo mode)
    }

    if (shape.FILLED)
    {
      if (points.size() >= 3)
      {
        if (regis_is_convex(points))
        {
          Draw_List->AddConvexPolyFilled(points.data(), (int)points.size(), color);
        }
        else
        {
          regis_fill_concave(Draw_List, points, color);
        }
      }
    }
    else if (points.size() == 1)
    {
      Draw_List->AddCircleFilled(points[0], thickness / 2.0f, color, 8);
    }
    else
    {
      // (The 0 is "not closed": older ImGui takes a bool there, newer ones flags.)
      Draw_List->AddPolyline(points.data(), (int)points.size(), color, 0, thickness);
    }
  }

  Draw_List->PopClipRect();
  Draw_List->Flags = saved_flags;
}

// ---------------------------------------------------------------------------------------

#endif
