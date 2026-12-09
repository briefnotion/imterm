// imterm: the screen helper the terminal widget uses (from rasfled's screen4_helper).
#ifndef SCREEN4_HELPER_H
#define SCREEN4_HELPER_H

#include "imgui.h"

// Colors the widgets pass along (rasfled's color numbers; imterm draws its buttons plain).
#define RAS_RED   3
#define RAS_BLUE  8

// Must be called before other drawing is done.
// X, Y = starting position, Z, W = size of what is left.
ImVec4 get_working_area();

#endif
