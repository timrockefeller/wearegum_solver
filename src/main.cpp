#include "gum/board.hpp"
#include "gum/game.hpp"
#include "gum/render.hpp"
#include "gum/solver.hpp"

#include <chrono>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace gum;

namespace {

void printHelp() {
    std::cout <<
        "\nControls (type a letter then Enter):\n"
        "  w / a / s / d   move Up / Left / Down / Right\n"
        "  u               undo last move\n"
        "  r               reset to initial state\n"
        "  x               solve (BFS shortest path)\n"
        "  p               play the solved solution\n"
        "  h               show this help\n"
        "  q               quit\n";
}

std::string movesToString(const std::vector<Dir>& mv) {
    std::string out;
    out.reserve(mv.size());
    for (Dir d : mv) out.push_back(kDirLetters[(int)d]);
    return out;
}

std::optional<Dir> keyToDir(char c) {
    // Interactive mode uses w/a/s/d for movement; 'u' is undo and is handled
    // by the caller, not here. --step mode uses stepLetterToDir instead.
    switch (c) {
        case 'w': case 'W': return Dir::Up;
        case 's': case 'S': return Dir::Down;
        case 'a': case 'A': return Dir::Left;
        case 'd':           return Dir::Right;
        default: return std::nullopt;
    }
}

// Parse one step letter for --step mode. Case-insensitive; recognizes
// U/D/L/R and (as a convenience) W/A/S/D too.
std::optional<Dir> stepLetterToDir(char c) {
    switch (c) {
        case 'U': case 'u': case 'W': case 'w': return Dir::Up;
        case 'D': case 'd': case 'S': case 's': return Dir::Down;
        case 'L': case 'l': case 'A': case 'a': return Dir::Left;
        case 'R': case 'r':                     return Dir::Right;
        default: return std::nullopt;
    }
}

// Plain ASCII (no ANSI, no screen clear) dump of the board + state. This is
// the machine-friendly view used by `--step` so tests can grep/diff it.
//
// Legend:
//   '#' T_BLOCK       'W' T_WALL       'M' T_MUD (empty)      'F' T_FINISH
//   '.' plain floor
//   'S' Stone         '@' free Gum     '^' Gum stuck UP-of-anchor
//   'v' stuck DOWN    '<' stuck LEFT   '>' stuck RIGHT
//   '*' free Gum on Mud (uppercase mud/finish overlays override the entity
//   character only when the cell is unoccupied)
void dumpPlain(const Board& b, const State& s, std::ostream& os) {
    // Build occupancy: cell -> entity index.
    std::vector<int> occ(b.rows * b.cols, -1);
    for (int i = 0; i < (int)s.positions.size(); ++i) {
        auto [r, c] = s.positions[i];
        if (r >= 0 && r < b.rows && c >= 0 && c < b.cols) {
            occ[r * b.cols + c] = i;
        }
    }
    for (int r = 0; r < b.rows; ++r) {
        for (int c = 0; c < b.cols; ++c) {
            const auto  t = b.at(r, c).terrain;
            const int   i = occ[r * b.cols + c];
            char ch;
            if (i >= 0) {
                if (s.types[i] == ET_STONE) {
                    ch = 'S';
                } else {
                    switch (s.stickDirs[i]) {
                        case GSD_UP:    ch = '^'; break;
                        case GSD_DOWN:  ch = 'v'; break;
                        case GSD_LEFT:  ch = '<'; break;
                        case GSD_RIGHT: ch = '>'; break;
                        default:
                            ch = (i < (int)s.mudLocked.size() && s.mudLocked[i])
                                 ? '*' : '@';
                            break;
                    }
                }
            } else if (t & T_BLOCK)  ch = '#';
            else if  (t & T_WALL)    ch = 'W';
            else if  (t & T_FINISH)  ch = 'F';
            else if  (t & T_MUD)     ch = 'M';
            else if  (t & T_FLOOR)   ch = '.';
            else                     ch = ' ';
            os << ch;
        }
        os << '\n';
    }
    // Per-entity detail line (indices match parse order) — makes it easy
    // to assert cluster / stick state precisely in tests.
    for (int i = 0; i < (int)s.positions.size(); ++i) {
        const char* kind = (s.types[i] == ET_STONE) ? "STONE" : "GUM  ";
        const char* sd = "-";
        switch (s.stickDirs[i]) {
            case GSD_UP: sd = "U"; break;
            case GSD_DOWN: sd = "D"; break;
            case GSD_LEFT: sd = "L"; break;
            case GSD_RIGHT: sd = "R"; break;
            default: break;
        }
        int mud = (i < (int)s.mudLocked.size()) ? s.mudLocked[i] : 0;
        os << "  e" << i << " " << kind
           << " (" << s.positions[i].first << "," << s.positions[i].second << ")"
           << " stick=" << sd << " mud=" << mud << '\n';
    }
}

int runStepMode(const Board& board, State state, const std::string& steps) {
    std::cout << "== initial ==\n";
    dumpPlain(board, state, std::cout);
    for (size_t k = 0; k < steps.size(); ++k) {
        char c = steps[k];
        if (c == ' ' || c == '\t' || c == ',') continue;
        auto d = stepLetterToDir(c);
        if (!d) {
            std::cerr << "Unknown step letter '" << c << "' at index " << k
                      << " (expected one of U/D/L/R)\n";
            return 2;
        }
        bool moved = applyMove(board, state, *d);
        std::cout << "== step " << (k + 1) << " '" << c << "' ("
                  << kDirNames[(int)*d] << ") "
                  << (moved ? "moved" : "blocked")
                  << (isSolved(board, state) ? " SOLVED" : "")
                  << " ==\n";
        dumpPlain(board, state, std::cout);
    }
    return isSolved(board, state) ? 0 : 3;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr <<
            "Usage: gum <map.txt> [--solve] [--step <letters>]\n"
            "  --solve        Print the shortest solution and exit.\n"
            "  --step LLRD    Apply the given step letters (U/D/L/R,\n"
            "                 case-insensitive) starting from the initial\n"
            "                 state, printing a plain-ASCII dump after each\n"
            "                 step. Non-interactive; ideal for testing.\n";
        return 1;
    }
    std::string  mapPath = argv[1];
    bool         solveOnly = false;
    std::string  stepScript;
    bool         hasStep = false;
    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--solve") {
            solveOnly = true;
        } else if (a == "--step") {
            if (i + 1 >= argc) {
                std::cerr << "--step requires an argument (e.g. --step LL)\n";
                return 1;
            }
            stepScript = argv[++i];
            hasStep = true;
        } else {
            std::cerr << "Unknown argument: " << a << "\n";
            return 1;
        }
    }

    Board board;
    try { board = parseMapFile(mapPath); }
    catch (const std::exception& e) {
        std::cerr << e.what() << "\n"; return 1;
    }
    bool hasGum = false;
    for (auto t : board.types) if (t == ET_GUM) { hasGum = true; break; }
    if (!hasGum) {
        std::cerr << "Map has no Gums ('@').\n"; return 1;
    }

    State state    = initialState(board);
    State original = state;

    if (hasStep) {
        // Batch mode: apply given step sequence and dump state after each step.
        // Runs first (before --solve) so `--step ... --solve` still exits after
        // the step dump; combining both isn't currently supported and would
        // just make output confusing.
        return runStepMode(board, state, stepScript);
    }

    if (solveOnly) {
        auto t0  = std::chrono::steady_clock::now();
        auto sol = solve(board, state);
        auto ms  = std::chrono::duration_cast<std::chrono::milliseconds>(
                       std::chrono::steady_clock::now() - t0).count();
        if (!sol) { std::cout << "No solution.\n"; return 2; }
        std::cout << "Solution (" << sol->moves.size() << " moves, "
                  << sol->visited << " states, " << ms << "ms): "
                  << movesToString(sol->moves) << "\n";
        return 0;
    }

    std::vector<State> history;
    std::vector<Dir>   pendingSolution;
    std::string        status = "Ready. Type 'h' for help.";
    render(board, state, status);
    printHelp();

    std::string line;
    while (std::cout << "\n> " && std::getline(std::cin, line)) {
        if (line.empty()) continue;
        char c = line[0];

        if (c == 'q' || c == 'Q') break;
        if (c == 'h' || c == 'H') { printHelp(); continue; }

        if (c == 'r' || c == 'R') {
            state = original;
            history.clear();
            status = "Reset.";
        } else if (c == 'u' || c == 'U') {
            if (history.empty()) status = "Nothing to undo.";
            else { state = history.back(); history.pop_back(); status = "Undo."; }
        } else if (c == 'x' || c == 'X') {
            auto t0  = std::chrono::steady_clock::now();
            auto sol = solve(board, state);
            auto ms  = std::chrono::duration_cast<std::chrono::milliseconds>(
                          std::chrono::steady_clock::now() - t0).count();
            std::ostringstream ss;
            if (!sol) { ss << "No solution from current state."; pendingSolution.clear(); }
            else {
                pendingSolution = sol->moves;
                ss << "Solved in " << sol->moves.size() << " moves ("
                   << ms << "ms, " << sol->visited << " states): "
                   << movesToString(sol->moves)
                   << "  \xe2\x80\x94 press 'p' to play.";
            }
            status = ss.str();
        } else if (c == 'p' || c == 'P') {
            if (pendingSolution.empty()) status = "No solution buffered. Press 'x' first.";
            else {
                for (Dir d : pendingSolution) {
                    history.push_back(state);
                    applyMove(board, state, d);
                    render(board, state, std::string("Playing... last=") + kDirLetters[(int)d]);
                    std::this_thread::sleep_for(std::chrono::milliseconds(180));
                }
                status = isSolved(board, state) ? "Solved!" : "Playback done.";
            }
        } else if (auto dir = keyToDir(c)) {
            history.push_back(state);
            bool moved = applyMove(board, state, *dir);
            status = moved ? std::string("Moved ") + kDirNames[(int)*dir]
                           : "Blocked.";
            if (isSolved(board, state)) status += "  \xe2\x80\x94 Solved!";
        } else {
            status = "Unknown command. 'h' for help.";
        }

        render(board, state, status);
    }
    std::cout << "Bye.\n";
    return 0;
}
