# PUKEY GODDESS SHOT TRICK for the original XBox

A fan-made port of the PC game to the 2001 XBox, written in C++ on [XODK](https://github.com/kooscode/xodk). It has the bar in 3D, the
story's four levels with their endings, the trick cards, and 99 Showdowns in Hell.

It runs on a console with 64 or 128 MB of memory, and in xemu. In the speed test of 2026-12-21 on a console at 640 x 480, matches ran
at 57 to 60 frames a second. The bar ran at 56 to 60 on level 1 and at 46 to 52 on levels 2 to 4.

**This repository holds none of the game's files:** no art, music, voices or program code, apart from what the screenshots show. You need your own copy of the game on Steam
(version 1.0.2). The tools here read it and make the files the XBox program loads. The notes in `docs/` describe how the game works and
quote a few of its lines. This project has no connection to Alliance Arts.

## Screenshots

Taken in xemu at 640 x 480 in widescreen, all from level 1. Click one to see it full size.

<p align="center">
  <a href="docs/images/title.jpg"><img src="docs/images/title.jpg" width="29%" hspace="1.5%" vspace="1.5%" alt="The title screen" title="The title screen"></a>
  <a href="docs/images/bar.jpg"><img src="docs/images/bar.jpg" width="29%" hspace="1.5%" vspace="1.5%" alt="Femme behind the bar, seen while walking around" title="Femme behind the bar, seen while walking around"></a>
  <a href="docs/images/bottles.jpg"><img src="docs/images/bottles.jpg" width="29%" hspace="1.5%" vspace="1.5%" alt="Choosing the round's three bottles" title="Choosing the round's three bottles"></a>
  <a href="docs/images/cards.jpg"><img src="docs/images/cards.jpg" width="29%" hspace="1.5%" vspace="1.5%" alt="The trick cards in hand" title="The trick cards in hand"></a>
  <a href="docs/images/check.jpg"><img src="docs/images/check.jpg" width="29%" hspace="1.5%" vspace="1.5%" alt="The Check card's lighter" title="The Check card's lighter"></a>
  <a href="docs/images/toast.jpg"><img src="docs/images/toast.jpg" width="29%" hspace="1.5%" vspace="1.5%" alt="The toast with Femme" title="The toast with Femme"></a>
</p>

## Building

**Every step, from installing the tools to playing on a console or in xemu, is in [docs/guide.md](docs/guide.md).** In short:

1. Make the data files: [docs/convert.md](docs/convert.md).
2. Build the program in WSL with LLVM 21 and the XODK SDK:

   ```
   cd title
   make iso XODK_SDK=/path/to/xodk
   ```

The [releases](https://github.com/AstralRider04/pukey-goddess-shot-trick-xbox/releases) have the program on its own, so you can skip
step 2. They don't have the data: you still make that from your copy of the game.

`make DEBUG=yes` adds a debug menu on BACK. `title/Makefile` lists the other flags, most of them for tests. `make HD=yes` draws at
1280 x 720. It's experimental: it needs 128 MB, and levels 2 to 4 run at 18 to 20 frames a second ([docs/hd.md](docs/hd.md)).

## What is where

- `title/`: the program. `title/src` holds `system/` (sound, films, saves, the pad), `graphics/` (the rooms, the UI and the screen
  effects), `game/` (the match, its rules, the souls, the bar and the story) and `menus/` (the title, the settings and the screens
  between matches).
- `tools/`: the scripts that make the data files. `convert.py` runs all of them.
- `docs/`: how the PC game's matches, sounds, rooms and menus work, and what the port takes from each. [docs/res.md](docs/res.md) is the format of the screen layouts in `title/resource/ui`.

Two parts of the PC game aren't made yet: the staff roll, and some effects in the story's scenes. The test flags in `title/Makefile`
and the names in the code give away parts of the story.

## Licence

MIT, see [LICENSE](LICENSE). It covers the code here, not the game: its art, music, voices and text belong to its makers.
