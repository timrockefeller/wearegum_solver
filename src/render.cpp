#include "gum/render.hpp"

#include <cstdio>
#include <iostream>
#include <unordered_map>
#include <unordered_set>

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

namespace gum {

namespace {

// ANSI backgrounds (256-color) — chosen to read as: black block, green floor,
// brown mud, magenta finish, light-grey wall. Two chars wide per cell so the
// grid looks square.
constexpr const char* BG_BLOCK  = "\x1b[48;5;236m";
constexpr const char* BG_FLOOR  = "\x1b[48;5;28m";
constexpr const char* BG_MUD    = "\x1b[48;5;94m";
constexpr const char* BG_FINISH = "\x1b[48;5;90m";
constexpr const char* BG_WALL   = "\x1b[48;5;250m";  // light grey — permanent anchor
constexpr const char* FG_GUM    = "\x1b[1;97m";      // bright white bold: free Gum
constexpr const char* FG_STUCK  = "\x1b[1;96m";      // bright cyan bold: stuck Gum
constexpr const char* FG_STONE  = "\x1b[1;30;47m";   // black-on-white: Stone body
constexpr const char* FG_FIN    = "\x1b[1;93m";      // bright yellow bold
constexpr const char* RESET     = "\x1b[0m";

const char* bgFor(std::uint8_t terrain) {
    if (terrain & T_BLOCK)  return BG_BLOCK;
    if (terrain & T_WALL)   return BG_WALL;
    if (terrain & T_MUD)    return BG_MUD;
    if (terrain & T_FINISH) return BG_FINISH;
    if (terrain & T_FLOOR)  return BG_FLOOR;
    return BG_BLOCK;
}

void enableAnsi() {
#ifdef _WIN32
    static bool done = false;
    if (done) return;
    done = true;
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD  mode = 0;
    if (h != INVALID_HANDLE_VALUE && GetConsoleMode(h, &mode)) {
        SetConsoleMode(h, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
    SetConsoleOutputCP(CP_UTF8);
#endif
}

} // namespace

void render(const Board& b, const State& s, const std::string& status) {
    enableAnsi();

    // Index entities by cell so we can render the top-most one per cell.
    // (In a well-formed state each cell hosts at most one entity anyway.)
    std::unordered_map<long long, int> entAt;
    entAt.reserve(s.positions.size() * 2);
    for (size_t i = 0; i < s.positions.size(); ++i) {
        long long k = (long long)s.positions[i].first * b.cols + s.positions[i].second;
        entAt[k] = static_cast<int>(i);
    }

    // Move cursor home + clear screen — avoids flicker across frames.
    std::cout << "\x1b[H\x1b[2J";

    for (int r = 0; r < b.rows; ++r) {
        for (int c = 0; c < b.cols; ++c) {
            std::uint8_t t = b.at(r, c).terrain;
            long long   k  = (long long)r * b.cols + c;
            auto        it = entAt.find(k);

            std::cout << bgFor(t);
            if (it != entAt.end()) {
                int i = it->second;
                if (s.types[i] == ET_STONE) {
                    std::cout << FG_STONE << "S ";
                } else {
                    // Gum: bright white if free, cyan if stuck. Muddy free
                    // Gums keep the mud background so they're still readable.
                    const char* fg = (s.stickDirs[i] != GSD_NONE) ? FG_STUCK : FG_GUM;
                    std::cout << fg << "@ ";
                }
            } else if (t & T_WALL) {
                std::cout << "\x1b[1;30m" << "W ";     // black 'W' on grey
            } else if (t & T_FINISH) {
                std::cout << FG_FIN << "F ";
            } else {
                std::cout << "  ";
            }
            std::cout << RESET;
        }
        std::cout << '\n';
    }
    if (!status.empty()) std::cout << status << '\n';
    std::cout.flush();
}

} // namespace gum
