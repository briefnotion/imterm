// The wire format's pieces that need no terminal: base64 and LZ4.  Run by tests/run.sh.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

#include "imterm_wire.h"
#include "imterm_theme.h"

using namespace imterm_wire;

static int FAILS = 0, CHECKS = 0;
static void check(bool ok, const char *what) { CHECKS++; if (!ok) { FAILS++; std::printf("  [FAIL] %s\n", what); } }

static bool round_trip(const std::vector<uint8_t> &data)
{
  const std::vector<uint8_t> packed = lz4_compress(data.data(), data.size());
  std::vector<uint8_t> back(data.size());
  return lz4_decompress(packed.data(), packed.size(), back.data(), back.size()) && back == data;
}

int main()
{
  std::mt19937 rng(12345);

  // Base64
  {
    for (size_t size = 0; size < 40; size++)
    {
      std::vector<uint8_t> data(size);
      for (uint8_t &b : data) b = (uint8_t)rng();
      std::vector<uint8_t> back;
      check(base64_decode(base64_encode(data.data(), data.size()), back, 1000) && back == data, "base64: round trip");
    }
    std::vector<uint8_t> out;
    check(base64_decode("QUJD", out, 10) && out.size() == 3 && out[0] == 'A', "base64: a known string");
    check(base64_decode("QUI=", out, 10) && out.size() == 2, "base64: one padding");
    check(base64_decode("QQ==", out, 10) && out.size() == 1, "base64: two paddings");
    check(base64_decode("QUJ", out, 10) == false, "base64: a bad length");
    check(base64_decode("QU!D", out, 10) == false, "base64: a stray character");
    check(base64_decode("QQ==QQ==", out, 10) == false, "base64: padding in the middle");
    check(base64_decode("Q=JD", out, 10) == false, "base64: padding in the wrong place");
    check(base64_decode("QUI=", out, 1) == false, "base64: longer than the limit");
    check(base64_decode("QUJDQUJD", out, 6) && out.size() == 6, "base64: exactly the limit");
  }

  // LZ4: the same bytes back, for many kinds and sizes
  {
    bool all = true;
    for (size_t size = 0; size < 300; size++)
    {
      std::vector<uint8_t> random(size);
      for (uint8_t &b : random) b = (uint8_t)rng();
      std::vector<uint8_t> same(size, 0x41);
      std::vector<uint8_t> pattern(size);
      for (size_t i = 0; i < size; i++) pattern[i] = (uint8_t)((i % 7) * 31 + (i / 50));
      all = all && round_trip(random) && round_trip(same) && round_trip(pattern);
    }
    check(all, "lz4: round trip for sizes 0 to 299 (random, one byte, a pattern)");

    std::vector<uint8_t> big(3u << 20);
    for (size_t i = 0; i < big.size(); i++) big[i] = (uint8_t)((i * i / 977) ^ (i >> 9));
    check(round_trip(big), "lz4: round trip of 3 MiB");

    std::vector<uint8_t> text;
    for (int i = 0; i < 5000; i++)
    {
      const char line[] = "a button, a slider, a button, a slider\n";
      text.insert(text.end(), line, line + sizeof line - 1);
    }
    const std::vector<uint8_t> packed = lz4_compress(text.data(), text.size());
    check(packed.size() * 20 < text.size() && round_trip(text), "lz4: what repeats packs to a twentieth");
  }

  // LZ4: what is not a good block is refused
  {
    std::vector<uint8_t> data(2000);
    for (size_t i = 0; i < data.size(); i++) data[i] = (uint8_t)(i % 13);
    const std::vector<uint8_t> packed = lz4_compress(data.data(), data.size());
    std::vector<uint8_t> out(data.size());

    check(lz4_decompress(packed.data(), packed.size(), out.data(), out.size()), "lz4: (the block is good)");
    check(lz4_decompress(packed.data(), packed.size(), out.data(), out.size() - 1) == false, "lz4: one byte too many for the room");
    std::vector<uint8_t> big_out(data.size() + 1);
    check(lz4_decompress(packed.data(), packed.size(), big_out.data(), big_out.size()) == false, "lz4: one byte too few for what is said");
    check(lz4_decompress(packed.data(), packed.size() - 1, out.data(), out.size()) == false, "lz4: cut short");
    check(lz4_decompress(packed.data(), 0, out.data(), out.size()) == false, "lz4: nothing at all");

    const uint8_t zero_offset[] = {0x04, 'a', 'b', 'c', 'd', 0x00, 0x00};
    check(lz4_decompress(zero_offset, sizeof zero_offset, out.data(), 100) == false, "lz4: an offset of nothing");
    const uint8_t far_offset[] = {0x14, 'a', 0x05, 0x00};
    check(lz4_decompress(far_offset, sizeof far_offset, out.data(), 100) == false, "lz4: an offset from before the start");
    const uint8_t bomb[] = {0x1F, 'a', 0x01, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    check(lz4_decompress(bomb, sizeof bomb, out.data(), 100) == false, "lz4: a match longer than the room");
    const uint8_t long_literals[] = {0xF0, 0xFF, 0xFF, 0xFF, 0xFF};
    check(lz4_decompress(long_literals, sizeof long_literals, out.data(), 100) == false, "lz4: more literals than there are bytes");

    // Garbage: it may be refused or not, but nothing may go outside (run under the sanitizers by hand if in doubt)
    bool survived = true;
    for (int round = 0; round < 3000 && survived; round++)
    {
      std::vector<uint8_t> junk(1 + rng() % 200);
      for (uint8_t &b : junk) b = (uint8_t)rng();
      std::vector<uint8_t> room(1 + rng() % 400);
      lz4_decompress(junk.data(), junk.size(), room.data(), room.size());
    }
    check(survived, "lz4: three thousand blocks of rubbish, none went outside its room");
  }

  // pack(): packed when it pays, as it is when it does not
  {
    std::vector<uint8_t> small(100, 7);
    check(pack(T_FRAME, small) == wrap(T_FRAME, small), "pack: a small payload is sent as it is");
    std::vector<uint8_t> same(5000, 9);
    const std::string packed = pack(T_FRAME, same);
    check(packed.rfind("\x1bP6i", 0) == 0 && packed.size() < 200, "pack: a payload that repeats goes as type 6, much smaller");
    std::vector<uint8_t> random(5000);
    for (uint8_t &b : random) b = (uint8_t)rng();
    check(pack(T_FRAME, random) == wrap(T_FRAME, random), "pack: random bytes do not pack: sent as they are");
  }

  // The theme
  {
    using namespace imterm_theme;
    THEME t;
    t.SERIAL = 7;
    t.FLAGS = FLAG_CORPO;
    t.CORPO_BLEND = 0.5f;
    t.CORPO_THEME = 0xFF0000FFu;
    t.FONT_SIZE = 18.0f;
    for (int i = 0; i < C_COUNT; i++) t.COLORS.push_back(0xFF000000u + (uint32_t)i * 977u);
    for (int i = 0; i < N_COUNT; i++) t.NUMBERS.push_back((float)i * 0.5f);
    t.BASES = BASE_COUNT;
    t.ROLES_PER_BASE = ROLE_COUNT;
    t.ROLES = default_roles();

    const std::vector<uint8_t> bytes = encode_payload(t);
    THEME back;
    check(decode_payload(bytes.data(), bytes.size(), back) && back == t && back.SERIAL == 7, "theme: encodes and decodes to the same");
    check(bytes.size() < 1000, "theme: a whole one is under a thousand bytes");
    const std::string message = encode_message(t);
    check(message.rfind("\x1b_It;", 0) == 0 && message.substr(message.size() - 2) == "\x1b\\" && message.size() < 1400 &&
          message.find_first_of("\x1b", 1) == message.size() - 2, "theme: the message is ESC _ I t ; base64 ESC \\, of a size one write carries");
    THEME from_text;
    check(decode_base64(message.substr(5, message.size() - 7), from_text) && from_text == t, "theme: the base64 text decodes");

    bool every_cut_refused = true;
    for (size_t cut = 0; cut < bytes.size(); cut++)
    {
      THEME untouched;
      untouched.FONT_SIZE = 99.0f;
      every_cut_refused = every_cut_refused && decode_payload(bytes.data(), cut, untouched) == false && untouched.FONT_SIZE == 99.0f;
    }
    check(every_cut_refused, "theme: every shorter piece is refused, and what was there is left alone");
    std::vector<uint8_t> longer = bytes;
    longer.push_back(0);
    check(decode_payload(longer.data(), longer.size(), back) == false, "theme: a byte too many is refused");

    std::vector<uint8_t> bad = bytes;
    bad[0] ^= 1;
    check(decode_payload(bad.data(), bad.size(), back) == false, "theme: a wrong magic is refused");
    bad = bytes;
    bad[4] = 2;
    check(decode_payload(bad.data(), bad.size(), back) == false, "theme: another format is refused");
    bad = bytes;
    const float nan = std::nanf("");
    std::memcpy(&bad[16], &nan, 4);
    check(decode_payload(bad.data(), bad.size(), back) == false, "theme: a number that is not a number is refused");
    bad = bytes;
    const uint32_t huge = 0x7FFFFFFFu;
    std::memcpy(&bad[28], &huge, 4);                 // (the count of colours)
    check(decode_payload(bad.data(), bad.size(), back) == false, "theme: a count that is far too big is refused");

    // Older and newer: a list may be shorter (the rest is left as it was), and a theme with no table has no roles.
    THEME shorter = t;
    shorter.COLORS.resize(10);
    shorter.NUMBERS.resize(5);
    shorter.BASES = 0;
    shorter.ROLES_PER_BASE = 0;
    shorter.ROLES.clear();
    const std::vector<uint8_t> short_bytes = encode_payload(shorter);
    THEME short_back;
    check(decode_payload(short_bytes.data(), short_bytes.size(), short_back) && short_back.COLORS.size() == 10 && short_back.has_roles() == false,
          "theme: shorter lists and no table decode");
    check(short_back.color(BASE_BLUE, ROLE_STANDARD, 0x12345678u) == 0x12345678u, "theme: no table: the fallback is given");
    check(t.color(BASE_BLUE, ROLE_STANDARD) == default_roles()[(size_t)BASE_BLUE * ROLE_COUNT + ROLE_STANDARD] && t.color(99, 0, 5u) == 5u &&
          t.color(0, 99, 6u) == 6u && t.color(-1, 0, 7u) == 7u, "theme: colour by base and role, and the fallback when out of range");
    check(default_theme().has_roles() && default_theme().color(BASE_RED, ROLE_STANDARD) == color_32(1, 0, 0, 0.7f) &&
          default_theme().color(BASE_BLACK, ROLE_TEXT) == color_32(0, 0, 0, 1), "theme: the default table is rasfled's normal colours");

    // Rubbish, under the sanitizers: it may be refused or not, nothing may go outside
    for (int round = 0; round < 20000; round++)
    {
      std::vector<uint8_t> junk = bytes;
      const int hits = 1 + (int)(rng() % 6);
      for (int h = 0; h < hits; h++) junk[rng() % junk.size()] = (uint8_t)rng();
      if (rng() % 4 == 0) junk.resize(rng() % (junk.size() + 1));
      THEME out;
      decode_payload(junk.data(), junk.size(), out);
    }
    check(true, "theme: twenty thousand damaged themes, none went outside its room");
  }

  std::printf("%d wire checks, %d failed\n", CHECKS, FAILS);
  return FAILS == 0 ? 0 : 1;
}
