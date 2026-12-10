// imterm: the parts of rasfled's screen4_helper that the terminal uses.
//
//  Everything from NEO_COLOR_PROPERTIES down to the end of COLOR_COMBOS, and the RAS_ color numbers, are COPIED FROM RASFLED2 UNCHANGED
//  (source/screen4_helper.h).  Do not edit them here: change them in rasfled and copy again.  CRGB is a small stand-in for the one in
//  rasfled's LEDstuff, holding just what the color classes use.
#ifndef SCREEN4_HELPER_H
#define SCREEN4_HELPER_H

#include <vector>

#include "imgui.h"

using std::vector;

// The color numbers.
#define RAS_CUSTOM     -1
#define RAS_BLACK       0
#define RAS_WHITE       1
#define RAS_GREY        2
#define RAS_RED         3
#define RAS_ORANGE      4
#define RAS_YELLOW      5
#define RAS_GREEN       6
#define RAS_CYAN        7
#define RAS_BLUE        8
#define RAS_PURPLE      9
#define RAS_PINK        10
#define RAS_MONOCHROME  11

// Stand-in for rasfled's LEDstuff CRGB.
class CRGB
{
  public:
  char r = 0;
  char g = 0;
  char b = 0;

  CRGB() {}
  CRGB(char R, char G, char B) : r(R), g(G), b(B) {}
  bool operator== (CRGB color) { return r == color.r && g == color.g && b == color.b; }
  CRGB brightness(float Multiplier)
  {
    return CRGB((char)(int)((float)r * Multiplier), (char)(int)((float)g * Multiplier), (char)(int)((float)b * Multiplier));
  }
};

// Must be called before other drawing is done.
// X, Y = starting position, Z, W = size of what is left.
ImVec4 get_working_area();

bool vector4_is_same(ImVec4 V1, ImVec4 V2);

CRGB convert_imvec4_to_crgb(ImVec4 Vec4);

// ---------------------------------------------------------------------------------------
// From rasfled2, unchanged, to the end of the file.

class NEO_COLOR_PROPERTIES
{
  public:

  float DURATION = 2000.0f;
};

class NEO_COLOR
{
  private:
  ImVec4 CURRENT_COLOR =  ImVec4(0.0f, 1.0f, 0.0f, 1.0f);
  ImVec4 NEW_COLOR =      ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
  ImVec4 PREV_COLOR =     ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
  
  float CURRENT_TIME_PREV = 0.0f;
  float CURRENT_TIME = 0.00001f;
  float START_TIME = 0.00001f;

  bool NEEDS_CALC = true;

  void set_frame_time(unsigned long Time);
  ImColor calc_transition();
  bool reset_to_new_color(unsigned long Time, ImVec4 Color);

  public:
  NEO_COLOR_PROPERTIES PROPS;

  bool is_changing();
  // Called after color or set color:
  //  Returns true if a color value returned will 
  //  be or is different from the previous time called.

  void set_current_frame_time(unsigned long Time);
  // Sets the current time of the color varible.
  //  Necessary if only .color() will be called and 
  //  advantagous if called multiple times in the same
  //  time frame.

  ImColor color_jump(unsigned long Time, ImColor Start_Color, ImColor End_Color);
  // Sets color immediatly to Start color, then 
  //  returns to End_Color entered.  Will 
  //  return transition color over time defined in props if 
  //  the colors are different.

  ImColor color(unsigned long Time, ImColor Color);
  // Returns Color entered in parameter.  Will 
  //  return transition color over time defined in props if 
  //  the colors are different.

  ImColor color(unsigned long Time);
  // Returns Color enter in previous set_color. Will 
  //  return transition color over time defined in props if 
  //  the colors are different.
  //  set_color will need to be called before.

  ImColor color();
  // Returns Color enter in previous set_color. Will 
  //  return transition color over time defined in props if 
  //  the colors are different.
  //  set_current_frame_time will need to be called before.
  //  set_color will need to be called before.

  void set_color_jump(unsigned long Time, ImColor Start_Color, ImColor End_Color);
  // Sets Current Color to Start Color. 
  //  Sets Transition to End_Color for next color call.

  void set_color(unsigned long Time, ImColor Color); 
  // Enters color for next color call.
};

// ---------------------------------------------------------------------------------------

class NEO_COLOR_CRGB
{
  private:
  ImVec4 CURRENT_COLOR =  ImVec4(0.0f, 1.0f, 0.0f, 1.0f);
  ImVec4 NEW_COLOR =      ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
  ImVec4 PREV_COLOR =     ImVec4(0.0f, 0.0f, 0.0f, 1.0f);
  
  float CURRENT_TIME_PREV = 0.0f;
  float CURRENT_TIME = 0.0f;
  float START_TIME = 0.0f;

  bool NEEDS_CALC = true;

  void set_frame_time(unsigned long Time);
  CRGB calc_transition();
  bool reset_to_new_color(unsigned long Time, ImVec4 Color);

  public:
  NEO_COLOR_PROPERTIES PROPS;

  bool is_changing();
  // Called after color or set color:
  //  Returns true if a color value returned will 
  //  be or is different from the previous time called.

  void set_current_frame_time(unsigned long Time);
  // Sets the current time of the color varible.
  //  Necessary if only .color() will be called and 
  //  advantagous if called multiple times in the same
  //  time frame.

  CRGB color(unsigned long Time, CRGB Color);
  // Returns Color entered in parameter.  Will 
  //  return transition color over time defined in props if 
  //  the colors are different.
  
  CRGB color(unsigned long Time);
  // Returns Color enter in previous set_color. Will 
  //  return transition color over time defined in props if 
  //  the colors are different.
  //  set_color will need to be called before.

  CRGB color();
  // Returns Color enter in previous set_color. Will 
  //  return transition color over time defined in props if 
  //  the colors are different.
  //  set_current_frame_time will need to be called before.
  //  set_color will need to be called before.

  void set_color(unsigned long Time, CRGB Color); 
  // Enters color for next color call.
};

// ---------------------------------------------------------------------------------------

class COLOR_COMBO
{
  public:

  ImColor         TEXT;
  ImColor         BACKGROUND;
  ImColor         DIM;
  ImColor         STANDARD;
  ImColor         STANDARD_V;
  ImColor         HOVERED;
  ImColor         ACTIVE;
  CRGB            SIMPLE_RGB;

  void set_rgb(float R, float G, float B, float A, float Intensity);
  void set_rgb_v(float R, float G, float B, float A, float Intensity);
  void set_rgb_black();
};

// ---------------------------------------------------------------------------------------

class NEO_COLOR_COMBO
{
  public:

  NEO_COLOR       TEXT;
  NEO_COLOR       BACKGROUND;
  NEO_COLOR       DIM;
  NEO_COLOR       STANDARD;
  NEO_COLOR       STANDARD_V;
  NEO_COLOR       HOVERED;
  NEO_COLOR       ACTIVE;
  NEO_COLOR_CRGB  SIMPLE_RGB;

  void set_neo_rgb(unsigned long Time, COLOR_COMBO &Color_Combo);
};

// ---------------------------------------------------------------------------------------

class COLOR_COMBOS
{
  private:

  vector<COLOR_COMBO>     COLOR_COMBINATIONS;     // Color palates for standard
  vector<COLOR_COMBO>     COLOR_COMBINATIONS_V;   // Color palates for corpo mode
  vector<NEO_COLOR_COMBO> COLOR_COMBINATIONS_NEO; // Color palates for corpo mode

  ImVec4                  CUSTOM_COLOR_STORAGE; // Rembers the original custom color, to be 
                                                      //  changed when intensity changes.
  COLOR_COMBO             CUSTOM_COLOR_COMBO;

  bool ALREADY_INITIALIZED = false;

  int void_color_value = 3;
  int void_color_prev_value = 3;
  bool void_color = false;

  void set_neo_colors_with_color_change(unsigned long Time);

  public:

  void init_and_set_intensity(unsigned long Time, float Intensity);

  void set_neo_duration(float Duration);

  void set_frame_time(unsigned long);
  // For all colors, set the current frame time. 
  // Call first at start of new draw frame to eliminate the 
  //  need to transfer a new time stamp at every color request.

  COLOR_COMBO pure_color(int Color);
  COLOR_COMBO color(int Color);

  ImColor neo_color_TEXT(int Color);
  ImColor neo_color_BACKGROUND(int Color);
  ImColor neo_color_DIM(int Color);
  ImColor neo_color_STANDARD(int Color);
  ImColor neo_color_STANDARD_V(int Color);
  ImColor neo_color_HOVERED(int Color);
  ImColor neo_color_ACTIVE(int Color);
  CRGB neo_color_SIMPLE_RGB(int Color);
  
  bool neo_color_is_changing();

  bool void_color_v();
  void void_color_v_set(unsigned long Time, bool On_or_Off);
  void toggle_void_color(unsigned long Time);
  void void_color_set(unsigned long Time, int Color);
  void void_color_set(unsigned long Time, float R, float G, float B, float Intensity);

  int void_colr();
  //int custom_colr();
  int void_colr_prev();
};

#endif
