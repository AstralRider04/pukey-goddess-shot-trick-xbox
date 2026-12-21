# 720p (experimental)

Experimental, and left as it is since 2026-12-21: the game is made for 640 x 480. It needs a console with 128 MB. Level 1 holds 30 frames a second, levels 2
to 4 run at 18 to 20. The mix under Speed was not built.

`make HD=yes` (with a folder of its own: `XODK_BUILD_DIR=build/...`) draws 1280 x 720, always in widescreen, with two colour
buffers. `title/src/graphics/screen.hpp` holds the size; the layouts stay in units of 640 x 480. Without `HD=yes` the picture is 640 x 480 as before.

## Memory

The GPU reads only the first 64 MB, on a console with 128 MB too.

| | 640 x 480 | 1280 x 720 |
|---|---|---|
| Screen: 3 colour buffers and depth; 2 at 720p | 4.7 MB | 10.5 MB |
| The scene to a texture, with depth (levels 2 to 4, the strong drink's pulse) | 2.3 MB | 7.0 MB |
| The look's two pictures (`overlaid`, levels 3 and 4; `plain`, levels 2 to 4) | 1.2 MB each | 3.5 MB each |

- GPU memory reserved at most in the speed test (480p, console, the bar and the matches): 25.4, 28.9, 30.1 and 31.3 MB at levels 1 to 4, beside the
  screen's own buffers and the 3 MB push buffer.
- Least memory free there, of 128 MB: 84.7, 79.0, 77.7 and 77.2 MB. By subtraction a console with 64 MB would have 13 to 21 MB left at 480p.
- At full 720p, on the console with 128 MB: 30.1, 40.8, 44.4 and 47.4 MB reserved at levels 1 to 4; least free 74.1, 61.3, 57.4 and 56.3 MB. The look's
  pictures were made at every level. A console with 64 MB would be short of 3 to 8 MB at levels 2 to 4 and have 10 MB left at level 1.
- In the emulator, which gives a title 64 MB, levels 3 and 4 ran at 720p without their look. Likely there was no room for its pictures.

## Speed

Full 720p on the console (2026-12-21, 02:01, all 16 steps). 30 frames a second need 33.3 ms. The CPU took 14.8 ms or less.

| | 480p GPU | 720p GPU | 720p fps | Mix, worked out |
|---|---|---|---|---|
| Level 1: door, shelves, counter, turning | 14.6 to 17.3 ms | 23.1 to 26.2 ms | 30.0 | not needed |
| Level 1: match | 10.6 ms | 14.5 ms | 54.0 | not needed |
| Level 2: door, counter, turning | 19.2, 20.5 ms | 45.0, 45.3 ms | 20.0 | 29.5, 29.6 ms |
| Level 2: match | 16.1 ms | 42.1 ms | 19.7 | 25.2 ms |
| Level 3: door, counter, turning | 19.6, 20.9 ms | 46.2, 46.8 ms | 19.4, 20.0 | 28.5, 28.9 ms |
| Level 3: match | 17.0 ms | 49.8 ms | 18.3 | 30.9 ms |
| Level 4: door, counter, turning | 20.3, 21.6 ms | 48.8, 49.7 ms | 18.4, 18.8 | 29.2, 29.6 ms |
| Level 4: match | 16.6 ms | 49.2 ms | 18.2 | 28.1 ms |

- Level 1 holds 30 at full 720p. The other levels do not: their colour tables alone take 10 to 20 ms there, 3 to 7 ms at 480p.
- The mix: the bar, the scoreboard and the colour tables at 640 x 480, enlarged, then Femme, the glasses, the numbers and the text over it at 1280 x 720.
  Femme takes no colour table (docs/look.md), so she can come after it. Its column is the 720p time with the bar's, the scoreboard's and the tables' 480p
  times put in. Enlarging the picture is not counted, and the times are averages: level 3's match has the least room.
