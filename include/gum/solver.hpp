#pragma once
#include "gum/board.hpp"
#include "gum/game.hpp"
#include <optional>
#include <vector>

namespace gum {

struct Solution {
    std::vector<Dir> moves;   // shortest sequence
    int              expanded = 0; // states popped from queue
    int              visited  = 0; // unique states seen
};

// BFS shortest path. Returns std::nullopt if unsolvable.
// Gums are treated as indistinguishable (positions canonicalised).
std::optional<Solution> solve(const Board& b, const State& start,
                              int maxStates = 2'000'000);

} // namespace gum
