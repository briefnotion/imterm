// The ImGui layer, the host's half (see imterm_remote/imterm_wire.h for the format and what the app's half is).
//
//  An app running in a console sends what its ImGui would draw, as strings the terminal engine passes on (ESC P type i data ST).  This
//  holds what came of them: the latest frame, the textures it needs, and whether an app is showing.  No ImGui here, nothing of the screen's:
//  the widget reads the frame and draws it.
//
//  Threads:  push() is called by the terminal's reader thread from inside the engine, with the screen locked: it copies the string and
//  returns, no work.  process() and tick() are the reader thread's too, outside that lock: they decode and check.  Everything else is the
//  drawing thread's, which only takes the finished frame (a pointer) and the texture work waiting; it never waits for the decoding.
//
//  What an app asks is checked before any of it is used (counts, indices, sizes, textures): a frame that is wrong is dropped, and so is an
//  app that sends nothing but those.
#ifndef IMGUI_LAYER_H
#define IMGUI_LAYER_H

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include "platform.h"                 // pid_t (Windows has none)
#include <unordered_map>
#include <vector>

#include "imterm_wire.h"

class IMGUI_LAYER
{
  public:

  // Work for the drawing thread: textures (they are made where the graphics are, which is not here).
  struct TEXTURE_OP
  {
    enum class KIND_OF { CREATE, UPDATE, FREE };
    KIND_OF KIND = KIND_OF::CREATE;
    uint32_t ID = 0;
    int W = 0;                      // CREATE: the size of the texture.  UPDATE: the size of the rectangle.
    int H = 0;
    int X = 0;                      // UPDATE
    int Y = 0;
    std::vector<uint8_t> PIXELS;    // UPDATE: RGBA, W x H
  };

  // How long an app may be silent before it is taken for gone, and how many wrong frames in a row it may send.
  static constexpr std::chrono::milliseconds SILENCE {5000};
  static constexpr int MAX_REJECTED_IN_A_ROW = 10;
  static constexpr size_t MAX_PENDING_BYTES = 64u << 20;     // strings and texture work waiting to be taken

  // ----- The reader thread's

  // A string came from the engine.  Copies it; never works.
  void push(int Type, std::string_view Base64);

  // Decode and check what has come.  Shell: the process of the console's shell (a program that says it runs here is checked against it).
  // What it gives back is for the app, to be written to the terminal (a request to send everything again, for an app that is not shown).
  std::string process(pid_t Shell);

  // Is the app still there?  (Called now and then, whether or not anything came.)
  void tick(std::chrono::steady_clock::time_point Now);

  // ----- The drawing thread's, and anyone's

  bool active() const { return ACTIVE.load(); }

  // Is there an app to tell things to?  From its hello until it ends (bye, gone, silent, or let go of by the user), whether or not a frame
  //  has come.  Anything sent when there is none is not read by anyone: the tty echoes it at the prompt and the shell takes it as typing.
  bool listening() const { return PRESENT.load() && IGNORING.load() == false; }

  // Has an app's frame come in the last Within milliseconds?  The screen then draws as fast as its refresh, so that an app that animates
  //  is not held to the idle rate (an app that has nothing to draw sends no frames, and the screen goes back to sleep).
  bool streaming(std::chrono::steady_clock::time_point Now, int Within = 300) const
  {
    const int64_t at = LAST_SHOWN_MS.load();
    return ACTIVE.load() && at != 0 &&
           std::chrono::duration_cast<std::chrono::milliseconds>(Now.time_since_epoch()).count() - at <= Within;
  }

  // The newest frame (nullptr: none).  The frame is not changed once it is published.
  std::shared_ptr<const imterm_wire::FRAME> frame() const;

  // The texture work waiting, in order.  Apply all of it before drawing the frame.
  std::vector<TEXTURE_OP> take_texture_ops();

  // What the app said in its hello: whether it takes vertical drags itself.
  bool claims_vertical() const { return CLAIMS_VERTICAL.load(); }

  // Whether the app takes the console's theme (imterm_theme.h): if not, the console recolours what it draws in corpo mode.
  bool themed() const { return THEMED.load(); }

  // The user's way out: the app is let go of (what it sends is ignored until it says hello again).
  void leave();

  // The handles the host made for the textures (what the drawing thread asked for), by the app's id.  The drawing thread's alone.
  std::unordered_map<uint32_t, uint64_t> HANDLES;

  // Counts the apps that said hello: a new one has to be told how big its window is.
  std::atomic<uint32_t> GENERATION {0};

  // What the drawing thread knows of the pointer and the size, for the events it sends to the app.  The drawing thread's alone.
  struct POINTER_STATE
  {
    int BUTTONS = 0;                // the buttons the app was told are down (bits: 1 left, 2 right, 4 middle)
    bool RELEASE_DUE = false;       // a tap was told as a press: its release follows a moment later
    unsigned long RELEASE_AT = 0;   // when (program time, ms), and where
    int RELEASE_X = 0;
    int RELEASE_Y = 0;
    bool INSIDE = false;            // the app was told where the pointer is
    int X = -1;
    int Y = -1;
    uint32_t TOLD_GENERATION = 0;   // the size the app was last told, and for which app
    int TOLD_W = 0;
    int TOLD_H = 0;
    int TOLD_CELL_W = 0;
    int TOLD_CELL_H = 0;
    std::chrono::steady_clock::time_point TOLD_THEME_AT{};   // when (a theme changes every frame while the colours fade: not that often)
    uint32_t TOLD_THEME_GENERATION = 0;   // the theme the app was last told, and for which app
    uint32_t TOLD_THEME_ID = 0;
  };
  POINTER_STATE POINTER;

  // How many frames were taken and how many dropped, for tests and the curious.
  std::atomic<uint64_t> FRAMES_SHOWN {0};
  std::atomic<int64_t> LAST_SHOWN_MS {0};         // when the last frame was published (steady clock, milliseconds)
  std::atomic<uint64_t> FRAMES_DROPPED {0};

  private:

  struct ENTRY
  {
    int TYPE = 0;
    std::string DATA;
  };

  std::mutex PENDING_MUTEX;
  std::deque<ENTRY> PENDING;
  size_t PENDING_BYTES = 0;

  mutable std::mutex STATE_MUTEX;     // the frame, the texture work, what is alive
  std::shared_ptr<const imterm_wire::FRAME> LATEST;
  std::vector<TEXTURE_OP> OPS;
  size_t OPS_BYTES = 0;
  std::map<uint32_t, std::pair<uint32_t, uint32_t>> LIVE;     // texture id: its size
  size_t LIVE_BYTES = 0;

  std::atomic<bool> ACTIVE {false};
  std::atomic<bool> PRESENT {false};                          // an app has said hello and has not ended (see listening())
  std::atomic<bool> CLAIMS_VERTICAL {false};
  std::atomic<bool> THEMED {false};
  std::atomic<bool> IGNORING {false};                         // the user let go of the app: nothing it sends counts until a hello
  std::chrono::steady_clock::time_point LAST_HEARD = std::chrono::steady_clock::now();
  std::atomic<pid_t> APP_PID {-1};                            // the app, when it runs on this machine and in this console
  std::atomic<int> REJECTED {0};
  std::string REPLY;                                          // for the app (the reader thread's)
  std::chrono::steady_clock::time_point LAST_ASKED = std::chrono::steady_clock::now() - std::chrono::seconds(10);

  void handle(const ENTRY &Entry, pid_t Shell);
  bool handle_frame(const std::vector<uint8_t> &Bytes);
  bool handle_texture(const std::vector<uint8_t> &Bytes);
  void handle_texture_free(const std::vector<uint8_t> &Bytes);
  void handle_hello(const std::vector<uint8_t> &Bytes, pid_t Shell);
  void end_locked();                                          // call with STATE_MUTEX held
  void end();
  void rejected();
};

#endif
