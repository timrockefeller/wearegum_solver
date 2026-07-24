#include "gum/board.hpp"

#include <cctype>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace gum {

namespace {

// Apply one map character to a cell + Board's entity lists. Returns false
// on an unknown char. The Board is passed by reference because '@', 'S',
// 'u/d/l/r' contribute a new entity (position + type + stick-direction),
// whereas '.', '*', 'F', 'M', 'W' only tweak the cell's terrain bitmask.
bool applyChar(char c, Cell& cell, Board& b, int r, int col) {
    switch (c) {
        case '.': cell.terrain |= T_BLOCK;  return true;
        case '*': cell.terrain |= T_FLOOR;  return true;
        case 'F': cell.terrain |= T_FINISH; return true;
        case 'M': cell.terrain |= T_MUD;    return true;
        case 'W': cell.terrain |= T_WALL;   return true;
        case '@':
        {
            b.positions.emplace_back(r, col);
            b.types.emplace_back(ET_GUM);
            b.gumStickDirs.emplace_back(GSD_NONE);
            return true;
        }
        case 'S':
        {
            b.positions.emplace_back(r, col);
            b.types.emplace_back(ET_STONE);
            b.gumStickDirs.emplace_back(GSD_NONE);
            return true;
        }
        case 'u':
        {
            b.positions.emplace_back(r, col);
            b.types.emplace_back(ET_GUM);
            b.gumStickDirs.emplace_back(GSD_UP);
            return true;
        }
        case 'd':
        {
            b.positions.emplace_back(r, col);
            b.types.emplace_back(ET_GUM);
            b.gumStickDirs.emplace_back(GSD_DOWN);
            return true;
        }
        case 'l':
        {
            b.positions.emplace_back(r, col);
            b.types.emplace_back(ET_GUM);
            b.gumStickDirs.emplace_back(GSD_LEFT);
            return true;
        }
        case 'r':
        {
            b.positions.emplace_back(r, col);
            b.types.emplace_back(ET_GUM);
            b.gumStickDirs.emplace_back(GSD_RIGHT);
            return true;
        }
        default:  return false;
    }
}

// Split into logical rows without stripping empty lines except leading/trailing.
std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : text) {
        if (c == '\n') { out.push_back(cur); cur.clear(); }
        else if (c != '\r') cur.push_back(c);
    }
    if (!cur.empty()) out.push_back(cur);
    while (!out.empty() && out.back().find_first_not_of(" \t") == std::string::npos)
        out.pop_back();
    while (!out.empty() && out.front().find_first_not_of(" \t") == std::string::npos)
        out.erase(out.begin());
    return out;
}

// Parse a single line into a flat sequence of cells. Entity characters
// (`@`, `S`, `u/d/l/r`) contribute to the Board's entity lists but do
// not by themselves add terrain — a Gum/Stone sits on some terrain the
// map author provided (typically bracketed, e.g. `[*@]`). For convenience,
// a bare entity char is implicitly floor.
std::vector<Cell> parseRow(const std::string& line, int r,
                           Board& board, std::string& err) {
    std::vector<Cell> row;
    size_t i = 0;
    while (i < line.size()) {
        char c = line[i];
        if (c == ' ' || c == '\t') { ++i; continue; }

        Cell cell{};
        int  col = static_cast<int>(row.size());

        auto isEntityChar = [](char ch) {
            return ch == '@' || ch == 'S' ||
                   ch == 'u' || ch == 'd' || ch == 'l' || ch == 'r';
        };

        if (c == '[') {
            ++i;
            bool sawEntity  = false;
            bool sawTerrain = false;
            while (i < line.size() && line[i] != ']') {
                char cc = line[i++];
                if (cc == ' ' || cc == '\t') continue;
                if (!applyChar(cc, cell, board, r, col)) {
                    err = "Unknown char '" + std::string(1, cc) +
                          "' inside brackets at row " + std::to_string(r + 1);
                    return {};
                }
                if (isEntityChar(cc)) sawEntity  = true;
                else                  sawTerrain = true;
            }
            if (i >= line.size()) {
                err = "Unclosed '[' at row " + std::to_string(r + 1);
                return {};
            }
            ++i; // consume ']'
            if (sawEntity && !sawTerrain) cell.terrain |= T_FLOOR;
            // Reject combinations that make no gameplay sense: a wall/block
            // cell cannot also host an entity or a Finish (silently allowing
            // this makes the puzzle unsolvable with no visible cause).
            if ((cell.terrain & T_BLOCK) &&
                (sawEntity || (cell.terrain & T_FINISH))) {
                err = "'.' cannot combine with an entity or 'F' at row " +
                      std::to_string(r + 1) + " col " +
                      std::to_string(col + 1) +
                      " (a wall can't hold entities or a Finish)";
                return {};
            }
            // A T_WALL cell already acts as a permanent Stone-anchor; it
            // must not also carry an entity (an entity would either be a
            // Gum standing on the same tile as a Wall — nonsensical — or
            // a Stone competing with the Wall).
            if ((cell.terrain & T_WALL) && sawEntity) {
                err = "'W' cannot combine with an entity at row " +
                      std::to_string(r + 1) + " col " +
                      std::to_string(col + 1);
                return {};
            }
        } else {
            if (!applyChar(c, cell, board, r, col)) {
                err = "Unknown char '" + std::string(1, c) +
                      "' at row " + std::to_string(r + 1);
                return {};
            }
            if (isEntityChar(c)) cell.terrain |= T_FLOOR;
            ++i;
        }
        row.push_back(cell);
    }
    return row;
}

} // namespace

Board parseMap(const std::string& text, std::string* errOut) {
    Board b;
    std::string err;
    auto lines = splitLines(text);
    if (lines.empty()) { if (errOut) *errOut = "empty map"; return b; }

    std::vector<std::vector<Cell>> rows;
    rows.reserve(lines.size());
    for (size_t i = 0; i < lines.size(); ++i) {
        auto row = parseRow(lines[i], static_cast<int>(i), b, err);
        if (!err.empty()) { if (errOut) *errOut = err; return {}; }
        rows.push_back(std::move(row));
    }

    b.rows = static_cast<int>(rows.size());
    b.cols = 0;
    for (auto& r : rows) b.cols = std::max(b.cols, (int)r.size());

    b.cells.assign(b.rows * b.cols, Cell{});
    for (int r = 0; r < b.rows; ++r) {
        for (int c = 0; c < (int)rows[r].size(); ++c) {
            b.at(r, c) = rows[r][c];
        }
        // Pad short rows with T_BLOCK so the grid is rectangular.
        for (int c = (int)rows[r].size(); c < b.cols; ++c) {
            b.at(r, c).terrain = T_BLOCK;
        }
    }
    return b;
}

Board parseMapFile(const std::string& path) {
    std::ifstream in(path);
    if (!in) throw std::runtime_error("Cannot open map: " + path);
    std::stringstream ss; ss << in.rdbuf();
    std::string err;
    Board b = parseMap(ss.str(), &err);
    if (!err.empty()) throw std::runtime_error("Parse error: " + err);
    return b;
}

} // namespace gum
