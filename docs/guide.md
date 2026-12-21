# Playing it: from your Steam copy to the XBox

This repository has no files of the game in it. You make them yourself from your own copy, build the program, and copy both to the
console or open them in xemu. Each step below says what to install and what to type. The details of the converter are in
[convert.md](convert.md).

## What you need

- **The game on Steam**, version 1.0.2, installed on a Windows 10 or 11 PC.
- **An XBox**, 64 or 128 MB, with a dashboard that runs homebrew and an FTP server.
- **About 3 GB free** on the PC: 1.6 GB of working files, 550 MB of finished data, 550 MB for the disc image.
- **A graphics card with OpenGL 4.3.** The rooms' light is worked out on it.

## 1. Install the tools

On Windows:

| What | Where from | What for |
| --- | --- | --- |
| Python 3.12 | python.org | Runs the converter. |
| .NET SDK 10 | dotnet.microsoft.com | Builds the tool that reads the game's packages. |
| ffmpeg | ffmpeg.org | Films. |
| vgmstream-cli | vgmstream.org | Sounds and voices. |
| UE4SS v4 (experimental build) | github.com/UE4SS-RE/RE-UE4SS, releases | Lets the converter ask the running game where things stand. |
| WSL with Ubuntu 26.04 | `wsl --install -d Ubuntu` in a Windows terminal | Builds the XBox program and three small tools. |

Put ffmpeg and vgmstream-cli on the PATH, or in `assets/programs` in this folder. To install UE4SS, unpack it into the game's
`PUKEY_GODDESS_SHOT_TRICK\Binaries\Win64` folder, next to `PUKEY_GODDESS_SHOT_TRICK-Win64-Shipping.exe`. The first start of the game after
that can crash; start it again.

In this folder, in a Windows terminal:

```
python -m venv tools\.venv
tools\.venv\Scripts\pip install -r tools\requirements.txt
```

In Ubuntu (WSL):

```
sudo apt install clang-21 lld-21 llvm-21 make python3 binutils gcc g++
```

Then download the XODK SDK, `xodk_v0.1.14_linux_x86_64.zip`, from github.com/kooscode/xodk (releases), and unpack it anywhere. The folder you
need later is the one holding `xodk.mk`.

## 2. Back up your save

The converter starts the game and presses Continue, which makes the game save, as it always does. Nothing else in your save is changed,
but copy the folder first:

```
%USERPROFILE%\AppData\LocalLow\AllianceArts\PUKEY_GODDESS_SHOT_TRICK
```

## 3. Make the data files

In this folder, in a Windows terminal:

```
tools\.venv\Scripts\python tools\convert.py
```

It finds the game and the programs by itself. If one is missing it stops and names it, with the option to point at it (for example
`--ffmpeg C:\ffmpeg\bin\ffmpeg.exe`). Partway through it asks you to start the game, press
Continue and stand in the bar. Press Enter in the terminal then and leave the game alone. It takes 168 pictures of two rooms, which
needs a few minutes. The game's window may be behind other windows, but not minimised. Close the game when the terminal says so. The rest
runs by itself.

On a PC with a 24-thread processor the whole run took 19 minutes, 10 of them for the rooms. If it stops, run the same command again: the
steps that are done are not done again. What each job printed is in `assets/logs`.

The rooms come out as your save has them. A candle that has gone out in your save stays dark on the XBox.

## 4. Build the program

In Ubuntu (WSL), with this folder reached through `/mnt/c/...` or `/mnt/d/...`:

```
cd title
make iso XODK_SDK=/path/to/xodk
```

`/path/to/xodk` is the SDK folder that holds `xodk.mk`. The build writes two things:

- `title/build/xbox/`: `default.xbe` and the `data` folder, for a console.
- `title/build/PUKEY_Bar_3D/PUKEY_Bar_3D.iso`: the disc image, for xemu.

## 5. Play it

**On a console:** copy the whole `title/build/xbox` folder, `default.xbe` and `data` together, over FTP to a folder your dashboard lists
(for example `F:\Apps\PUKEY Bar 3D`). Start it from the dashboard.

**In xemu, on the PC:** set up xemu as its own guide says (it needs files from your own console). Then Machine, Load Disc, and pick
`PUKEY_Bar_3D.iso`.

The game saves on the XBox's hard disk, under its own title ID (1A57CA11). Your PC save is not used.

## When something goes wrong

| What you see | What to do |
| --- | --- |
| The converter asks for `oo2core_N_win64.dll` | The game's packages are packed with Oodle. Many games have that file in their folder; name one with `--oodle FILE`. |
| "five black pictures in a row" | The game's window was minimised. Restore it and run the converter again. |
| "UE4SS did not write its class layouts" | UE4SS is not in the game's folder, or the game crashed on its first start. Check step 1 and start the game again. |
| "no g++ in WSL's Ubuntu" | Install the Ubuntu packages from step 1. |
| "Python lacks ..." | Run the converter with `tools\.venv\Scripts\python`, or install `tools\requirements.txt` into the Python you use. |

## Not made yet

The staff roll and some effects in the story's scenes. `make HD=yes` builds a 1280 x 720 version: it is experimental, needs 128 MB, and runs levels 2 to 4 at 18 to 20 frames a second ([hd.md](hd.md)).
