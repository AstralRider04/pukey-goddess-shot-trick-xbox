# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors
"""The framed clips of @PlaySkillMovie (WB_MainGame_RunSkill) as 640 x 480 MPEG-2 for title/src/game/skill_movie.cpp.

The PC's clips are 16:9 with their picture frame drawn in and pure green where the scene shows through (BaseM_ChromaKeySimple).
With --keyed that green is taken out here, and the film stored for a cut by brightness: MPEG-2 keeps the colour at half the size, so a cut by
colour in the title leaves green along every edge, and the brightness at the full size. Where the scene shows through, the film is black; all
else is raised to LIFT and above. title/src/game/skill_movie.cpp undoes it. For 4:3 the height is kept: the frame's left and right sides (138 of 1920, to the end of its mitre)
stay at the screen's edges and the middle is cut from the centre, so the frame is whole and nothing is stretched. The clips'
sound tracks are silent, so none is kept.

With --centre: the 4:3 middle of a film without a frame. With --whole: all of it at 640 x 360 (the opening film).
With --over PICTURE: the film without its green, over that picture (the comics' films of hands).
With --wide: the whole 16:9 picture squeezed into 640 x 480, as NAME_w.mpg, for a console set to widescreen; --sound keeps the
track (the title's, the door's and the stairs' films play on its clock).

    make_movies.py --ffmpeg ffmpeg.exe --out title/data/movies --keyed kiss=.../T_PLAYER_PUKEYKISS_A.mp4 prayer=.../T_PLAYER_PRAY_SOUL_A.mp4
    make_movies.py --ffmpeg ffmpeg.exe --out title/data/movies --keyed --wide kiss=... prayer=...
    make_movies.py --ffmpeg ffmpeg.exe --out title/data/movies --centre --sound title=... door=... stairs=... fall=...
    make_movies.py --ffmpeg ffmpeg.exe --out title/data/movies --whole --sound opening=.../T_PRERENDER_OP_EN.mp4
    make_movies.py --ffmpeg ffmpeg.exe --out title/data/movies --wide --sound title=.../T_PRERENDER_TITLE.mp4 door=.../T_PRERENDER_DOOR_OPEN.mp4
        stairs=.../T_PRERENDER_TOILET_STAIRS.mp4
    make_movies.py --ffmpeg ffmpeg.exe --out title/data/movies --wide --rate 30 pukey=.../T_PRERENDER_PUKEY.mp4 painful=.../T_PRERENDER_PAINFUL.mp4
        memories=.../T_PRERENDER_PUKEY_CORRIDO.mp4 corridor=.../T_PRERENDER_CORRIDO.mp4
    make_movies.py --ffmpeg ffmpeg.exe --out title/data/movies --wide --over T_EVENT_030_025.png paper=.../T_EVENT_030_030.mp4
        souls=.../T_PLAYER_BLOODVOMIT_A.mp4
    make_movies.py --ffmpeg ffmpeg.exe --out title/data/movies --keyed [--wide] --rate 30 crime=.../T_PRERENDER_CRIME.mp4 punishment=.../T_PRERENDER_PUNISHMENT.mp4
"""
import argparse
import pathlib
import subprocess

import numpy as np

LIFT = 0.2  # (in skill_movie.cpp too)
SIDE, HEIGHT = 138, 1080
MIDDLE = HEIGHT * 4 // 3 - 2 * SIDE
COLOURS = "in_color_matrix=bt709:out_color_matrix=bt601"  # the clips are HD without saying so; the console's player takes MPEG-2 for SD

parser = argparse.ArgumentParser()
parser.add_argument("--ffmpeg", required=True)
parser.add_argument("--out", type=pathlib.Path, required=True)
parser.add_argument("--wide", action="store_true")
parser.add_argument("--centre", action="store_true")
parser.add_argument("--whole", action="store_true")
parser.add_argument("--sound", action="store_true")
parser.add_argument("--rate", default="24", help="pictures a second of a film without its sound")
parser.add_argument("--keyed", action="store_true")
parser.add_argument("--over", help="the picture to lay behind the film, whose green is taken out")
parser.add_argument("clips", nargs="+", metavar="NAME=FILE")
arguments = parser.parse_args()
if arguments.keyed:
    COLOURS = "out_color_matrix=bt601"  # (its pictures come from keyed() in red, green and blue)
graph = (f"scale=1920:{HEIGHT}:flags=lanczos:{COLOURS},split=3[a][b][c];[a]crop={SIDE}:{HEIGHT}:0:0[l];"
         f"[b]crop={MIDDLE}:{HEIGHT}:{(1920 - MIDDLE) // 2}:0[m];[c]crop={SIDE}:{HEIGHT}:{1920 - SIDE}:0[r];"
         "[l][m][r]hstack=3,scale=640:480:flags=lanczos,format=yuv420p[v]")
if arguments.wide:
    graph = f"scale=640:480:flags=lanczos:{COLOURS},format=yuv420p[v]"
    if arguments.over:
        graph = (f"[0:v]scale=640:480:flags=lanczos:in_color_matrix=bt709,format=gbrp,chromakey=0x13FF08:0.22:0.08,despill=green[f];"
                 f"[1:v]scale=640:480:flags=lanczos,format=gbrp[b];[b][f]overlay=shortest=1:format=gbrp,scale=out_color_matrix=bt601,format=yuv420p[v]")
elif arguments.centre:
    graph = f"crop=ih*4/3:ih,scale=640:480:flags=lanczos:{COLOURS},format=yuv420p[v]"
elif arguments.whole:
    graph = f"scale=640:360:flags=lanczos:{COLOURS},format=yuv420p[v]"


def keyed(source, write):
    """The film's pictures, 1920 x 1080: the colour by how much it covers, raised to LIFT where it does."""
    size = 1920 * HEIGHT * 3
    read = subprocess.Popen([arguments.ffmpeg, "-v", "error", "-i", source, "-vf", f"scale=1920:{HEIGHT}:flags=lanczos:in_color_matrix=bt709", "-f", "rawvideo",
                             "-pix_fmt", "rgb24", "-"], stdout=subprocess.PIPE)
    while len(data := read.stdout.read(size)) == size:
        film = np.frombuffer(data, np.uint8).reshape(HEIGHT, 1920, 3).astype(np.float32) / 255
        green = np.clip(2 * (film[..., 1] - film[..., 0] - film[..., 2]), 0, 1)  # how green: the key's (19, 255, 8) is 1
        film *= (1 - green)[..., None]
        film[..., 1] = np.maximum(film[..., 1] - green, 0)
        film = LIFT * (1 - green)[..., None] + (1 - LIFT) * film
        write((film * 255 + 0.5).astype(np.uint8).tobytes())
    if read.wait() != 0:
        raise SystemExit(f"{source}: ffmpeg stopped")


sound = ["-map", "0:a", "-c:a", "mp2", "-ar", "48000", "-b:a", "192k"] if arguments.sound else ["-an", "-r", arguments.rate]
arguments.out.mkdir(parents=True, exist_ok=True)
for clip in arguments.clips:
    name, _, source = clip.partition("=")
    target = arguments.out / f"{name}{'_w' if arguments.wide else ''}.mpg"
    given = ["-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"1920x{HEIGHT}", "-r", "24", "-i", "-"] if arguments.keyed else ["-i", source]
    make = [arguments.ffmpeg, "-v", "error", "-y", *given, *(["-loop", "1", "-i", arguments.over] if arguments.over else []), "-filter_complex", graph, "-map", "[v]", *sound,
                    "-c:v", "mpeg2video", "-q:v", "4", "-maxrate", "5M", "-bufsize", "1835k", "-g", "12", "-bf", "0", "-f", "mpeg", str(target)]
    if arguments.keyed:
        with subprocess.Popen(make, stdin=subprocess.PIPE) as encoder:
            keyed(source, encoder.stdin.write)
        if encoder.returncode != 0:
            raise SystemExit(f"{target}: ffmpeg stopped")
    else:
        subprocess.run(make, check=True)
    print(f"{target}: {target.stat().st_size} bytes")
