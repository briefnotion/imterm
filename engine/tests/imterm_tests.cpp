// Tests for what imterm added to vtmux's emulator: pulling the scrollback back onto the screen when it grows, the counter of lines that
// scrolled off, and the listener that tells a front end (ReGIS) about wiped cells.
// sources: ../src/vtparser.cpp ../src/emulator.cpp ../src/width.cpp
#include <string>
#include <vector>

#include "check.h"
#include "../src/emulator.h"

using namespace vtmux;

namespace {

std::string line(const Emulator& e, int row) {
    std::string s;
    for (int c = 0; c < e.cols(); c++) {
        const Cell& k = e.cell(row, c);
        if (k.attrs & ATTR_WIDE_TAIL) continue;
        s += (k.ch < 0x80) ? (char)k.ch : '?';
    }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

std::string screen(const Emulator& e) {
    std::string s;
    for (int r = 0; r < e.rows(); r++) s += line(e, r) + "|";
    return s;
}

std::string history_line(const Emulator& e, size_t i) {
    std::string s;
    for (const Cell& k : e.scrollback_line(i)) s += (k.ch < 0x80) ? (char)k.ch : '?';
    while (!s.empty() && s.back() == ' ') s.pop_back();
    return s;
}

std::string numbers(int from, int to) {        // "1\r\n2\r\n3" ...
    std::string s;
    for (int i = from; i <= to; i++) s += (i > from ? "\r\n" : "") + std::to_string(i);
    return s;
}

struct Spy : EmulatorListener {
    std::vector<std::string> events;
    void regis(int mode, std::string_view data) override { events.push_back("regis " + std::to_string(mode) + " " + std::string(data)); }
    void cells_wiped(int row, int from, int to) override { events.push_back("wiped " + std::to_string(row) + " " + std::to_string(from) + " " + std::to_string(to)); }
    void layer(int type, std::string_view data) override { events.push_back("layer " + std::to_string(type) + " " + std::string(data)); }
    void layer_query() override { events.push_back("query"); }
    void screen_cleared() override { events.push_back("cleared"); }
    void screen_reset() override { events.push_back("reset"); }
    void decoding_begins() override { events.push_back("decoding"); }
    void decoding_ends() override { events.push_back("decoded"); }
    void window_reported(int cols, int rows, int cw, int ch) override {
        events.push_back("reported " + std::to_string(cols) + "x" + std::to_string(rows) + " cell " + std::to_string(cw) + "x" + std::to_string(ch));
    }
};

void check_bounds(const Emulator& e) {
    CHECK(e.cursor().row >= 0 && e.cursor().row < e.rows());
    CHECK(e.cursor().col >= 0 && e.cursor().col < e.cols());
}

}  // namespace

int main() {
    // ---- off by default (vtmux's own behaviour): a taller screen leaves empty rows
    {
        Emulator e(3, 6, 50);
        e.feed(numbers(1, 6));                                   // 1..3 are in the scrollback, 4 5 6 on the screen
        CHECK_EQ(e.scrollback_size(), (size_t)3);
        e.resize(5, 6);
        CHECK_EQ(screen(e), std::string("4|5|6|||"));
        CHECK_EQ(e.scrollback_size(), (size_t)3);
    }

    // ---- on: the newest lines of the scrollback come back, the cursor goes down with the text
    {
        Emulator e(3, 6, 50);
        e.set_pull_back_on_grow(true);
        e.feed(numbers(1, 6));
        e.resize(5, 6);
        CHECK_EQ(screen(e), std::string("2|3|4|5|6|"));
        CHECK_EQ(e.scrollback_size(), (size_t)1);
        CHECK_EQ(history_line(e, 0), std::string("1"));
        CHECK_EQ(e.cursor().row, 4);                             // still on the line after 6
        check_bounds(e);
        e.feed("x");
        CHECK_EQ(line(e, 4), std::string("6x"));
    }

    // ---- not more than there is
    {
        Emulator e(3, 6, 50);
        e.set_pull_back_on_grow(true);
        e.feed(numbers(1, 4));                                   // 1 in the scrollback
        e.resize(8, 6);
        CHECK_EQ(screen(e), std::string("1|2|3|4|||||"));
        CHECK_EQ(e.scrollback_size(), (size_t)0);
        CHECK_EQ(e.cursor().row, 3);
        check_bounds(e);
    }

    // ---- shrink then grow: the lines go to the scrollback and come back as they were
    {
        Emulator e(6, 10, 50);
        e.set_pull_back_on_grow(true);
        e.feed(numbers(1, 6));
        const std::string before = screen(e);
        const int row = e.cursor().row;
        e.resize(3, 10);
        CHECK_EQ(screen(e), std::string("4|5|6|"));
        CHECK_EQ(e.scrollback_size(), (size_t)3);
        e.resize(6, 10);
        CHECK_EQ(screen(e), before);
        CHECK_EQ(e.cursor().row, row);
        CHECK_EQ(e.scrollback_size(), (size_t)0);
    }

    // ---- a wider and a narrower line: the pulled line is padded or cut, a wide character at the cut goes
    {
        Emulator e(2, 8, 50);
        e.set_pull_back_on_grow(true);
        e.feed("abcdefgh\r\nxy\r\nzz");                          // "abcdefgh" is in the scrollback
        e.resize(3, 4);                                          // narrower and taller at once
        CHECK_EQ(e.rows(), 3); CHECK_EQ(e.cols(), 4);
        CHECK_EQ(screen(e), std::string("abcd|xy|zz|"));
        check_bounds(e);
    }

    // ---- not on the alternate screen
    {
        Emulator e(3, 6, 50);
        e.set_pull_back_on_grow(true);
        e.feed(numbers(1, 6));
        e.feed("\x1b[?1049h");
        e.resize(5, 6);
        CHECK_EQ(e.scrollback_size(), (size_t)3);                // nothing pulled for the program on the alternate screen
        check_bounds(e);
        e.feed("\x1b[?1049l");
        check_bounds(e);
    }

    // ---- the counter of lines that scrolled off only goes up
    {
        Emulator e(2, 6, 3);                                     // a scrollback of 3: older lines are dropped
        CHECK_EQ(e.scrollback_pushed(), (uint64_t)0);
        e.feed(numbers(1, 4));
        CHECK_EQ(e.scrollback_pushed(), (uint64_t)2);
        e.feed("\r\n5\r\n6\r\n7\r\n8");
        CHECK_EQ(e.scrollback_size(), (size_t)3);                // full
        CHECK_EQ(e.scrollback_pushed(), (uint64_t)6);            // but the counter kept counting
    }

    // ---- the listener
    {
        Emulator e(4, 10);
        Spy spy;
        e.set_listener(&spy);
        e.set_regis(true);
        e.feed("\x1bPp P[0,0] V[9,9] \x1b\\");
        CHECK_EQ(spy.events.size(), (size_t)1);
        CHECK(spy.events.size() == 1 && spy.events[0] == "regis 0  P[0,0] V[9,9] ");
        spy.events.clear();
        e.feed("\x1b[2;3Hab");                                   // two letters: each wipes its cell
        CHECK(spy.events.size() == 2);
        CHECK(spy.events.size() == 2 && spy.events[0] == "wiped 1 2 3");
        spy.events.clear();
        e.feed("\x1b[2J");
        bool cleared = false;
        for (const std::string& s : spy.events) if (s == "cleared") cleared = true;
        CHECK(cleared);
        spy.events.clear();
        e.feed("\x1b" "c");                                      // RIS
        bool reset = false;
        for (const std::string& s : spy.events) if (s == "reset") reset = true;
        CHECK(reset);
        // the answer to "what are you" names ReGIS when it goes to the listener
        e.take_reply();
        e.feed("\x1b[c");
        CHECK_EQ(e.take_reply(), std::string("\x1b[?1;2;3c"));
    }
    {   // what a program was told about the window is passed on (when it asks for the size in pixels or the size of a cell)
        Emulator e(4, 10);
        Spy spy;
        e.set_listener(&spy);
        e.feed("\x1b[16t");                                      // no cell size known yet: no answer, nothing to pass on
        CHECK(spy.events.empty());
        e.set_graphics(7, 14, false);
        e.feed("\x1b[16t");
        CHECK_EQ(spy.events.size(), (size_t)1);
        CHECK(!spy.events.empty() && spy.events[0] == "reported 10x4 cell 7x14");
        CHECK_EQ(e.take_reply(), std::string("\x1b[6;14;7t"));
        spy.events.clear();
        e.resize(6, 12);
        e.feed("\x1b[14t");
        CHECK(!spy.events.empty() && spy.events[0] == "reported 12x6 cell 7x14");
        CHECK_EQ(e.take_reply(), std::string("\x1b[4;84;84t"));
        spy.events.clear();
        e.feed("\x1b[18t");                                      // the size in cells says nothing about pixels: not passed on
        CHECK(spy.events.empty());
    }
    {   // the ImGui layer: its strings go to the listener when it is asked for, and are thrown away when not
        Emulator e(4, 10);
        Spy spy;
        e.set_listener(&spy);
        e.feed("\x1bP1iAAAA\x1b\\");
        CHECK(spy.events.empty());                               // not asked for
        e.set_layer(true);
        e.feed("\x1bP2iQUJD\x1b\\");
        CHECK(spy.events.size() == 1 && spy.events[0] == "layer 2 QUJD");
        e.feed("x");
        CHECK_EQ(e.cell(0, 0).ch, (char32_t)'x');                // and the text goes on as before
        spy.events.clear();
        e.feed("\x1bP?2iQUJD\x1b\\");
        CHECK(spy.events.empty());                               // a marker: not ours
        e.feed("\x1b_I?\x1b\\");
        CHECK(spy.events.size() == 1 && spy.events[0] == "query");   // the question of an app in the console
        spy.events.clear();
        e.feed("\x1b_Ix\x1b\\" "\x1b_hello\x1b\\");
        CHECK(spy.events.empty());                               // other APCs are nothing
        e.set_layer(false);
        e.feed("\x1b_I?\x1b\\");
        CHECK(spy.events.empty());                               // and with the layer off, nothing is asked
    }
    {   // without set_regis, ReGIS is thrown away and the listener hears nothing of it
        Emulator e(4, 10);
        Spy spy;
        e.set_listener(&spy);
        e.feed("\x1bPp P[0,0] V[9,9] \x1b\\");
        bool any_regis = false;
        for (const std::string& s : spy.events) if (s.rfind("regis", 0) == 0) any_regis = true;
        CHECK(!any_regis);
        e.feed("\x1b[c");
        CHECK_EQ(e.take_reply(), std::string("\x1b[?1;2c"));
    }

    {   // a Sixel picture: the listener hears when the decoding starts and ends (it may free the screen meanwhile), and the pixels can be had
        Emulator e(6, 20);
        Spy spy;
        e.set_listener(&spy);
        e.set_graphics(8, 16, true);
        e.feed("\x1b[c");
        CHECK_EQ(e.take_reply(), std::string("\x1b[?1;2;3;4c"));                       // (Sixel is in the answer when it is on)
        e.feed("\x1bPq#0;2;100;0;0#0!10~-#0!10~\x1b\\");                               // 10 wide, 12 high: 2 cells wide, 1 high, red
        CHECK_EQ(spy.events.size(), (size_t)2);
        CHECK_EQ(spy.events[0], std::string("decoding"));
        CHECK_EQ(spy.events[1], std::string("decoded"));
        const Tile t = e.picture_tile(0, 1);
        CHECK(!t.empty() && t.col == 1 && t.row == 0);
        int w = 0, h = 0;
        const uint8_t* rgba = nullptr;
        std::shared_ptr<const void> keep;
        CHECK(e.picture_pixels(t.image, w, h, rgba, keep));
        CHECK(w == 10 && h == 12 && rgba[0] == 255 && rgba[1] == 0 && rgba[2] == 0 && rgba[3] == 255);
        CHECK(!e.picture_pixels(t.image + 100, w, h, rgba, keep));                   // (no such picture)
        CHECK(e.scrollback_tiles(7).empty());                                          // (a line it does not know has no pieces)

        spy.events.clear();
        e.feed("\x1bPq\x1b\\");                                                       // nothing in it: still a matching pair
        CHECK(spy.events.empty() || (spy.events.size() == 2 && spy.events[0] == "decoding" && spy.events[1] == "decoded"));
        spy.events.clear();
        e.set_graphics(8, 16, false);
        e.feed("\x1bPq#0;2;100;0;0#0!10~\x1b\\");
        CHECK(spy.events.empty());                                                     // Sixel off: not decoded, the listener hears nothing
    }

    if (failures == 0) std::printf("all imterm engine tests passed\n");
    return failures == 0 ? 0 : 1;
}
