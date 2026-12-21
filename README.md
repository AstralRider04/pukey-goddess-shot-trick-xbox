# PUKEY GODDESS SHOT TRICK for the original XBox

A fan-made port of the PC game to the 2001 XBox, written in C++ on [XODK](https://github.com/kooscode/xodk). It has the bar in 3D, the
story's four levels with their endings, the trick cards, and 99 Showdowns in Hell.

It runs on a console with 64 or 128 MB of memory, and in xemu. On a console, at 640 x 480, matches run at 57 to
60 frames a second and the bar at 56 to 60 on level 1 and 46 to 52 on levels 2 to 4 (the speed test of 2026-12-21).

**No file of the game is in this repository:** no art, music, voices or program code. The notes in `docs/` describe how the game works and quote a few of its
lines. You need your own copy on Steam; the tools here read it and make the files the
XBox program loads. This project has no connection to Alliance Arts.

## Building

**Step by step, from installing the tools to playing on a console or in xemu: [docs/guide.md](docs/guide.md).**

1. Make the data files: [docs/convert.md](docs/convert.md).
2. Build the program in WSL with LLVM 21 and the XODK SDK:

   ```
   cd title
   make iso XODK_SDK=/path/to/xodk
   ```

`make DEBUG=yes` adds the debug menu. The other flags, most of them for tests, are listed in `title/Makefile`.
`make HD=yes` draws in 1280 x 720. It is experimental: it needs 128 MB, and levels 2 to 4 run at 18 to 20 frames a second (`docs/hd.md`).

## What is where

- `title/`: the program. In `title/src`: `system/` (sound, films, saves, the pad), `graphics/` (the rooms, the UI and the screen effects),
  `game/` (the match, its rules, the souls, the bar and the story) and `menus/` (the title, the settings and the screens between matches).
- `tools/`: what makes the data files. `convert.py` runs all of them.
- `docs/`: how the PC game's matches, sounds and screen effects work, as far as they were read for this port.

Not made yet: the staff roll and some effects in the story's scenes. The test flags in `title/Makefile` and the
names in the code can give away parts of the story.

## Licence

MIT, see [LICENSE](LICENSE). It covers the code here, not the game, whose art, music, voices and text belong to its makers.
