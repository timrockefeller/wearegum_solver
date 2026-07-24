# We Are Gum Solver

What a hard game. Help me, Lord LLM.

[Steam](https://store.steampowered.com/app/4105470?snr=5000_5100__) page.

## Build

```
mkdir build
cd build
cmake ..
```

## Usage

```
gum <map.txt> [--solve] [--step <letters>]
  --solve        Print the shortest solution and exit.
  --step LLRD    Apply the given step letters (U/D/L/R,
                 case-insensitive) starting from the initial
                 state, printing a plain-ASCII dump after each
                 step. Non-interactive; ideal for testing.
```
