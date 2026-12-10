// ***************************************************************************************
//  imterm : corpo_colors.h
//
//  Corpo mode for colors nobody assigned.  A rasfled object says which color it fades to in corpo mode; a letter on a terminal
//  screen cannot, so its color is placed on one scale by how bright it is:
//
//      black  ->  theme color  ->  grey  ->  white
//
//  The theme color and white are the ones rasfled's COLOR_SELECT hands out (so they fade, and dim with the intensity).
// ***************************************************************************************

#ifndef CORPO_COLORS_H
#define CORPO_COLORS_H

#include <algorithm>
#include <cmath>

#include "imgui.h"

// Where on the scale (0 black ... 1 white) the theme color and grey sit.
static constexpr float CORPO_LEVEL_THEME = 0.40f;
static constexpr float CORPO_LEVEL_GREY  = 0.70f;
static constexpr float CORPO_GREY_PART   = 0.65f;      // Grey is this much of white.
static constexpr float CORPO_MIN_CONTRAST = 0.25f;     // A letter closer than this to its background (on the scale) is moved away.

// The colors of one frame.
struct CORPO_PALETTE
{
  ImU32 THEME = IM_COL32(255, 0, 0, 255);
  ImU32 WHITE = IM_COL32(255, 255, 255, 255);
  float BLEND = 0.0f;                                  // 0: normal colors.  1: corpo.  Between: fading.
};

inline ImU32 corpo_mix(ImU32 From, ImU32 To, float Part)
{
  Part = std::min(1.0f, std::max(0.0f, Part));
  auto channel = [&](int Shift) -> int
  {
    const float from = (float)((From >> Shift) & 0xFF);
    const float to = (float)((To >> Shift) & 0xFF);
    return (int)(from + (to - from) * Part + 0.5f);
  };
  return IM_COL32(channel(IM_COL32_R_SHIFT), channel(IM_COL32_G_SHIFT), channel(IM_COL32_B_SHIFT), 255);
}

// How bright a color is, 0 to 1.  Mostly as the eye sees it, with a share of the strongest channel: pure blue looks dark to the eye,
//  and on that alone blue text would nearly vanish.
inline float corpo_level(ImU32 Color)
{
  const float red   = (float)((Color >> IM_COL32_R_SHIFT) & 0xFF) / 255.0f;
  const float green = (float)((Color >> IM_COL32_G_SHIFT) & 0xFF) / 255.0f;
  const float blue  = (float)((Color >> IM_COL32_B_SHIFT) & 0xFF) / 255.0f;
  const float seen = 0.299f * red + 0.587f * green + 0.114f * blue;
  const float strongest = std::max(red, std::max(green, blue));
  return 0.65f * seen + 0.35f * strongest;
}

// The color on the scale at a level.
inline ImU32 corpo_ramp(float Level, const CORPO_PALETTE &Palette)
{
  const ImU32 black = IM_COL32(0, 0, 0, 255);
  const ImU32 grey = corpo_mix(black, Palette.WHITE, CORPO_GREY_PART);

  if (Level <= CORPO_LEVEL_THEME)
  {
    return corpo_mix(black, Palette.THEME, Level / CORPO_LEVEL_THEME);
  }
  if (Level <= CORPO_LEVEL_GREY)
  {
    return corpo_mix(Palette.THEME, grey, (Level - CORPO_LEVEL_THEME) / (CORPO_LEVEL_GREY - CORPO_LEVEL_THEME));
  }
  return corpo_mix(grey, Palette.WHITE, (Level - CORPO_LEVEL_GREY) / (1.0f - CORPO_LEVEL_GREY));
}

// A color as corpo mode shows it, as far as the fade has got.
inline ImU32 corpo_color(ImU32 Color, const CORPO_PALETTE &Palette)
{
  if (Palette.BLEND <= 0.0f)
  {
    return Color;
  }
  return corpo_mix(Color, corpo_ramp(corpo_level(Color), Palette), Palette.BLEND);
}

#endif
