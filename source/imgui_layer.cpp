#include "imgui_layer.h"

#include <cerrno>
#include <cmath>
#include <csignal>
#include <cstring>
#ifndef _WIN32
#include <signal.h>
#include <unistd.h>
#endif

using namespace imterm_wire;

namespace
{

uint32_t read_u32(const std::vector<uint8_t> &Bytes, size_t At)
{
  uint32_t value = 0;
  std::memcpy(&value, Bytes.data() + At, 4);
  return value;
}

// The most a string of the layer holds once decoded (the engine's limit on the string is 8 MiB of base64).
constexpr size_t MAX_DECODED = 8u << 20;

}  // namespace

// ---------------------------------------------------------------------------------------------------------------------------------
// The reader thread: what comes in

void IMGUI_LAYER::push(int Type, std::string_view Base64)
{
  std::lock_guard<std::mutex> lock(PENDING_MUTEX);

  // Only the newest frame matters: a frame that nobody has looked at yet is replaced.
  if (Type == T_FRAME && PENDING.empty() == false && PENDING.back().TYPE == T_FRAME)
  {
    PENDING_BYTES -= PENDING.back().DATA.size();
    PENDING.pop_back();
  }

  if (PENDING_BYTES + Base64.size() > MAX_PENDING_BYTES)
  {
    if (Type == T_FRAME)
    {
      FRAMES_DROPPED++;
    }
    return;                                     // (nothing is taking it: the app is ahead of us)
  }

  PENDING.push_back(ENTRY{Type, std::string(Base64)});
  PENDING_BYTES += Base64.size();
}

std::string IMGUI_LAYER::process(pid_t Shell)
{
  std::deque<ENTRY> work;
  {
    std::lock_guard<std::mutex> lock(PENDING_MUTEX);
    if (PENDING.empty())
    {
      return std::string();
    }
    work.swap(PENDING);
    PENDING_BYTES = 0;
  }

  for (const ENTRY &entry : work)
  {
    handle(entry, Shell);
  }

  std::string reply;
  reply.swap(REPLY);
  return reply;
}

void IMGUI_LAYER::handle(const ENTRY &Entry, pid_t Shell)
{
  std::vector<uint8_t> bytes;
  if (base64_decode(Entry.DATA, bytes, MAX_DECODED) == false)
  {
    rejected();
    return;
  }

  // A packed string: the string inside is unpacked (to the size it says, and no bigger than a frame can be), and handled as if it came so.
  int type = Entry.TYPE;
  if (type == T_COMPRESSED)
  {
    if (bytes.size() < 8)
    {
      rejected();
      return;
    }
    const uint32_t inner = read_u32(bytes, 0);
    const uint32_t size = read_u32(bytes, 4);
    if ((inner != T_FRAME && inner != T_TEXTURE) || size == 0 || size > MAX_UNPACKED)
    {
      rejected();
      return;
    }
    std::vector<uint8_t> unpacked(size);
    if (lz4_decompress(bytes.data() + 8, bytes.size() - 8, unpacked.data(), size) == false)
    {
      rejected();
      return;
    }
    bytes.swap(unpacked);
    type = (int)inner;
  }

  const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();

  switch (type)
  {
    case T_BYE:
      end();
      IGNORING = false;
      break;

    case T_HELLO:
      handle_hello(bytes, Shell);
      LAST_HEARD = now;
      break;

    case T_HEARTBEAT:
      LAST_HEARD = now;
      // An app that is heard but not shown (we let go of it, say after a silence, and it has nothing new to say) is asked to say it all again.
      if (ACTIVE.load() == false && IGNORING.load() == false && now - LAST_ASKED > std::chrono::seconds(1))
      {
        LAST_ASKED = now;
        REPLY += "\x1b_Ir\x1b\\";
      }
      break;

    case T_FRAME:
      if (IGNORING)
      {
        break;
      }
      if (handle_frame(bytes))
      {
        REJECTED = 0;
        LAST_HEARD = now;
      }
      else
      {
        rejected();
      }
      break;

    case T_TEXTURE:
      if (IGNORING)
      {
        break;
      }
      if (handle_texture(bytes))
      {
        REJECTED = 0;
        LAST_HEARD = now;
      }
      else
      {
        rejected();
      }
      break;

    case T_TEXTURE_FREE:
      if (IGNORING == false)
      {
        handle_texture_free(bytes);
        LAST_HEARD = now;
      }
      break;

    default:
      break;                                    // a type we do not know: left alone
  }
}

void IMGUI_LAYER::handle_hello(const std::vector<uint8_t> &Bytes, pid_t Shell)
{
  if (Bytes.size() < HELLO_BYTES || read_u32(Bytes, 0) != VERSION)
  {
    return;                                     // not a hello we understand
  }
  const uint32_t pid = read_u32(Bytes, 4);
  const uint32_t flags = read_u32(Bytes, 8);

  end();                                        // a new app: what the last one had is let go
  IGNORING = false;
  GENERATION++;
  PRESENT = true;
  CLAIMS_VERTICAL = (flags & FLAG_CLAIMS_VERTICAL) != 0;
  THEMED = (flags & FLAG_THEMED) != 0;

  // An app that says it runs here is believed only if there is such a process in the shell's own session (a pid that came over ssh
  //  means something else, or nothing, on this machine).
  APP_PID = -1;
#ifndef _WIN32       // (On Windows an app is always taken to be elsewhere: it is known by what it sends, and by the silence timeout.)
  if ((flags & FLAG_LOCAL) != 0 && pid > 0 && pid <= 0x7FFFFFFF && Shell > 0)
  {
    const pid_t app = (pid_t)pid;
    const bool exists = (::kill(app, 0) == 0 || errno == EPERM);
    if (exists && ::getsid(app) == ::getsid(Shell))
    {
      APP_PID = app;
    }
  }
#else
  (void)pid;
  (void)Shell;
#endif
}

bool IMGUI_LAYER::handle_frame(const std::vector<uint8_t> &Bytes)
{
  if (Bytes.size() < FRAME_HEADER_BYTES || read_u32(Bytes, 0) != FRAME_MAGIC)
  {
    return false;
  }

  const uint32_t number = read_u32(Bytes, 4);
  const uint32_t width = read_u32(Bytes, 8);
  const uint32_t height = read_u32(Bytes, 12);
  const uint32_t n_vertices = read_u32(Bytes, 16);
  const uint32_t n_indices = read_u32(Bytes, 20);
  const uint32_t n_commands = read_u32(Bytes, 24);
  const uint32_t clear = read_u32(Bytes, 28);

  if (width < 1 || width > MAX_FRAME_SIDE || height < 1 || height > MAX_FRAME_SIDE ||
      n_vertices > MAX_VERTICES || n_indices > MAX_INDICES || n_commands > MAX_COMMANDS)
  {
    return false;
  }

  // The size it says must be the size it is, to the byte.
  const size_t expected = FRAME_HEADER_BYTES + (size_t)n_vertices * sizeof(VERTEX) + (size_t)n_indices * 4 + (size_t)n_commands * sizeof(COMMAND);
  if (Bytes.size() != expected)
  {
    return false;
  }

  std::shared_ptr<FRAME> frame = std::make_shared<FRAME>();
  frame->NUMBER = number;
  frame->WIDTH = width;
  frame->HEIGHT = height;
  frame->CLEAR = clear;
  frame->VERTICES.resize(n_vertices);
  frame->INDICES.resize(n_indices);
  frame->COMMANDS.resize(n_commands);

  const uint8_t *at = Bytes.data() + FRAME_HEADER_BYTES;
  if (n_vertices > 0)
  {
    std::memcpy(frame->VERTICES.data(), at, (size_t)n_vertices * sizeof(VERTEX));
  }
  at += (size_t)n_vertices * sizeof(VERTEX);
  if (n_indices > 0)
  {
    std::memcpy(frame->INDICES.data(), at, (size_t)n_indices * 4);
  }
  at += (size_t)n_indices * 4;
  if (n_commands > 0)
  {
    std::memcpy(frame->COMMANDS.data(), at, (size_t)n_commands * sizeof(COMMAND));
  }

  for (const VERTEX &vertex : frame->VERTICES)
  {
    if (std::isfinite(vertex.X) == false || std::isfinite(vertex.Y) == false || std::isfinite(vertex.U) == false || std::isfinite(vertex.V) == false)
    {
      return false;
    }
  }

  for (const COMMAND &command : frame->COMMANDS)
  {
    for (float edge : command.CLIP)
    {
      if (std::isfinite(edge) == false)
      {
        return false;
      }
    }
    if (command.CLIP[0] > command.CLIP[2] || command.CLIP[1] > command.CLIP[3])
    {
      return false;
    }
    if (command.INDEX_COUNT % 3 != 0 || (uint64_t)command.INDEX_FIRST + command.INDEX_COUNT > n_indices ||
        (uint64_t)command.VERTEX_FIRST + command.VERTEX_COUNT > n_vertices || command.VERTEX_COUNT > MAX_COMMAND_VERTICES ||
        (command.INDEX_COUNT > 0 && command.VERTEX_COUNT == 0))
    {
      return false;
    }
    const uint32_t first = command.VERTEX_FIRST;
    const uint32_t end_of = command.VERTEX_FIRST + command.VERTEX_COUNT;
    for (uint32_t i = command.INDEX_FIRST; i < command.INDEX_FIRST + command.INDEX_COUNT; i++)
    {
      const uint32_t index = frame->INDICES[i];
      if (index < first || index >= end_of)
      {
        return false;
      }
    }
  }

  std::lock_guard<std::mutex> lock(STATE_MUTEX);
  if (IGNORING)
  {
    return true;                                // (the user let go of it while this was being checked)
  }
  for (const COMMAND &command : frame->COMMANDS)
  {
    if (command.INDEX_COUNT > 0 && LIVE.count(command.TEXTURE) == 0)
    {
      return false;                             // a texture it never made
    }
  }
  LATEST = frame;
  ACTIVE = true;
  PRESENT = true;                               // (an app that was thought gone, but is not)
  FRAMES_SHOWN++;
  LAST_SHOWN_MS = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
  return true;
}

bool IMGUI_LAYER::handle_texture(const std::vector<uint8_t> &Bytes)
{
  if (Bytes.size() < TEXTURE_HEADER_BYTES)
  {
    return false;
  }
  const uint32_t id = read_u32(Bytes, 0);
  const uint32_t format = read_u32(Bytes, 4);
  const uint32_t width = read_u32(Bytes, 8);
  const uint32_t height = read_u32(Bytes, 12);
  const uint32_t x = read_u32(Bytes, 16);
  const uint32_t y = read_u32(Bytes, 20);
  const uint32_t w = read_u32(Bytes, 24);
  const uint32_t h = read_u32(Bytes, 28);

  if (id == 0 || format > 1 || width < 1 || width > MAX_TEXTURE_SIDE || height < 1 || height > MAX_TEXTURE_SIDE)
  {
    return false;
  }
  if (w > width || h > height || x > width - w || y > height - h)
  {
    return false;
  }
  const size_t per_pixel = format == 0 ? 4 : 1;
  if (Bytes.size() != TEXTURE_HEADER_BYTES + (size_t)w * h * per_pixel)
  {
    return false;
  }

  // The pixels are made ready before the lock is taken: the drawing thread takes the same one, and must not wait for a conversion.
  TEXTURE_OP update;
  update.KIND = TEXTURE_OP::KIND_OF::UPDATE;
  update.ID = id;
  update.X = (int)x;
  update.Y = (int)y;
  update.W = (int)w;
  update.H = (int)h;
  if (w > 0 && h > 0)
  {
    const uint8_t *pixels = Bytes.data() + TEXTURE_HEADER_BYTES;
    update.PIXELS.resize((size_t)w * h * 4);
    if (format == 0)
    {
      std::memcpy(update.PIXELS.data(), pixels, (size_t)w * h * 4);
    }
    else
    {
      for (size_t i = 0; i < (size_t)w * h; i++)             // alpha only: white, with that alpha
      {
        update.PIXELS[i * 4] = 255;
        update.PIXELS[i * 4 + 1] = 255;
        update.PIXELS[i * 4 + 2] = 255;
        update.PIXELS[i * 4 + 3] = pixels[i];
      }
    }
  }

  std::lock_guard<std::mutex> lock(STATE_MUTEX);
  if (IGNORING)
  {
    return true;
  }

  auto found = LIVE.find(id);
  if (found != LIVE.end() && (found->second.first != width || found->second.second != height))
  {
    TEXTURE_OP free_op;
    free_op.KIND = TEXTURE_OP::KIND_OF::FREE;
    free_op.ID = id;
    OPS.push_back(std::move(free_op));
    LIVE_BYTES -= (size_t)found->second.first * found->second.second * 4;
    LIVE.erase(found);
    found = LIVE.end();
  }
  if (found == LIVE.end())
  {
    const size_t bytes = (size_t)width * height * 4;
    if (LIVE.size() >= MAX_TEXTURES || LIVE_BYTES + bytes > MAX_TEXTURE_BYTES)
    {
      return false;
    }
    TEXTURE_OP create;
    create.KIND = TEXTURE_OP::KIND_OF::CREATE;
    create.ID = id;
    create.W = (int)width;
    create.H = (int)height;
    OPS.push_back(std::move(create));
    LIVE[id] = {width, height};
    LIVE_BYTES += bytes;
  }

  if (update.PIXELS.empty() == false)
  {
    OPS_BYTES += update.PIXELS.size();
    OPS.push_back(std::move(update));
  }

  if (OPS_BYTES > MAX_PENDING_BYTES)
  {
    end_locked();                               // nobody is taking the work (the console is not being drawn): enough
    IGNORING = true;
  }
  return true;
}

void IMGUI_LAYER::handle_texture_free(const std::vector<uint8_t> &Bytes)
{
  if (Bytes.size() < 4)
  {
    return;
  }
  const uint32_t id = read_u32(Bytes, 0);
  std::lock_guard<std::mutex> lock(STATE_MUTEX);
  const auto found = LIVE.find(id);
  if (found == LIVE.end())
  {
    return;
  }
  TEXTURE_OP free_op;
  free_op.KIND = TEXTURE_OP::KIND_OF::FREE;
  free_op.ID = id;
  OPS.push_back(std::move(free_op));
  LIVE_BYTES -= (size_t)found->second.first * found->second.second * 4;
  LIVE.erase(found);
}

void IMGUI_LAYER::rejected()
{
  FRAMES_DROPPED++;
  if (++REJECTED >= MAX_REJECTED_IN_A_ROW)
  {
    end();
    IGNORING = true;                            // an app that sends nothing right is let go of, until it starts over
  }
}

// ---------------------------------------------------------------------------------------------------------------------------------
// Ending

void IMGUI_LAYER::end_locked()
{
  ACTIVE = false;
  PRESENT = false;
  LATEST.reset();
  CLAIMS_VERTICAL = false;
  APP_PID = -1;
  REJECTED = 0;
  for (const auto &texture : LIVE)
  {
    TEXTURE_OP free_op;
    free_op.KIND = TEXTURE_OP::KIND_OF::FREE;
    free_op.ID = texture.first;
    OPS.push_back(std::move(free_op));
  }
  LIVE.clear();
  LIVE_BYTES = 0;
}

void IMGUI_LAYER::end()
{
  std::lock_guard<std::mutex> lock(STATE_MUTEX);
  end_locked();
}

void IMGUI_LAYER::leave()
{
  std::lock_guard<std::mutex> lock(STATE_MUTEX);
  end_locked();
  IGNORING = true;
}

void IMGUI_LAYER::tick(std::chrono::steady_clock::time_point Now)
{
  if (ACTIVE.load() == false && PRESENT.load() == false)
  {
    return;
  }
#ifndef _WIN32
  const pid_t app = APP_PID.load();
  if (app > 0 && ::kill(app, 0) != 0 && errno == ESRCH)
  {
    end();                                      // the app that said it runs here is gone
    return;
  }
#endif
  if (Now - LAST_HEARD > SILENCE)
  {
    end();                                      // it has said nothing for too long
  }
}

// ---------------------------------------------------------------------------------------------------------------------------------
// The drawing thread

std::shared_ptr<const FRAME> IMGUI_LAYER::frame() const
{
  std::lock_guard<std::mutex> lock(STATE_MUTEX);
  return LATEST;
}

std::vector<IMGUI_LAYER::TEXTURE_OP> IMGUI_LAYER::take_texture_ops()
{
  std::vector<TEXTURE_OP> taken;
  std::lock_guard<std::mutex> lock(STATE_MUTEX);
  taken.swap(OPS);
  OPS_BYTES = 0;
  return taken;
}
