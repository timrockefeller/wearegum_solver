#pragma once
#include "gum/board.hpp"
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace gum {

enum class Dir : std::uint8_t { Up = 0, Down = 1, Left = 2, Right = 3 };

inline const std::array<const char*, 4> kDirNames = {"Up", "Down", "Left", "Right"};
inline const std::array<char, 4>        kDirLetters = {'U', 'D', 'L', 'R'};

inline std::pair<int, int> dirDelta(Dir d) {
    switch (d) {
        case Dir::Up:    return {-1, 0};
        case Dir::Down:  return { 1, 0};
        case Dir::Left:  return { 0,-1};
        case Dir::Right: return { 0, 1};
    }
    return {0, 0};
}

struct State {
    std::vector<EntityType> types;
    std::vector<Pos>  positions;   // one per entity (index matches board.positions)
    std::vector<GumStickDir> stickDirs; // for a Gum: which side of an anchor it is
                                        // stuck to (GSD_UP means Gum sits directly
                                        // above the Stone/Wall it is attached to).
                                        // GSD_NONE = free (or, for Stones, always).
    std::vector<std::uint8_t> mudLocked; // 1 iff a free Gum is currently standing
                                         // on a MUD cell and thus cannot self-move
                                         // (it can still be pushed).

    bool operator==(const State& o) const {
        return o.hash() == hash();
    }

    std::string hash() const;
};

// Apply direction to `s` in-place using board rules.
// Returns true if any Gum actually moved.
bool applyMove(const Board& b, State& s, Dir d);

// A goal is reached iff every Gum sits on a Finish cell.
bool isSolved(const Board& b, const State& s);

// Initial state built from the map's '@' positions.
State initialState(const Board& b);

} // namespace gum
