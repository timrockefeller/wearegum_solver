#include "gum/game.hpp"

#include <algorithm>
#include <cstring>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace gum {

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

namespace {

inline long long keyRC(int r, int c, int cols) {
    return static_cast<long long>(r) * cols + c;
}

// A Gum that runs head-on into an anchor stops on the anchor's `-d` side.
// GumStickDir encodes "which side of the anchor the Gum sits on", so we
// map d → opposite side. Example: pressing Up moves the Gum upward until
// it hits an anchor directly above; the Gum ends up just below the anchor,
// i.e. on its DOWN side → GSD_DOWN.
inline GumStickDir stickSideAfterMove(Dir d) {
    switch (d) {
        case Dir::Up:    return GSD_DOWN;
        case Dir::Down:  return GSD_UP;
        case Dir::Left:  return GSD_RIGHT;
        case Dir::Right: return GSD_LEFT;
    }
    return GSD_NONE;
}

// Convert GumStickDir into the (dr, dc) offset that takes you from the anchor
// to the Gum. GSD_UP => Gum is one row above the anchor.
inline std::pair<int, int> stickOffset(GumStickDir sd) {
    switch (sd) {
        case GSD_UP:    return {-1, 0};
        case GSD_DOWN:  return { 1, 0};
        case GSD_LEFT:  return { 0,-1};
        case GSD_RIGHT: return { 0, 1};
        default:        return { 0, 0};
    }
}

} // namespace

// ---------------------------------------------------------------------------
// Initial state / goal test
// ---------------------------------------------------------------------------

State initialState(const Board& b) {
    State s;
    s.positions  = b.positions;
    s.types      = b.types;
    s.stickDirs  = b.gumStickDirs;
    s.mudLocked.assign(s.positions.size(), 0);
    // A Gum that starts life on a Mud tile is immediately locked.
    for (size_t i = 0; i < s.positions.size(); ++i) {
        if (s.types[i] != ET_GUM) continue;
        auto [r, c] = s.positions[i];
        if (b.at(r, c).terrain & T_MUD) s.mudLocked[i] = 1;
    }
    return s;
}

bool isSolved(const Board& b, const State& s) {
    for (size_t i = 0; i < s.positions.size(); ++i) {
        if (s.types[i] != ET_GUM) continue;
        auto [r, c] = s.positions[i];
        if (!(b.at(r, c).terrain & T_FINISH)) return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Move resolution
// ---------------------------------------------------------------------------
//
// One turn, direction `d`:
//   1. Build clusters. A cluster is a maximal group that will move together:
//        - every Stone entity is a cluster seed;
//        - every Wall terrain cell is a cluster seed (permanently static);
//        - every Gum with stickDirs != GSD_NONE gets unioned into the cluster
//          of the anchor cell it points at.
//      Free Gums (stickDirs == GSD_NONE) are each their own cluster.
//   2. Decide which clusters actually move this turn. A cluster is movable iff
//        - it contains no Wall tile, AND
//        - it isn't the "stone family" refusing input (Stones/Walls never
//          initiate motion — but a Stone cluster can move if it is pushed by
//          a free Gum, transitively), AND
//        - for every occupied cell (r,c) in the cluster, the target cell
//          (r+dr, c+dc) is either in-bounds & not T_BLOCK & not a Wall, AND
//          it is either empty of entities, part of the same cluster, or part
//          of another cluster that will also move.
//      Mud-locked free Gums are treated like a Stone cluster: they don't
//      initiate motion, but can be pushed. Free Gums standing on non-mud tiles
//      are "initiators" — they want to move by themselves.
//   3. Fixed-point iterate to find the maximal movable set.
//   4. Apply moves atomically.
//   5. Any free Gum that ended up on a Mud tile becomes mud-locked.
//   6. Sticking: every free Gum that did NOT move this turn (i.e. its own
//      attempt to advance was blocked) checks its (+d) neighbour; if that
//      neighbour is an anchor (Stone / Wall / another stuck Gum) that also
//      did not move, the Gum sticks to it with stickDirs = -d (Gum sits on
//      the `-d` side of the anchor). A Gum that moved this turn never
//      sticks, even if it ends up adjacent to a static anchor — sticking
//      requires a genuine head-on collision, not a same-direction glide.
//
// Note on step 1's Wall handling: Wall is a terrain, not an entity. We give
// each Wall cell its own synthetic cluster id so that Gums stuck to a Wall
// share that id and become immovable together with the Wall.
// ---------------------------------------------------------------------------

bool applyMove(const Board& b, State& s, Dir d) {
    const auto [dr, dc] = dirDelta(d);
    const int  n        = static_cast<int>(s.positions.size());
    const int  cols     = b.cols;

    // ------------------------------------------------------------------
    // Step 1: cluster assignment via union-find.
    //
    // Cluster ids 0..n-1 are entity clusters (one per entity). Ids n..n+W-1
    // are per-Wall-cell synthetic clusters, discovered lazily below.
    // ------------------------------------------------------------------
    std::vector<int> parent;
    parent.reserve(n + 16);
    for (int i = 0; i < n; ++i) parent.push_back(i);

    // Wall cell -> synthetic cluster id.
    std::unordered_map<long long, int> wallCluster;

    auto find = [&](int x) {
        while (parent[x] != x) { parent[x] = parent[parent[x]]; x = parent[x]; }
        return x;
    };
    auto unite = [&](int a, int c) {
        a = find(a); c = find(c);
        if (a != c) parent[a] = c;
    };
    auto wallIdAt = [&](int r, int c) {
        long long k = keyRC(r, c, cols);
        auto it = wallCluster.find(k);
        if (it != wallCluster.end()) return it->second;
        int id = static_cast<int>(parent.size());
        parent.push_back(id);
        wallCluster.emplace(k, id);
        return id;
    };

    // Occupancy map: (r,c) -> entity index. Also mark which cells host anchors.
    std::unordered_map<long long, int> occ;
    occ.reserve(n * 2);
    for (int i = 0; i < n; ++i) {
        occ[keyRC(s.positions[i].first, s.positions[i].second, cols)] = i;
    }

    // Union each stuck Gum with the anchor sitting at (gum - stickOffset).
    // stickOffset returns the offset from the anchor to the Gum (e.g. GSD_UP
    // => (-1, 0), meaning "Gum is one row above the anchor"), so we must
    // SUBTRACT it to walk back from the Gum to the anchor.
    // The anchor is either a Stone entity, a Wall terrain cell, or another
    // already-stuck Gum (which is itself part of some anchor's cluster —
    // union-find will collapse the whole chain into one root regardless of
    // the order we process them in).
    for (int i = 0; i < n; ++i) {
        if (s.types[i] != ET_GUM || s.stickDirs[i] == GSD_NONE) continue;
        auto [gr, gc]   = s.positions[i];
        auto [odr, odc] = stickOffset(s.stickDirs[i]);
        int ar = gr - odr, ac = gc - odc;
        if (!b.inBounds(ar, ac)) continue; // shouldn't happen for a valid map
        if (b.at(ar, ac).terrain & T_WALL) {
            unite(i, wallIdAt(ar, ac));
            continue;
        }
        auto it = occ.find(keyRC(ar, ac, cols));
        if (it == occ.end()) continue;
        int j = it->second;
        if (s.types[j] == ET_STONE) {
            unite(i, j);
        } else if (s.types[j] == ET_GUM && s.stickDirs[j] != GSD_NONE) {
            // Chained stick: rely on union-find transitivity.
            unite(i, j);
        }
    }

    // ------------------------------------------------------------------
    // Step 2/3: decide which clusters move.
    //
    // Per-cluster data:
    //   - initiator: true if the cluster is a lone free Gum that isn't
    //     mud-locked. Non-initiators still move if pushed.
    //   - anchored : true if the cluster contains any Wall cell OR is
    //     already known immovable transitively. Anchored clusters never move.
    //   - members  : entity indices in the cluster (walls have no entity).
    //   - cells    : all cells occupied by the cluster (entity cells + wall
    //     cells). Used to test the target strip against T_BLOCK / other
    //     clusters.
    // ------------------------------------------------------------------
    struct ClusterInfo {
        bool               anchored   = false; // contains a Wall
        bool               initiator  = false; // a free non-mud-locked Gum
        std::vector<int>   entities;           // entity indices
        std::vector<Pos>   cells;              // all occupied cells
    };
    std::unordered_map<int, ClusterInfo> clusters;

    for (int i = 0; i < n; ++i) {
        int  root = find(i);
        auto& ci  = clusters[root];
        ci.entities.push_back(i);
        ci.cells.push_back(s.positions[i]);
    }
    for (auto& [k, wid] : wallCluster) {
        int  root = find(wid);
        auto& ci  = clusters[root];
        ci.anchored = true;
        int r = static_cast<int>(k / cols);
        int c = static_cast<int>(k % cols);
        ci.cells.emplace_back(r, c);
    }
    // Classify initiator clusters: a cluster is an "initiator" iff it
    // consists of exactly one entity that is a free (unstuck) Gum and that
    // Gum is not currently mud-locked. All Stone-bearing clusters, all
    // Wall-bearing clusters, and all mud-locked-Gum clusters are pushed-only.
    for (auto& [root, ci] : clusters) {
        if (ci.anchored) continue;
        if (ci.entities.size() == 1) {
            int i = ci.entities[0];
            if (s.types[i] == ET_GUM && s.stickDirs[i] == GSD_NONE
                && !s.mudLocked[i]) {
                ci.initiator = true;
            }
        }
    }

    // Cell -> cluster root, for target lookup during the fixed point.
    std::unordered_map<long long, int> cellCluster;
    cellCluster.reserve(clusters.size() * 4);
    for (auto& [root, ci] : clusters) {
        for (auto& [r, c] : ci.cells) cellCluster[keyRC(r, c, cols)] = root;
    }

    // A non-initiator, non-anchored cluster can only move if some initiator
    // is pushing into it (directly or transitively). We express this as: a
    // cluster is "movable" iff its target strip is clear AND (it is either
    // an initiator OR at least one of its cells is targeted by another
    // movable cluster).
    //
    // Implementing "pushed by" purely from the movable-set is subtle, so we
    // instead run two fixed points:
    //   (a) Determine the set of clusters whose target strip is *clear*
    //       (all target cells are either in-bounds/non-block/non-wall AND
    //       either empty, same-cluster, or part of an already-clear cluster).
    //   (b) Within that clear set, propagate "pushed" from initiators: a
    //       non-initiator cluster is pushed iff some clear cluster whose
    //       target strip overlaps this cluster is itself moving.
    //
    // These two together handle chains like [free-gum] -> [stone-cluster] ->
    // [mud-locked-gum] -> [empty].

    std::unordered_set<int> canMove;   // clusters whose strip is clear
    std::vector<int> roots;
    roots.reserve(clusters.size());
    for (auto& [root, ci] : clusters) roots.push_back(root);

    auto stripClear = [&](int root, const std::unordered_set<int>& movingSet) {
        const auto& ci = clusters[root];
        if (ci.anchored) return false;
        for (auto& [r, c] : ci.cells) {
            int nr = r + dr, nc = c + dc;
            if (!b.inBounds(nr, nc)) return false;
            if (b.at(nr, nc).terrain & T_BLOCK) return false;
            if (b.at(nr, nc).terrain & T_WALL)  return false;
            auto it = cellCluster.find(keyRC(nr, nc, cols));
            if (it == cellCluster.end()) continue; // empty target cell
            int other = it->second;
            if (other == root) continue;           // moving into own tail
            if (!movingSet.count(other)) return false;
        }
        return true;
    };

    // Fixed point (a): maximal set of clusters with clear strips.
    bool changed = true;
    while (changed) {
        changed = false;
        for (int r : roots) {
            if (canMove.count(r) || clusters[r].anchored) continue;
            if (stripClear(r, canMove)) { canMove.insert(r); changed = true; }
        }
    }

    // Fixed point (b): only clusters "reached" from an initiator actually move.
    // We propagate movement forward along the push graph: cluster A pushes
    // cluster B iff A's target strip overlaps B's cells.
    std::unordered_set<int> willMove;
    for (int r : roots) {
        if (canMove.count(r) && clusters[r].initiator) willMove.insert(r);
    }
    changed = true;
    while (changed) {
        changed = false;
        for (int a : roots) {
            if (!willMove.count(a)) continue;
            const auto& ca = clusters[a];
            for (auto& [r, c] : ca.cells) {
                int nr = r + dr, nc = c + dc;
                auto it = cellCluster.find(keyRC(nr, nc, cols));
                if (it == cellCluster.end()) continue;
                int b_root = it->second;
                if (b_root == a) continue;
                if (!canMove.count(b_root)) continue;
                if (willMove.insert(b_root).second) changed = true;
            }
        }
    }

    // ------------------------------------------------------------------
    // Step 4: apply.
    // ------------------------------------------------------------------
    std::vector<char> moved(n, 0);
    for (int r : willMove) {
        for (int i : clusters[r].entities) {
            s.positions[i].first  += dr;
            s.positions[i].second += dc;
            moved[i] = 1;
        }
    }

    // ------------------------------------------------------------------
    // Step 5: refresh mud lock for free Gums (both movers and stayers).
    // A stuck Gum ignores mud entirely, so we only touch stickDirs == NONE.
    // ------------------------------------------------------------------
    for (int i = 0; i < n; ++i) {
        if (s.types[i] != ET_GUM) continue;
        if (s.stickDirs[i] != GSD_NONE) { s.mudLocked[i] = 0; continue; }
        auto [r, c] = s.positions[i];
        s.mudLocked[i] = (b.at(r, c).terrain & T_MUD) ? 1 : 0;
    }

    // ------------------------------------------------------------------
    // Step 6: sticking. A free Gum sticks to an anchor iff BOTH parties
    // are static this turn:
    //   * the Gum itself failed to move (moved[i] == 0), i.e. it truly
    //     "ran into" something rather than travelling alongside it;
    //   * the +d neighbour is an anchor (Stone entity / Wall terrain /
    //     another stuck Gum) that also did not move this turn.
    //
    // Rationale: the sticking judgement is made only after the movement
    // resolution has finished, and it needs both objects to be at rest so
    // that we're detecting a genuine collision, not a same-direction
    // slide. If a Gum was pushed along together with a Stone, it did not
    // "hit" the Stone — it went with it.
    //
    // Note: when moved[i] == 0 the Gum was blocked by whatever sits at
    // its +d cell, which necessarily also failed to move, so !moved[j]
    // is implied. We still check it explicitly as a defensive guard.
    // ------------------------------------------------------------------
    occ.clear();
    for (int i = 0; i < n; ++i) {
        occ[keyRC(s.positions[i].first, s.positions[i].second, cols)] = i;
    }
    for (int i = 0; i < n; ++i) {
        if (s.types[i] != ET_GUM) continue;
        if (s.stickDirs[i] != GSD_NONE) continue;          // already stuck
        if (moved[i]) continue;                            // Gum itself must be static
        auto [r, c] = s.positions[i];
        int nr = r + dr, nc = c + dc;
        if (!b.inBounds(nr, nc)) continue;
        std::uint8_t t = b.at(nr, nc).terrain;
        // Only edges (T_WALL terrain or Stones) can anchor a Gum. Gums —
        // even ones already stuck to a cluster — are NOT anchors: attaching
        // to another Gum is not a game mechanic. This keeps the cluster's
        // Gum "membership" strictly determined by direct Stone/Wall contact
        // at the moment of failure to move.
        bool isAnchor = (t & T_WALL) != 0;
        if (!isAnchor) {
            auto it = occ.find(keyRC(nr, nc, cols));
            if (it != occ.end()) {
                int j = it->second;
                if (!moved[j] && s.types[j] == ET_STONE) {
                    isAnchor = true;
                }
            }
        }
        if (!isAnchor) continue;
        s.stickDirs[i] = stickSideAfterMove(d);
        // A stuck Gum ignores mud.
        s.mudLocked[i] = 0;
    }

    bool anyMoved = false;
    for (int i = 0; i < n; ++i) if (moved[i]) { anyMoved = true; break; }
    return anyMoved;
}

} // namespace gum

// ---------------------------------------------------------------------------
// State::hash — canonicalise by sorting the per-entity tuples so that
// indistinguishable Gums produce the same key regardless of storage order.
// ---------------------------------------------------------------------------

std::string gum::State::hash() const {
    const int n = static_cast<int>(positions.size());
    std::vector<std::uint64_t> v(n);
    for (int i = 0; i < n; ++i) {
        std::uint64_t idx = (std::uint64_t)(std::uint32_t)positions[i].first << 16
                          | (std::uint64_t)(std::uint32_t)positions[i].second;
        v[i] = (idx << 32)
             | ((std::uint64_t)types[i]      << 24)
             | ((std::uint64_t)stickDirs[i]  <<  8)
             | ((std::uint64_t)(mudLocked.empty() ? 0 : mudLocked[i]) & 0x1);
    }
    std::sort(v.begin(), v.end());
    std::string key(v.size() * sizeof(std::uint64_t), '\0');
    if (!v.empty()) std::memcpy(key.data(), v.data(), key.size());
    return key;
}
