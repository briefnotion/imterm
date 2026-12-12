// Draws a few shapes in an imterm console through the ImGui layer (imterm_remote/imterm_wire.h), with no ImGui in the program: a way to see
//  that the console receives, checks and draws a frame.  Then it sends a heartbeat each second, and says bye.
//
//      imterm_layer_send [seconds]            (10 if none)
//
//  Built by hand:   g++ -std=c++17 -I imterm_remote tools/imterm_layer_send.cpp -o imterm_layer_send
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <chrono>
#include <unistd.h>

#include "imterm_wire.h"

using namespace imterm_wire;

static uint32_t rgba(int r, int g, int b, int a = 255) { return (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | ((uint32_t)a << 24); }

int main(int argc, char **argv)
{
  const int seconds = argc > 1 ? std::atoi(argv[1]) : 10;
  if (std::getenv("IMTERM_IMGUI") == nullptr)
  {
    std::fprintf(stderr, "Not in an imterm console (IMTERM_IMGUI is not set).\n");
    return 1;
  }

  FRAME frame;
  frame.NUMBER = 1;
  frame.WIDTH = 800;
  frame.HEIGHT = 480;
  frame.CLEAR = rgba(10, 14, 30);

  auto rectangle = [&](float X0, float Y0, float X1, float Y1, uint32_t Color)
  {
    const uint32_t first = (uint32_t)frame.VERTICES.size();
    frame.VERTICES.push_back({X0, Y0, 0.5f, 0.5f, Color});
    frame.VERTICES.push_back({X1, Y0, 0.5f, 0.5f, Color});
    frame.VERTICES.push_back({X1, Y1, 0.5f, 0.5f, Color});
    frame.VERTICES.push_back({X0, Y1, 0.5f, 0.5f, Color});
    for (uint32_t i : {0u, 1u, 2u, 0u, 2u, 3u})
    {
      frame.INDICES.push_back(first + i);
    }
  };

  // One command, so one clip rectangle: the whole of it.
  COMMAND all;
  all.CLIP[0] = 0;
  all.CLIP[1] = 0;
  all.CLIP[2] = 800;
  all.CLIP[3] = 480;
  all.TEXTURE = 1;
  all.INDEX_FIRST = 0;
  all.VERTEX_FIRST = 0;

  rectangle(20, 20, 220, 120, rgba(220, 40, 40));
  rectangle(240, 20, 440, 120, rgba(40, 200, 80));
  rectangle(460, 20, 660, 120, rgba(60, 100, 240));
  // A triangle with a colour at each corner (ImGui blends them).
  {
    const uint32_t first = (uint32_t)frame.VERTICES.size();
    frame.VERTICES.push_back({120, 160, 0.5f, 0.5f, rgba(255, 0, 0)});
    frame.VERTICES.push_back({20, 300, 0.5f, 0.5f, rgba(0, 255, 0)});
    frame.VERTICES.push_back({220, 300, 0.5f, 0.5f, rgba(0, 0, 255)});
    for (uint32_t i : {0u, 1u, 2u})
    {
      frame.INDICES.push_back(first + i);
    }
  }
  // Half see-through, over the others.
  rectangle(180, 60, 520, 260, rgba(255, 255, 255, 90));
  all.INDEX_COUNT = (uint32_t)frame.INDICES.size();
  all.VERTEX_COUNT = (uint32_t)frame.VERTICES.size();
  frame.COMMANDS.push_back(all);

  // A second command, clipped to a small window: only the part inside shows.
  COMMAND clipped;
  clipped.CLIP[0] = 560;
  clipped.CLIP[1] = 200;
  clipped.CLIP[2] = 720;
  clipped.CLIP[3] = 320;
  clipped.TEXTURE = 1;
  clipped.INDEX_FIRST = all.INDEX_COUNT;
  clipped.VERTEX_FIRST = all.VERTEX_COUNT;
  rectangle(500, 150, 800, 450, rgba(250, 200, 20));
  clipped.INDEX_COUNT = 6;
  clipped.VERTEX_COUNT = 4;
  frame.COMMANDS.push_back(clipped);

  const uint8_t white[16] = {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255};
  std::string out = encode_hello((uint32_t)getpid(), FLAG_LOCAL) + encode_texture(1, 0, 2, 2, 0, 0, 2, 2, white) + encode_frame(frame);
  std::fwrite(out.data(), 1, out.size(), stdout);
  std::fflush(stdout);

  for (int i = 0; i < seconds; i++)
  {
    std::this_thread::sleep_for(std::chrono::seconds(1));
    const std::string beat = encode_heartbeat();
    std::fwrite(beat.data(), 1, beat.size(), stdout);
    std::fflush(stdout);
  }

  const std::string bye = encode_bye();
  std::fwrite(bye.data(), 1, bye.size(), stdout);
  std::fflush(stdout);
  return 0;
}
