# Making the data files from your copy of the game

The repository holds the program and the tools, and no files of the game. `tools/convert.py` makes the 901 files of `title/data` from the
game installed in your Steam library. It was tested with version 1.0.2 of the game on Windows 11.

## What to install

| What | Why |
| --- | --- |
| The game, from Steam | Everything comes out of it. |
| Python 3.12 and `pip install -r tools/requirements.txt` | The tools. |
| WSL with Ubuntu (`wsl --install -d Ubuntu`), and in it `sudo apt install gcc g++` | Three small programs of ours are built there. |
| .NET SDK 10 | Builds `tools/exporter`, which reads the game's packages with CUE4Parse. |
| ffmpeg and vgmstream-cli | Films and sounds. Put them on the PATH or in `assets/programs`. |
| UE4SS in the game's folder | Lets the tools ask the running game where everything stands. |
| A graphics card with OpenGL 4.3 | The light of the rooms is baked on it. |

The game's packages are packed with Oodle. The game has its unpacker inside its own program, so the tools need it as a file:
`oo2core_N_win64.dll`. Many games bring one. `convert.py` looks through your Steam libraries and Program Files, and asks for `--oodle FILE` if there is none.

## Running it

```
python tools/convert.py
```

1. It builds its programs and finds the game.
2. It puts a small UE4SS mod (`tools/console_mod`) into the game and asks you to start it, press Continue and stand in the bar.
   Press Enter in the console window then, and leave the game alone for a few minutes. It takes 168 pictures of two rooms from 12 places. The game's window may be behind others, but not minimised.
3. Close the game when it says so. The mod is taken out again.
4. The rest runs by itself.

A step that is done is not done again. `--list` shows the steps, `--again films,rooms` repeats some. What each job said is in `assets/logs`.

Continue makes the game save, as it always does. Nothing else of your save is touched, but copy it first if you care about it:
`%USERPROFILE%\AppData\LocalLow\AllianceArts\PUKEY_GODDESS_SHOT_TRICK`.

## What your save changes

The rooms are made from the game as it stands when you run the converter. All the paintings are hung for it, whatever your save says. A candle that has gone out in your save stays dark on the XBox.

## How a room is made

The game has no baked light: `r.AllowStaticLighting` is off, and so are Lumen and reflections. Each surface is lit by the lights that shine on it.

1. `scene_dump.lua` and `material_dump.lua` write down every mesh, its place and its materials, as the running game has them.
2. The exporter gets those meshes and textures out of the packages.
3. `capture_tour.py` takes pictures of Femme's room and the restroom, with Femme, the sprites and the screen effects hidden.
4. `cook.py` thins the meshes to within 1.5 mm, lays out lightmaps and writes a `.pkl`. `light.py` works out the light: the lamps, their shadows,
   what shines by itself, the game's two ways of shading and its film curve. The highlight is the mean of 64 places to stand, because a lightmap
   cannot follow the player. Femme's room takes its light from the pictures (`bake.py`), and so does the restroom's frozen mirror.
5. In the bar, `nodraw.py` drops the triangles that cannot be seen from any place the player can stand, then those in `tools/marks`, which were
   marked by hand in `tools/viewer/pkl.html`. A mark is the centre of a triangle and the way it faces.
6. `lmpack.py` packs the lightmaps.
7. `make_matchbar.py` takes the part of the bar a match shows. Then `thin_scene.py` thins both: each model moves no further than 4 pixels of a
   480p screen, seen from the nearest place to stand (0.5 for the goblet, 1.5 for the hourglass, the parchment and the coins). Mark faces by hand in
   `assets/cooked/bar_whole.pkl` or `matchbar_whole.pkl`, not in the thinned ones in `title/data`.
8. `make_glow.py` makes the outlines of the things you can use.
9. `join_draws.py` joins the draws of the bar and of the match's part that have the same texture, lightmap page and material, where that saves more than
   the triangles outside the view cost. For the bar, `see_from.py` first looks from every 5 cm of the floor. The triangles are put in 4096 parts, and
   the `SEEN` section says which parts can be seen from each quarter metre; the title sends only those. What it saw is kept in `assets/see_from.npz` while the bar's triangles stay the same.

The format is described at the top of `tools/cook.py`.
