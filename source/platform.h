// ***************************************************************************************
//  imterm : platform.h
//
//  What differs between the systems imterm runs on, in the few places that are not the terminal's own code (terminal_posix.inc and
//  terminal_win.inc are that).  Windows: pid_t, and the includes that must come before anything that uses "using namespace std".
// ***************************************************************************************

#ifndef IMTERM_PLATFORM_H
#define IMTERM_PLATFORM_H

#include <sys/types.h>

#ifdef _WIN32
// windows.h, kept small: the full one defines "byte", which clashes with std::byte under "using namespace std", and min and max.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#if !defined(__MINGW32__)
using pid_t = int;                      // Visual C++ has no pid_t: a Windows process id
#endif
#endif

#endif
