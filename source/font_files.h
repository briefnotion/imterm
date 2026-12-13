// ***************************************************************************************
//  imterm : font_files.h   Where the fonts are, on each system.
//
//  Linux: DejaVu Sans Mono and Noto (apt: fonts-dejavu-core, fonts-noto-core, fonts-noto-cjk).
//  Windows: Consolas, Segoe UI Symbol and MS Gothic, which come with Windows (in %WINDIR%\Fonts).  MS Gothic has the half-width
//  katakana the matrix screens use.
// ***************************************************************************************

#ifndef FONT_FILES_H
#define FONT_FILES_H

#include <cstdlib>
#include <string>

enum class FONT_FILE
{
  MONO,
  MONO_BOLD,
  MONO_ITALIC,
  MONO_BOLD_ITALIC,
  SYMBOLS,          // symbols a terminal draws that the monospace font has not
  CJK               // half-width katakana
};

inline std::string font_file_path(FONT_FILE Which)
{
#ifdef _WIN32
  const char *windows = std::getenv("WINDIR");
  const std::string folder = std::string(windows != nullptr && *windows != '\0' ? windows : "C:\\Windows") + "\\Fonts\\";
  switch (Which)
  {
    case FONT_FILE::MONO:             return folder + "consola.ttf";
    case FONT_FILE::MONO_BOLD:        return folder + "consolab.ttf";
    case FONT_FILE::MONO_ITALIC:      return folder + "consolai.ttf";
    case FONT_FILE::MONO_BOLD_ITALIC: return folder + "consolaz.ttf";
    case FONT_FILE::SYMBOLS:          return folder + "seguisym.ttf";
    case FONT_FILE::CJK:              return folder + "msgothic.ttc";
  }
  return std::string();
#else
  switch (Which)
  {
    case FONT_FILE::MONO:             return "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf";
    case FONT_FILE::MONO_BOLD:        return "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf";
    case FONT_FILE::MONO_ITALIC:      return "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Oblique.ttf";
    case FONT_FILE::MONO_BOLD_ITALIC: return "/usr/share/fonts/truetype/dejavu/DejaVuSansMono-BoldOblique.ttf";
    case FONT_FILE::SYMBOLS:          return "/usr/share/fonts/truetype/noto/NotoSansSymbols2-Regular.ttf";
    case FONT_FILE::CJK:              return "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc";
  }
  return std::string();
#endif
}

#endif
