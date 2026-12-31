// ***************************************************************************************
//  imterm : settings.h
//
//  The look imterm itself has, as the user sets it: the size of the text, of the scrollbars, of the buttons, and how much room there is between
//  things.  It is handed down to the ImGui apps that run in the console as part of the theme (theme_build.h), so a Windows imterm can look
//  like a Windows program (small, tight, a scrollbar of the size Windows makes) while imterm in the car, on a touch screen, keeps the big
//  look rasfled has.  (rasfled itself has nothing to do with this: its look is its own, and imterm is embedded in it.)
//
//  Two presets: "touch" (the look imterm has always had) and "mouse" (for a screen with a mouse and keyboard).  The first time, with no
//  file, Windows starts with "mouse" and anything else with "touch".  The user's choices are kept in settings.json, beside radial_menu.json
//  (see settings_path), as a flat JSON object:  {"version": 1, "preset": "mouse", "text": 16, "scrollbar": 17, "button": 1.7, "spacing": 0.8}
//  A key that is missing keeps the value of the preset; a key that is not known is left alone.  Every number is limited to what makes
//  sense (see clamped), so that no file, however it came to be, can make a window that cannot be used.
//
//  Header only, and nothing of ImGui in it, so that the tests can use it.
// ***************************************************************************************

#ifndef IMTERM_SETTINGS_H
#define IMTERM_SETTINGS_H

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>

namespace imterm_settings
{

struct SETTINGS
{
  std::string PRESET = "touch";     // "touch", "mouse", or "custom" (a number was moved by hand)
  float TEXT = 18.0f;               // the size of the text, in pixels: the console's, and the buttons' and windows'
  float SCROLLBAR = 20.0f;          // the width of a scrollbar, in pixels
  float BUTTON = 2.3f;              // the height of a button, in text heights (what the apps' own buttons should be)
  float SPACING = 1.0f;             // how much room between things, 1 being the look rasfled has

  bool operator==(const SETTINGS &O) const
  {
    return PRESET == O.PRESET && TEXT == O.TEXT && SCROLLBAR == O.SCROLLBAR && BUTTON == O.BUTTON && SPACING == O.SPACING;
  }
  bool operator!=(const SETTINGS &O) const { return !(*this == O); }

  // The height of a button in pixels (what is sent to the apps).
  float button_height() const { return std::round(TEXT * BUTTON); }
};

// What is allowed.
constexpr float TEXT_MIN = 10.0f, TEXT_MAX = 32.0f;
constexpr float SCROLLBAR_MIN = 8.0f, SCROLLBAR_MAX = 40.0f;
constexpr float BUTTON_MIN = 1.2f, BUTTON_MAX = 4.0f;
constexpr float SPACING_MIN = 0.5f, SPACING_MAX = 2.0f;

// The look imterm has always had, for a screen that is touched: big, with a wide scrollbar.
inline SETTINGS touch()
{
  SETTINGS s;
  s.PRESET = "touch";
  s.TEXT = 18.0f;
  s.SCROLLBAR = 20.0f;
  s.BUTTON = 2.3f;
  s.SPACING = 1.0f;
  return s;
}

// For a mouse and keyboard: smaller text, the scrollbar Windows makes (17 pixels), buttons only as high as they need to be, things close together.
inline SETTINGS mouse()
{
  SETTINGS s;
  s.PRESET = "mouse";
  s.TEXT = 16.0f;
  s.SCROLLBAR = 17.0f;
  s.BUTTON = 1.7f;
  s.SPACING = 0.75f;
  return s;
}

inline SETTINGS preset(const std::string &Name)
{
  return Name == "mouse" ? mouse() : touch();
}

// What there is when the user has chosen nothing.
inline SETTINGS platform_default()
{
#ifdef _WIN32
  return mouse();
#else
  return touch();
#endif
}

inline SETTINGS clamped(SETTINGS S)
{
  const auto limit = [](float Value, float Low, float High, float Fallback)
  {
    return std::isfinite(Value) ? std::min(High, std::max(Low, Value)) : Fallback;
  };
  const SETTINGS fallback = touch();
  S.TEXT = limit(S.TEXT, TEXT_MIN, TEXT_MAX, fallback.TEXT);
  S.SCROLLBAR = limit(S.SCROLLBAR, SCROLLBAR_MIN, SCROLLBAR_MAX, fallback.SCROLLBAR);
  S.BUTTON = limit(S.BUTTON, BUTTON_MIN, BUTTON_MAX, fallback.BUTTON);
  S.SPACING = limit(S.SPACING, SPACING_MIN, SPACING_MAX, fallback.SPACING);
  if (S.PRESET != "touch" && S.PRESET != "mouse" && S.PRESET != "custom")
  {
    S.PRESET = "custom";
  }
  return S;
}

// Which preset these numbers are (to the tenth of a pixel or of a text height), else "custom".
inline std::string preset_of(const SETTINGS &S)
{
  const auto same = [](const SETTINGS &A, const SETTINGS &B)
  {
    return std::fabs(A.TEXT - B.TEXT) < 0.05f && std::fabs(A.SCROLLBAR - B.SCROLLBAR) < 0.05f && std::fabs(A.BUTTON - B.BUTTON) < 0.005f &&
           std::fabs(A.SPACING - B.SPACING) < 0.005f;
  };
  if (same(S, touch()))
  {
    return "touch";
  }
  if (same(S, mouse()))
  {
    return "mouse";
  }
  return "custom";
}

inline std::string to_json(const SETTINGS &S)
{
  char text[256];
  snprintf(text, sizeof(text), "{\n  \"version\": 1,\n  \"preset\": \"%s\",\n  \"text\": %g,\n  \"scrollbar\": %g,\n  \"button\": %g,\n  \"spacing\": %g\n}\n",
           S.PRESET.c_str(), (double)S.TEXT, (double)S.SCROLLBAR, (double)S.BUTTON, (double)S.SPACING);
  return text;
}

namespace detail
{
// The value of a key of a flat JSON object: Number gets a number, Word gets a string.  False if the key is not there (or is not that kind).
inline bool find_value(const std::string &Text, const char *Key, double *Number, std::string *Word)
{
  const std::string quoted = std::string("\"") + Key + "\"";
  size_t at = Text.find(quoted);
  while (at != std::string::npos)
  {
    size_t i = at + quoted.size();
    while (i < Text.size() && (Text[i] == ' ' || Text[i] == '\t' || Text[i] == '\r' || Text[i] == '\n'))
    {
      i++;
    }
    if (i < Text.size() && Text[i] == ':')
    {
      i++;
      while (i < Text.size() && (Text[i] == ' ' || Text[i] == '\t' || Text[i] == '\r' || Text[i] == '\n'))
      {
        i++;
      }
      if (Word != nullptr && i < Text.size() && Text[i] == '"')
      {
        const size_t end = Text.find('"', i + 1);
        if (end == std::string::npos)
        {
          return false;
        }
        *Word = Text.substr(i + 1, end - i - 1);
        return true;
      }
      if (Number != nullptr && i < Text.size())
      {
        char *stop = nullptr;
        const double value = std::strtod(Text.c_str() + i, &stop);
        if (stop != Text.c_str() + i && std::isfinite(value))
        {
          *Number = value;
          return true;
        }
      }
      return false;
    }
    at = Text.find(quoted, at + 1);
  }
  return false;
}
}

// The settings in a JSON text.  False if it is not a JSON object (Out is then not touched); keys that are missing keep the preset's value.
inline bool from_json(const std::string &Text, SETTINGS &Out)
{
  size_t first = Text.find_first_not_of(" \t\r\n");
  const size_t last = Text.find_last_not_of(" \t\r\n");
  if (first == std::string::npos || Text[first] != '{' || Text[last] != '}')
  {
    return false;
  }
  std::string name;
  SETTINGS s = platform_default();
  if (detail::find_value(Text, "preset", nullptr, &name))
  {
    s = preset(name);
    s.PRESET = (name == "mouse" || name == "touch") ? name : "custom";
  }
  double number = 0.0;
  if (detail::find_value(Text, "text", &number, nullptr)) s.TEXT = (float)number;
  if (detail::find_value(Text, "scrollbar", &number, nullptr)) s.SCROLLBAR = (float)number;
  if (detail::find_value(Text, "button", &number, nullptr)) s.BUTTON = (float)number;
  if (detail::find_value(Text, "spacing", &number, nullptr)) s.SPACING = (float)number;
  Out = clamped(s);
  return true;
}

// Where the file is: with the radial menu's, in $XDG_CONFIG_HOME/imterm (or ~/.config/imterm); on Windows in %APPDATA%\imterm.  Empty: nowhere.
inline std::string settings_dir()
{
#ifdef _WIN32
  const char *app_data = getenv("APPDATA");
  if (app_data != nullptr && *app_data != '\0')
  {
    return std::string(app_data) + "\\imterm";
  }
#else
  const char *config = getenv("XDG_CONFIG_HOME");
  const char *home = getenv("HOME");
  if (config != nullptr && *config != '\0')
  {
    return std::string(config) + "/imterm";
  }
  if (home != nullptr && *home != '\0')
  {
    return std::string(home) + "/.config/imterm";
  }
#endif
  return "";
}

inline std::string settings_path()
{
  const std::string dir = settings_dir();
  if (dir.empty())
  {
    return "";
  }
#ifdef _WIN32
  return dir + "\\settings.json";
#else
  return dir + "/settings.json";
#endif
}

// The file read: Out is what it says, or the platform's default if there is no file or it cannot be read.  True only if a file was read.
inline bool load(const std::string &Path, SETTINGS &Out)
{
  Out = platform_default();
  if (Path.empty())
  {
    return false;
  }
  std::ifstream file(Path, std::ios::binary);
  if (!file)
  {
    return false;
  }
  const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
  if (text.size() > 65536)
  {
    return false;
  }
  SETTINGS read;
  if (from_json(text, read) == false)
  {
    return false;
  }
  Out = read;
  return true;
}

// Written whole to a temporary file and then renamed, so that a power cut mid-save leaves the old file.  False (with Why) if it failed.
inline bool save(const std::string &Path, const SETTINGS &S, std::string *Why = nullptr)
{
  if (Path.empty())
  {
    if (Why != nullptr) *Why = "no place to keep it";
    return false;
  }
  std::error_code error;
  const std::filesystem::path path(Path);
  if (path.has_parent_path())
  {
    std::filesystem::create_directories(path.parent_path(), error);
  }
  const std::string temporary = Path + ".tmp";
  {
    std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
    if (!file)
    {
      if (Why != nullptr) *Why = "could not write " + temporary;
      return false;
    }
    file << to_json(clamped(S));
    file.flush();
    if (!file)
    {
      if (Why != nullptr) *Why = "could not write " + temporary;
      return false;
    }
  }
  std::filesystem::rename(temporary, path, error);
  if (error)
  {
    std::filesystem::remove(temporary, error);
    if (Why != nullptr) *Why = "could not replace " + Path;
    return false;
  }
  return true;
}

}   // namespace imterm_settings

#endif
