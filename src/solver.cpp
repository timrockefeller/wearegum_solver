#include "gum/solver.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <queue>
#include <string>
#include <unordered_map>

namespace gum {

namespace {

// Canonical key: Gums are indistinguishable, so we sort (row, col, stuck)
// tuples. Encoded compactly to make hashing fast.
std::string canonKey(const State& s, int cols) {
    return s.hash();
}

} // namespace

std::optional<Solution> solve(const Board& b, const State& start, int maxStates) {
    if (isSolved(b, start)) return Solution{};

    struct Node { State s; int parent; std::uint8_t dir; };
    std::vector<Node> nodes;
    nodes.reserve(1024);
    std::unordered_map<std::string, int> seen;
    seen.reserve(4096);

    nodes.push_back({start, -1, 0});
    seen.emplace(canonKey(start, b.cols), 0);

    std::queue<int> q;
    q.push(0);
    Solution sol;

    while (!q.empty()) {
        int cur = q.front(); q.pop();
        ++sol.expanded;

        for (int di = 0; di < 4; ++di) {
            Dir d = static_cast<Dir>(di);
            State ns = nodes[cur].s;
            // NOTE: we deliberately do NOT skip when applyMove returns false.
            // A "no-op" turn can still be state-changing — for example a Gum
            // that fails to advance may attach itself to a Stone (stickDirs
            // changes, positions do not). Duplicate states are naturally
            // filtered by the `seen` map below via the canonical hash.
            applyMove(b, ns, d);

            auto key = canonKey(ns, b.cols);
            if (seen.find(key) != seen.end()) continue;

            int idx = static_cast<int>(nodes.size());
            nodes.push_back({std::move(ns), cur, static_cast<std::uint8_t>(di)});
            seen.emplace(std::move(key), idx);

            if (isSolved(b, nodes.back().s)) {
                // Reconstruct
                std::vector<Dir> path;
                for (int k = idx; k != 0; k = nodes[k].parent) {
                    path.push_back(static_cast<Dir>(nodes[k].dir));
                }
                std::reverse(path.begin(), path.end());
                sol.moves    = std::move(path);
                sol.visited  = static_cast<int>(nodes.size());
                return sol;
            }

            if ((int)nodes.size() >= maxStates) {
                sol.visited = static_cast<int>(nodes.size());
                return std::nullopt;
            }
            q.push(idx);
        }
    }
    sol.visited = static_cast<int>(nodes.size());
    return std::nullopt;
}

} // namespace gum
