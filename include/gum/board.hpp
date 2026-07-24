#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace gum {

using Pos = std::pair<int, int>; // (row, col)

enum GumStickDir :std::uint8_t {
    GSD_NONE,
    GSD_UP,
    GSD_DOWN,
    GSD_LEFT,
    GSD_RIGHT,
};

enum EntityType : std::uint8_t {
    ET_GUM,
    ET_STONE,
};

enum Terrain : std::uint8_t {
    T_BLOCK   = 1 << 0, // '.'  wall / cannot enter
    T_FLOOR   = 1 << 1, // '*'  walkable
    T_FINISH  = 1 << 2, // 'F'  goal
    T_MUD     = 1 << 3, // 'M'  sticky — free Gums standing on it can't self-move
    T_WALL    = 1 << 4, // 'W'  permanent Stone-like anchor: acts as an immovable
                        //      Stone for pushing/cluster logic and can hold Gums
                        //      stuck to it, but never moves itself.
};

// A cell's terrain is a bitmask; bracketed cells OR the flags together.
// T_BLOCK dominates: if set, the cell is impassable regardless of others.
struct Cell {
    std::uint8_t terrain = 0;
};

struct Board {
    int rows = 0;
    int cols = 0;
    // terrain
    std::vector<Cell> cells;         // row-major
    // entities
    std::vector<Pos>  positions;      // where other entities appear in the map
    std::vector<EntityType> types;
    std::vector<GumStickDir> gumStickDirs;

    const Cell& at(int r, int c) const { return cells[r * cols + c]; }
    Cell&       at(int r, int c)       { return cells[r * cols + c]; }

    bool inBounds(int r, int c) const {
        return r >= 0 && c >= 0 && r < rows && c < cols;
    }
    bool isBlock(int r, int c) const {
        return !inBounds(r, c) || (at(r, c).terrain & T_BLOCK);
    }
};

// Parse a map file. Grammar (per row):
//   cell   := singleChar | '[' chars+ ']'
//   Any whitespace between cells is ignored.
//   Recognized chars: '.', '*', 'F', 'M', '@'.
// Rows may differ in length; missing cells are treated as T_BLOCK.
Board parseMap(const std::string& text, std::string* err = nullptr);
Board parseMapFile(const std::string& path);

} // namespace gum
