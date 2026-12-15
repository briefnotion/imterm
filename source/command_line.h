// ***************************************************************************************
//  imterm : command_line.h   What imterm is told when it is started.
//
//    imterm [--title TEXT] [--hold] [--right-handed | --left-handed | --both-handed | --no-touch] [--no-sixel] [--] [program [arguments...]]
//
//  With a program, the first console runs it instead of the shell (consoles opened later with "+" are shells as before), and the
//  window closes when it ends.  --hold keeps the console, with what the program said, when it ends with an error, until a key is
//  pressed (so a failed ssh can be read).  --title is the window's title.  This is what a desktop shortcut carries: see
//  tools/make_shortcut.ps1.  The long press menu is drawn where the hand that holds the press does not cover it: --right-handed (the
//  default) leaves the lower right empty, --left-handed the lower left, --both-handed the whole lower half; --no-touch has no long press
//  menu at all.  Sixel pictures are shown unless --no-sixel (then programs that can draw ReGIS or text only are left to those).  Header
//  only, so the tests can use it.
// ***************************************************************************************

#ifndef IMTERM_COMMAND_LINE_H
#define IMTERM_COMMAND_LINE_H

#include <string>
#include <vector>

struct COMMAND_LINE
{
  std::string TITLE = "imterm";
  bool HOLD = false;
  enum class HAND { RIGHT, LEFT, BOTH };
  HAND HANDED = HAND::RIGHT;
  bool NO_TOUCH = false;                    // no long press menu
  bool NO_SIXEL = false;                    // no Sixel pictures
  bool HELP = false;
  std::string PROBLEM;                      // not empty: the arguments were not understood
  std::vector<std::string> COMMAND;       // empty: run the shell

  // Args are the arguments after the program's own name.
  static COMMAND_LINE parse(const std::vector<std::string> &Args)
  {
    COMMAND_LINE result;
    bool hand_given = false;
    size_t i = 0;
    for (; i < Args.size(); i++)
    {
      const std::string &arg = Args[i];
      if (arg == "--")
      {
        i++;
        break;
      }
      if (arg == "--help" || arg == "-h" || arg == "/?")
      {
        result.HELP = true;
      }
      else if (arg == "--hold")
      {
        result.HOLD = true;
      }
      else if (arg == "--right-handed" || arg == "--left-handed" || arg == "--both-handed")
      {
        const HAND wanted = arg == "--right-handed" ? HAND::RIGHT : (arg == "--left-handed" ? HAND::LEFT : HAND::BOTH);
        if (hand_given && wanted != result.HANDED)
        {
          result.PROBLEM = "choose one of --right-handed, --left-handed and --both-handed";
          return result;
        }
        result.HANDED = wanted;
        hand_given = true;
      }
      else if (arg == "--no-sixel")
      {
        result.NO_SIXEL = true;
      }
      else if (arg == "--no-touch")
      {
        result.NO_TOUCH = true;
      }
      else if (arg == "--title")
      {
        if (i + 1 >= Args.size())
        {
          result.PROBLEM = "--title needs a text";
          return result;
        }
        result.TITLE = Args[++i];
      }
      else if (arg.size() > 1 && arg[0] == '-')
      {
        result.PROBLEM = "unknown option " + arg;
        return result;
      }
      else
      {
        break;                            // the program: everything from here is its command line
      }
    }
    for (; i < Args.size(); i++)
    {
      result.COMMAND.push_back(Args[i]);
    }
    return result;
  }

  static const char *usage()
  {
    return "usage: imterm [--title TEXT] [--hold] [--right-handed | --left-handed | --both-handed | --no-touch] [--no-sixel] [--] [program [arguments...]]\n"
           "  program     run it in the first console instead of the shell; the window closes when it ends\n"
           "  --hold      if the program ends with an error, keep the console (and what it said) until a key is pressed\n"
           "  --title     the window's title\n"
           "  --right-handed  the long press menu leaves the lower right empty, where a right hand covers it (the default)\n"
           "  --left-handed   the menu leaves the lower left empty\n"
           "  --both-handed   the menu is drawn in the upper half only\n"
           "  --no-touch      no long press menu at all (a long press is only a press held)\n"
           "  --no-sixel      do not show Sixel pictures (programs are told the terminal cannot)\n"
           "  example:    imterm --hold --title \"Demo\" ssh -t me@linuxbox ./imgui_demo\n";
  }
};

#endif
