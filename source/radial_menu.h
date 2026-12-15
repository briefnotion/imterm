// A radial menu: items in a ring round the place that was pressed.  Held down, moved onto an item and let go: that one is chosen.
//  It knows nothing of the terminal or of rasfled: it is given a list of items, told every frame where the pointer is and whether
//  it is still held, and gives back the ID of what was chosen.
//
//    RADIAL_MENU MENU;
//    MENU.open({{"Copy", MY_COPY}, {"Paste", MY_PASTE}}, pointer, area_min, area_max);          // while the button is held
//    const int chosen = MENU.update(pointer, held);                                            // every frame while is_open()
//    MENU.draw(ImGui::GetForegroundDrawList(), style);                                         // and this
//
//  Rings stack: an item may have items of its own.  While it is under the pointer they are shown on the next ring out, next to it,
//  and so on as deep as the list goes.  Only an item without items of its own can be chosen.
//
//  Let go in the middle, on a disabled item, or without having moved: nothing is chosen, and the menu is gone.
//
//  The more items in a ring, the wider it goes round, so each stays about a finger wide.
//
//  Where the rings are drawn is the hand's (HANDED): the hand that holds the press covers what is under and beside it, so nothing is put
//  there.  RIGHT leaves the lower right empty (the rings use the other three quarters), LEFT the lower left, BOTH the whole lower half
//  (a ring of the upper half only, which can be pressed at the bottom edge of the area), ALL is a ring all the way round.
//
//  Let go on an item that has items of its own and the menu stays up, for taps: the finger is up already, so a tap on an item
//  chooses it (or opens its ring), a tap in the middle goes back a ring (the last one closes the menu), and a tap outside the
//  rings closes it.  sticky() says the menu is in this state.

#ifndef RADIAL_MENU_H
#define RADIAL_MENU_H

#include <string>
#include <vector>

#include "imgui.h"

struct RADIAL_ITEM
{
  std::string LABEL;
  int ID = 0;                           // What choosing it gives back (not 0).
  bool ENABLED = true;                  // (false: drawn faint, and cannot be chosen)
  std::vector<RADIAL_ITEM> ITEMS = {};  // Its own items, for the next ring out.
};

// The colors, from whoever draws it.
struct RADIAL_STYLE
{
  ImU32 ITEM;
  ImU32 UNDER;                          // The one under the pointer, and the ones that led to it.
  ImU32 DISABLED;
  ImU32 EDGE;
  ImU32 TEXT;
  ImU32 TEXT_DISABLED;
};

class RADIAL_MENU
{
  public:

  // Sizes in pixels.  (The width of a ring is a finger's: rasfled's SIZE_BUTTON.)
  float HOLE = 30.0f;                   // The radius of the empty middle.
  float WIDTH = 75.0f;                  // How wide each ring is.
  float STILL = 12.0f;                  // The pointer must have moved this far before anything is under it.

  enum class HAND { ALL, RIGHT, LEFT, BOTH };
  HAND HANDED = HAND::ALL;              // (set before open)

  // Press: where the button is held.  The menu is put round it, moved in from the edges of the area if it would not fit.
  void open(std::vector<RADIAL_ITEM> Items, ImVec2 Press, ImVec2 Area_Min, ImVec2 Area_Max);
  bool is_open() const { return OPEN; }
  void close() { OPEN = false; STICKY = false; }
  bool sticky() const { return OPEN && STICKY; }

  // Every frame while it is open.  The ID chosen, in the frame the button is let go; otherwise 0.
  int update(ImVec2 Pointer, bool Held);

  void draw(ImDrawList *List, const RADIAL_STYLE &Style) const;

  ImVec2 middle() const { return MIDDLE; }
  // What is under the pointer, ring by ring from the inside: the place of each in its list.  Empty: nothing.
  const std::vector<int>& path() const { return PATH; }
  // The middle of the place of the item at the end of this path.
  ImVec2 spot(const std::vector<int> &Path) const;

  private:

  // Where the items of one ring lie: the first starts at START (radians, clockwise from the right, as the screen has it) and each
  //  takes SPAN.
  struct ARC
  {
    const std::vector<RADIAL_ITEM> *ITEMS = nullptr;
    float START = 0.0f;
    float SPAN = 0.0f;
    float INNER = 0.0f;                 // Where the ring lies, as radii.
    float OUTER = 0.0f;
  };

  std::vector<RADIAL_ITEM> ITEMS;
  std::vector<int> PATH;
  ImVec2 PRESS = ImVec2(0.0f, 0.0f);
  ImVec2 MIDDLE = ImVec2(0.0f, 0.0f);
  bool OPEN = false;
  bool MOVED = false;
  bool STICKY = false;                  // Up for taps (see above).
  bool WAS_HELD = false;                // (sticky) a finger is down.
  std::vector<int> HOVER;               // (sticky) what is under a finger that is down.

  // Where the rings may be, as radians clockwise from the right as the screen has it: from Start, Total round (a whole turn for ALL).
  void allowed(float &Start, float &Total) const;

  // The ring Level (0: the inner one) as the items of Path lead to it.  ITEMS is nullptr if there is none.
  ARC arc(const std::vector<int> &Path, int Level) const;
  // Which item of the arc lies at this angle, -1 if none.
  static int item_at(const ARC &Arc, float Angle);
  std::vector<int> under(ImVec2 Pointer) const;
  // How far out the rings can reach, whatever is opened.  (Path: scratch.)
  float far(std::vector<int> &Path) const;
  int tap(ImVec2 Pointer, bool Held);
};

#endif
