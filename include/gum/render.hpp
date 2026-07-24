#pragma once
#include "gum/board.hpp"
#include "gum/game.hpp"
#include <string>

namespace gum {

// ANSI-colored board to stdout. Uses background color for terrain and
// overlays entities on top (`@` for Gum, `F` visible via magenta bg).
void render(const Board& b, const State& s, const std::string& statusLine = "");

} // namespace gum
