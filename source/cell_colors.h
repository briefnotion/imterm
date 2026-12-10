// ***************************************************************************************
//  imterm : cell_colors.h
//
//  The one place where a cell becomes colors.
//
//  The engine keeps exact colors per cell (the terminal's default, one of 256 palette entries, or 24-bit RGB) and the attributes
//  (bold, dim, italic, underline, strike, blink, reverse).  The widget asks resolve_cell_style() what to draw with, and does not
//  look at colors itself.  Anything to be done with colors (a theme, a limited palette, tinting, ...) goes here.
//
//  CELL_COLOR_MODE::MONO   what rasfled's console always did: one color.  A cell in reverse, or with a background color, is the
//                          text color with black letters.  Nothing else about the cell is shown.
//  CELL_COLOR_MODE::COLOR  the cell's own colors and attributes.
//
//  Corpo mode (rasfled's COLOR_SELECT.void_color_v()) lies over either: resolve_cell_style_corpo() puts the cell's own colors on the
//  black - theme - grey - white scale of corpo_colors.h, fading from whichever of the two was showing.
// ***************************************************************************************

#ifndef CELL_COLORS_H
#define CELL_COLORS_H

#include <cstdint>

#include "imgui.h"

#include "terminal.h"
#include "corpo_colors.h"

enum class CELL_COLOR_MODE
{
  MONO,
  COLOR
};

// What to draw a cell with.
struct CELL_STYLE
{
  ImU32 FG = IM_COL32(255, 255, 255, 255);      // The color of the letter.
  ImU32 BG = 0;                                 // The color behind it, when HAS_BG.
  bool  HAS_BG = false;

  bool  BOLD = false;
  bool  ITALIC = false;
  bool  UNDERLINE = false;
  bool  STRIKE = false;
  bool  INVISIBLE = false;                      // The letter is not drawn now (blinking, in its off half).

  // Two cells whose letters can be drawn in one go.
  bool same_text_style(const CELL_STYLE &Other) const
  {
    return FG == Other.FG && BOLD == Other.BOLD && ITALIC == Other.ITALIC &&
           UNDERLINE == Other.UNDERLINE && STRIKE == Other.STRIKE && INVISIBLE == Other.INVISIBLE;
  }

  // Two cells whose backgrounds can be drawn in one go.
  bool same_background(const CELL_STYLE &Other) const
  {
    return HAS_BG == Other.HAS_BG && (HAS_BG == false || BG == Other.BG);
  }
};

// The RGB of an engine color.  Default_Color is what the terminal's default stands for.
inline ImU32 cell_color_rgb(const vtmux::Color &Color, bool Bold_Brightens, ImU32 Default_Color)
{
  switch (Color.kind)
  {
    case vtmux::Color::Indexed:
    {
      int index = Color.a;
      if (Bold_Brightens && index < 8)
      {
        index += 8;                              // Bold makes the first eight colors the bright ones.
      }
      int red = 0;
      int green = 0;
      int blue = 0;
      vtmux::palette_rgb(index, red, green, blue);
      return IM_COL32(red, green, blue, 255);
    }
    case vtmux::Color::Rgb:
      return IM_COL32(Color.a, Color.b, Color.c, 255);
    default:
      return Default_Color;
  }
}

inline ImU32 cell_color_scaled(ImU32 Color, float Factor)
{
  const int red   = (int)(((Color >> IM_COL32_R_SHIFT) & 0xFF) * Factor);
  const int green = (int)(((Color >> IM_COL32_G_SHIFT) & 0xFF) * Factor);
  const int blue  = (int)(((Color >> IM_COL32_B_SHIFT) & 0xFF) * Factor);
  return IM_COL32(red, green, blue, 255);
}

// Default_FG: the color of ordinary text.  Blink_On: the blink phase, for cells that blink.
inline CELL_STYLE resolve_cell_style(const TERMINAL_CELL &Cell, CELL_COLOR_MODE Mode, ImU32 Default_FG, bool Blink_On)
{
  CELL_STYLE style;
  style.FG = Default_FG;

  if (Mode == CELL_COLOR_MODE::MONO)
  {
    if (Cell.REVERSE || Cell.BG.kind != vtmux::Color::Default)
    {
      style.HAS_BG = true;
      style.BG = Default_FG;
      style.FG = IM_COL32(0, 0, 0, 255);
    }
    return style;
  }

  // COLOR
  const bool bold = (Cell.ATTRS & vtmux::ATTR_BOLD) != 0;

  ImU32 foreground = cell_color_rgb(Cell.FG, bold, Default_FG);
  if (Cell.ATTRS & vtmux::ATTR_DIM)
  {
    foreground = cell_color_scaled(foreground, 0.5f);
  }

  const bool has_background = (Cell.BG.kind != vtmux::Color::Default);
  const ImU32 background = cell_color_rgb(Cell.BG, false, IM_COL32(0, 0, 0, 255));

  if (Cell.REVERSE)
  {
    // The letter takes the background's color (black on the default one) and the background the letter's.
    style.HAS_BG = true;
    style.BG = foreground;
    style.FG = has_background ? background : IM_COL32(0, 0, 0, 255);
  }
  else
  {
    style.FG = foreground;
    style.HAS_BG = has_background;
    style.BG = background;
  }

  style.BOLD = bold;
  style.ITALIC = (Cell.ATTRS & vtmux::ATTR_ITALIC) != 0;
  style.UNDERLINE = (Cell.ATTRS & vtmux::ATTR_UNDERLINE) != 0;
  style.STRIKE = (Cell.ATTRS & vtmux::ATTR_STRIKE) != 0;
  style.INVISIBLE = ((Cell.ATTRS & vtmux::ATTR_BLINK) != 0) && Blink_On == false;

  return style;
}

// The same with corpo mode laid over it, as far as Palette.BLEND says.
inline CELL_STYLE resolve_cell_style_corpo(const TERMINAL_CELL &Cell, CELL_COLOR_MODE Mode, ImU32 Default_FG, bool Blink_On,
                                            const CORPO_PALETTE &Palette)
{
  const CELL_STYLE normal = resolve_cell_style(Cell, Mode, Default_FG, Blink_On);
  if (Palette.BLEND <= 0.0f)
  {
    return normal;
  }

  // Corpo mode works from the cell's own colors, with ordinary text as white.
  CELL_STYLE style = resolve_cell_style(Cell, CELL_COLOR_MODE::COLOR, IM_COL32(255, 255, 255, 255), Blink_On);

  const ImU32 black = IM_COL32(0, 0, 0, 255);
  const ImU32 own_background = style.HAS_BG ? style.BG : black;
  const float background_level = corpo_level(own_background);
  float letter_level = corpo_level(style.FG);

  // Two different colors can land on nearly the same shade; move the letter to black or white then.  (A letter that was the same color
  //  as its background was meant not to be seen, and stays that way.)
  if (style.FG != own_background && std::fabs(letter_level - background_level) < CORPO_MIN_CONTRAST)
  {
    letter_level = (background_level > 0.5f) ? 0.0f : 1.0f;
  }

  const ImU32 corpo_letter = corpo_ramp(letter_level, Palette);
  const ImU32 corpo_background = corpo_ramp(background_level, Palette);

  // Fade from what the normal mode shows to what corpo shows.
  const ImU32 normal_background = normal.HAS_BG ? normal.BG : black;
  style.HAS_BG = style.HAS_BG || normal.HAS_BG;
  style.BG = corpo_mix(normal_background, corpo_background, Palette.BLEND);
  style.FG = corpo_mix(normal.FG, corpo_letter, Palette.BLEND);

  return style;
}

#endif
