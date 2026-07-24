# We Are Gum Solver

> **Spoiler alert:** This is a solver for the puzzle game **We Are Gum** on
> [Steam](https://store.steampowered.com/app/4105470?snr=5000_5100__). Using it
> will find the shortest solution to any level and **ruin the puzzle for you**.
> If you actually want to *play* the game, stop reading now. You have been
> warned. 🫠

What a hard game. Help me, Lord LLM.

## What is We Are Gum?

You control a blob (or several blobs) of sentient chewing gum. Every turn you
pick a direction (Up / Down / Left / Right) and **all free Gums slide** that
way until they hit something. The goal of every level is to get **every Gum
onto a Finish tile (`F`) at the same time**.

The tricky part is the physics:

- **Stones (`S`)** are heavy. A free Gum that rams into a Stone (or a Wall)
  gets *stuck* to it — it can no longer slide on its own, but it will be
  **pushed** if something shoves it from behind.
- **Walls (`W`)** are permanent, immovable anchors. Gums stick to them just
  like Stones.
- **Mud (`M`)** is sticky ground. A free Gum standing on Mud can't initiate a
  slide by itself, but it *can* be pushed by another Gum.
- Clusters of stuck/pushed objects move as one rigid block, so you can
  drag a whole train of Gums + Stones around by nudging it from the right
  side.

That's the whole game. The challenge is chaining these slides, sticks and
pushes into the right sequence.

## Map format

Maps are plain text grids. Whitespace between cells is ignored. Each cell is
either a single character or a bracketed group `[...]` that ORs terrain and
entities together.

| Char | Meaning                          |
|------|----------------------------------|
| `.`  | Wall / block — cannot be entered |
| `*`  | Floor — walkable ground          |
| `F`  | Finish — a goal tile             |
| `M`  | Mud — sticky ground              |
| `W`  | Wall — permanent immovable anchor |
| `@`  | A free Gum                       |
| `S`  | A Stone                          |
| `u/d/l/r` | A Gum pre-stuck to a wall/stone in that direction |

Bracketed cells combine flags, e.g. `[*@]` is "floor with a free Gum on it" and
`[*F]` is "floor with a finish". A bare entity char (`@`, `S`, `u/d/l/r`) is
implicitly floor. Rows may have different lengths; missing cells are padded
with walls.

Example (a tiny two-Gum level with mud):

```
. . . . . . .
. * [*@] M [*@] * .
. . . . . . .
```

## Build

Requires CMake 3.15+ and a C++17 compiler.

```
mkdir build
cd build
cmake ..
cmake --build .
```

The build produces an executable `gum` (or `gum.exe` on Windows), linked
against the `gumcore` static library.

## Usage

```
gum <map.txt> [--solve] [--step <letters>]
  --solve        Print the shortest solution and exit.
  --step LLRD    Apply the given step letters (U/D/L/R or W/A/S/D,
                 case-insensitive) starting from the initial state,
                 printing a plain-ASCII dump after each step.
                 Non-interactive; ideal for testing.
```

### Interactive mode

Run with just a map file to play (or poke at) the level:

```
./gum maps/simple.txt
```

Controls (type a letter then Enter):

| Key | Action                                   |
|-----|------------------------------------------|
| `w`/`a`/`s`/`d` | Move Up / Left / Down / Right     |
| `u` | Undo last move                           |
| `r` | Reset to initial state                   |
| `x` | Solve from the current state (BFS)       |
| `p` | Play back the buffered solution          |
| `h` | Show help                                |
| `q` | Quit                                     |

### Examples

Find the shortest solution to a level:

```
$ ./gum maps/simple.txt --solve
Solution (12 moves, 342 states, 3ms): RDRURDRDLDLU
```

Replay a step sequence and watch the board after each move:

```
$ ./gum maps/mud.txt --step RUL
== initial ==
...
== step 1 'R' (Right) moved ==
...
```

## How the solver works

`--solve` runs a **breadth-first search** over game states to find the
shortest move sequence. Key implementation notes (see `src/solver.cpp` and
`src/game.cpp`):

- **State canonicalisation:** Gums are indistinguishable, so two states that
  differ only by permuting identical Gums are treated as equal. This is done
  by sorting the per-entity `(row, col, stuck, mud)` tuples before hashing
  (`State::hash`), which keeps the search space small.
- **Move resolution:** a single turn is a fixed-point computation that (1)
  builds clusters via union-find (free Gums are lone clusters; Gums stuck to
  the same Stone/Wall share a cluster; Walls get synthetic clusters), (2)
  decides which clusters can clear their target strip, and (3) propagates
  "pushed" status forward from free-Gum initiators so rigid chains move
  together.
- **Sticking:** a free Gum that *fails* to advance and is head-on against a
  static Stone/Wall becomes stuck to it (`stickDirs` records which side). A
  Gum that merely glides alongside an anchor does **not** stick — sticking
  requires a genuine head-on collision.
- The search deliberately does **not** prune non-moving turns, because a
  "blocked" turn can still be state-changing (a Gum may stick to something).
  Duplicate states are filtered by the `seen` map.

## Project layout

```
include/gum/   headers (board, game, render, solver)
src/           implementation (parser, game, solver, render, main)
maps/          example levels
```

## License

Do whatever you want with it. Just don't blame it when the game stops being fun.
