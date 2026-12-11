// Gestures: one pointer (a mouse's button, or a finger on a touch screen, which arrives as the left button) sorted into what was
//  meant by it.  Header only, no ImGui, nothing of the terminal's.  Fed once a frame with the time, whether the button is down and
//  where the pointer is, it adds what happened to a list:
//
//    TAP          down and up again, without moving
//    LONG_PRESS   held still (reported while still held; nothing more comes of that press)
//    SWIPE        a quick flick: far enough, mostly one way, and let go soon.  Direction says which way.
//    DRAG_BEGIN, DRAG_MOVE, DRAG_END      any other movement with the button down.  DRAG_BEGIN is where the press was.
//
//  A press that moves is not called a drag until it is too late to be a swipe (SWIPE_MS), so nothing acts on the start of a swipe.
//  The times are the clock's: on a system running slow, a held finger is still a long press.

#ifndef GESTURE_H
#define GESTURE_H

#include <cmath>
#include <vector>

class POINTER_GESTURE
{
  public:

  enum class KIND { TAP, LONG_PRESS, SWIPE, DRAG_BEGIN, DRAG_MOVE, DRAG_END };
  enum class DIRECTION { NONE, LEFT, RIGHT, UP, DOWN };

  struct EVENT
  {
    KIND      WHAT;
    float     X;
    float     Y;
    DIRECTION WAY;        // (SWIPE only)
  };

  // How it tells them apart.  Distances in pixels.  (For a touch screen: tune these.)
  float         STILL = 10.0f;              // movement under this is not movement: a finger is never quite still
  unsigned long LONG_PRESS_MS = 500;
  unsigned long SWIPE_MS = 250;             // a swipe is over within this
  float         SWIPE_DISTANCE = 80.0f;     // and goes at least this far

  // Once a frame.  Down: the button is held, having been pressed where it counts.
  void update(unsigned long Time, bool Down, float X, float Y, std::vector<EVENT> &Events)
  {
    if (STATE == STATE_UP)
    {
      if (Down)
      {
        STATE = STATE_UNDECIDED;
        MOVED = false;
        START_TIME = Time;
        START_X = LAST_X = X;
        START_Y = LAST_Y = Y;
      }
      return;
    }

    const unsigned long held = Time - START_TIME;
    const bool moved_this_frame = X != LAST_X || Y != LAST_Y;
    LAST_X = X;
    LAST_Y = Y;
    if (std::fabs(X - START_X) > STILL || std::fabs(Y - START_Y) > STILL)
    {
      MOVED = true;
    }

    if (STATE == STATE_UNDECIDED)
    {
      if (MOVED == false)
      {
        if (held >= LONG_PRESS_MS)
        {
          add(Events, KIND::LONG_PRESS, START_X, START_Y);
          STATE = STATE_SPENT;
        }
        else if (Down == false)
        {
          add(Events, KIND::TAP, START_X, START_Y);
        }
      }
      else if (Down == false)
      {
        const DIRECTION way = flick(X - START_X, Y - START_Y);
        if (held < SWIPE_MS && way != DIRECTION::NONE)
        {
          add(Events, KIND::SWIPE, X, Y, way);
        }
        else
        {
          add(Events, KIND::DRAG_BEGIN, START_X, START_Y);
          add(Events, KIND::DRAG_END, X, Y);
        }
      }
      else if (held >= SWIPE_MS)
      {
        add(Events, KIND::DRAG_BEGIN, START_X, START_Y);
        add(Events, KIND::DRAG_MOVE, X, Y);
        STATE = STATE_DRAGGING;
      }
    }
    else if (STATE == STATE_DRAGGING)
    {
      if (Down == false)
      {
        add(Events, KIND::DRAG_END, X, Y);
      }
      else if (moved_this_frame)
      {
        add(Events, KIND::DRAG_MOVE, X, Y);
      }
    }

    if (Down == false)
    {
      STATE = STATE_UP;
    }
  }

  // Forget a press under way.
  void cancel()
  {
    if (STATE != STATE_UP)
    {
      STATE = STATE_SPENT;
    }
  }

  private:

  enum { STATE_UP, STATE_UNDECIDED, STATE_DRAGGING, STATE_SPENT } STATE = STATE_UP;
  bool          MOVED = false;
  unsigned long START_TIME = 0;
  float         START_X = 0.0f;
  float         START_Y = 0.0f;
  float         LAST_X = 0.0f;
  float         LAST_Y = 0.0f;

  // Which way, if it went far enough and mostly one way (half again as far along as across).
  DIRECTION flick(float Dx, float Dy) const
  {
    const float along = std::fabs(Dx);
    const float up = std::fabs(Dy);
    if (along >= SWIPE_DISTANCE && along >= up * 1.5f)
    {
      return Dx < 0.0f ? DIRECTION::LEFT : DIRECTION::RIGHT;
    }
    if (up >= SWIPE_DISTANCE && up >= along * 1.5f)
    {
      return Dy < 0.0f ? DIRECTION::UP : DIRECTION::DOWN;
    }
    return DIRECTION::NONE;
  }

  static void add(std::vector<EVENT> &Events, KIND What, float X, float Y, DIRECTION Way = DIRECTION::NONE)
  {
    Events.push_back({What, X, Y, Way});
  }
};

#endif
