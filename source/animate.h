// Animation: a number that moves from where it is to a new value over a set time.  For anything that slides, grows or fades:
//  a position left and right is one of these, up and down another.  Header only, no ImGui, nothing of the terminal's: to use it,
//  include it.
//
//    ANIMATE_VALUE SLIDE;
//    SLIDE.set(0.0f);                               // start here, no movement
//    SLIDE.move_to(now_ms, 1.0f, 1000.0f);          // go to 1.0, taking a second
//    float place = SLIDE.value(now_ms);             // each frame: where it is now
//
//  The place is worked out from the clock alone, not counted frame by frame: a slow or stuttering system draws fewer frames of the
//  movement, and it still ends on time.  The program has to keep drawing while is_moving() is true.

#ifndef ANIMATE_H
#define ANIMATE_H

#include <cmath>

class ANIMATE_VALUE
{
  public:

  enum class CURVE
  {
    WHOOSH,       // fast at first, slowing to a stop (cubic ease out, as vtmux)
    LINEAR,       // the same speed all the way
  };

  // Be at Value now, not moving.
  void set(float Value)
  {
    FROM = Value;
    TO = Value;
    DURATION = 0.0f;
  }

  // Go to Target in Duration_ms, from wherever it is now (a movement under way carries on from there).
  void move_to(unsigned long Time, float Target, float Duration_ms, CURVE Curve = CURVE::WHOOSH)
  {
    FROM = value(Time);
    TO = Target;
    START = Time;
    DURATION = Duration_ms;
    SHAPE = Curve;
  }

  // Where it is at Time (milliseconds, from the same clock as move_to's).
  float value(unsigned long Time) const
  {
    if (is_moving(Time) == false)
    {
      return TO;
    }

    float part = (float)(Time - START) / DURATION;      // how much of the time has passed, 0 to 1
    if (SHAPE == CURVE::WHOOSH)
    {
      const float left = 1.0f - part;
      part = 1.0f - left * left * left;                 // how much of the way that is
    }
    return std::lerp(FROM, TO, part);
  }

  bool is_moving(unsigned long Time) const
  {
    return (float)(Time - START) < DURATION;
  }

  float target() const
  {
    return TO;
  }

  private:
  float         FROM = 0.0f;
  float         TO = 0.0f;
  unsigned long START = 0;
  float         DURATION = 0.0f;
  CURVE         SHAPE = CURVE::WHOOSH;
};

#endif
