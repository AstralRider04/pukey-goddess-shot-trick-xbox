# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes everything in title/data from your own installed copy of the game. docs/convert.md says what to install first.

    python tools/convert.py                      all that is not made yet
    python tools/convert.py --again films,rooms  those steps once more
    python tools/convert.py --list               the steps, and which are done

It looks for the programs it needs by itself and remembers them in assets/convert.json; name one it does not find with --game, --oodle,
--ffmpeg or --vgmstream. What each job says goes to assets/logs.
"""
import argparse
import concurrent.futures
import ctypes
import glob
import hashlib
import importlib.util
import io
import json
import os
import re
import shutil
import subprocess
import sys
import tarfile
import time
import urllib.request

TOOLS = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(TOOLS)
sys.path.insert(0, TOOLS)
import running_game  # noqa: E402

GAME = "PUKEY_GODDESS_SHOT_TRICK"
DATA, ASSETS, LOGS = os.path.join(ROOT, "title", "data"), os.path.join(ROOT, "assets"), os.path.join(ROOT, "assets", "logs")
SETTINGS = os.path.join(ASSETS, "convert.json")
EXPORTER = os.path.join(TOOLS, "exporter", "bin", "Release", "net10.0", "Exporter.exe")
USMAP = os.path.join(ASSETS, "game.usmap")
DUMPS, CAPTURES, COOKED = (os.path.join(ASSETS, *name) for name in (("dumps",), ("captures", "tour"), ("cooked",)))
SCENE, MATERIALS = os.path.join(DUMPS, "table.json"), os.path.join(DUMPS, "materials_table.json")
FILM, FAM = os.path.join(ASSETS, "film"), os.path.join(ASSETS, "ui_tex", "battle", "fam")
# meshoptimizer's source for tools/simplify: the commit, and the SHA-256 of its src files one after the other. Another version thins
# the meshes differently, and the marks in tools/marks would not fit them all.
MESHOPTIMIZER = ("67a14bf4845963b35b67f857234ab3baf62260d9", "1136d81deaaf99429b40682fdf240497885ebb8c73531e75903bdcffe097ed0c")

# The films: how tools/make_movies.py makes them, then NAME=FILE without .mp4.
FRAMED = ["kiss=T_PLAYER_PUKEYKISS_A", "prayer=T_PLAYER_PRAY_SOUL_A", "card_bell=T_PLAYER_BELL_A", "card_check=T_PLAYER_LIGHTER_A",
          "card_coin=T_PLAYER_COINTOSS_A_01", "card_doping=T_PLAYER_DOPING_A", "card_hammer=T_PLAYER_HAMMER_A", "card_icepick=T_PLAYER_ICEPICK_A",
          "card_pray=T_PLAYER_PRAY_A", "card_reset=T_PLAYER_RESETSHOT_A", "card_twohand=T_PLAYER_TWOHAND_A"]
SOUNDED = ["title=T_PRERENDER_TITLE", "door=T_PRERENDER_DOOR_OPEN", "stairs=T_PRERENDER_TOILET_STAIRS", "fall=T_PRERENDER_TOILET_STAIRS_DEATH"]
KEYS = ["crime=T_PRERENDER_CRIME", "punishment=T_PRERENDER_PUNISHMENT"]
FILMS = [
    (["--keyed"], FRAMED), (["--keyed", "--wide"], FRAMED),
    (["--centre", "--sound"], SOUNDED), (["--wide", "--sound"], SOUNDED),
    (["--whole", "--sound"], ["opening=T_PRERENDER_OP_EN"]),
    (["--wide", "--rate", "30"], ["pukey=T_PRERENDER_PUKEY", "painful=T_PRERENDER_PAINFUL", "memories=T_PRERENDER_PUKEY_CORRIDO", "corridor=T_PRERENDER_CORRIDO"]),
    (["--wide", "--over", os.path.join(FILM, "T_EVENT_030_025.png")], ["paper=T_EVENT_030_030", "souls=T_PLAYER_BLOODVOMIT_A"]),
    (["--keyed", "--rate", "30"], KEYS), (["--keyed", "--wide", "--rate", "30"], KEYS),
]
AREAS = ["bar", "corridor", "femme", "stairs", "restroom"]



class Failed(Exception):
    pass


def say(text):
    print(text, flush=True)


def wsl(path):
    path = os.path.abspath(path).replace("\\", "/")
    return f"/mnt/{path[0].lower()}{path[2:]}"


def job(name, command, **more):
    """Runs a program with its output in assets/logs/NAME.log."""
    os.makedirs(LOGS, exist_ok=True)
    path, start = os.path.join(LOGS, name + ".log"), time.monotonic()
    environment = dict(os.environ, PYTHONIOENCODING="utf-8", OMP_NUM_THREADS="1", OPENBLAS_NUM_THREADS="1", DOTNET_CLI_TELEMETRY_OPTOUT="1", **more)
    with open(path, "w", encoding="utf-8") as log:
        code = subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, env=environment, cwd=ROOT, check=False).returncode
    if code:
        with open(path, encoding="utf-8", errors="replace") as log:
            last = "\n      ".join(log.read().strip().splitlines()[-6:])
        raise Failed(f"{name} stopped ({code}), see {os.path.relpath(path, ROOT)}:\n      {last}")
    say(f"    {name}: {time.monotonic() - start:.0f} s")


def python(name, tool, *arguments):
    job(name, [sys.executable, os.path.join(TOOLS, tool), *map(str, arguments)])


def together(jobs, most):
    """Runs the jobs (functions) side by side, at most so many at once, and all of them even when one fails."""
    wrong = []
    with concurrent.futures.ThreadPoolExecutor(max(1, most)) as pool:
        for done in concurrent.futures.as_completed([pool.submit(each) for each in jobs]):
            if done.exception():
                wrong.append(str(done.exception()))
    if wrong:
        raise Failed("\n    ".join(wrong))


# ---- Finding what is installed

def steam_libraries():
    folders = []
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam") as key:
            folders.append(winreg.QueryValueEx(key, "SteamPath")[0])
    except (ImportError, OSError):
        pass
    for steam in list(folders):
        listed = os.path.join(steam, "steamapps", "libraryfolders.vdf")
        if os.path.exists(listed):
            with open(listed, encoding="utf-8", errors="replace") as f:
                folders += [path.replace("\\\\", "\\") for path in re.findall(r'"path"\s+"([^"]+)"', f.read())]
    return list(dict.fromkeys(os.path.normpath(folder) for folder in folders))


def find_game():
    for library in steam_libraries():
        folder = os.path.join(library, "steamapps", "common", GAME)
        if os.path.isdir(os.path.join(folder, GAME, "Content", "Paks")):
            return folder
    return None


def find_oodle():
    """The packer's library, which the game has inside its program: many other games bring it as a file."""
    places = [os.path.join(library, "steamapps", "common") for library in steam_libraries()]
    places += [os.environ.get(name) for name in ("ProgramFiles", "ProgramFiles(x86)")] + [os.path.join(ASSETS, "programs")]
    found = []
    for place in places:
        for folder, inside, files in os.walk(place or ""):
            if folder[len(place):].count(os.sep) >= 5:
                inside.clear()
            found += [os.path.join(folder, file) for file in files if re.fullmatch(r"oo2core_\d+_win64\.dll", file, re.I)]
    # Any version reads what an older one packed: the newest that this PC can load (some games bring one for ARM too).
    for path in sorted(found, key=lambda path: ("arm64" in path.lower(), -int(re.search(r"oo2core_(\d+)", path, re.I)[1]))):
        try:
            if ctypes.WinDLL(path).OodleLZ_Decompress:
                return path
        except (AttributeError, OSError):
            pass
    return None


def find_program(name):
    here = glob.glob(os.path.join(ASSETS, "programs", "**", name + ".exe"), recursive=True)
    return here[0] if here else shutil.which(name)


WANTED = {
    "game": (find_game, "the game's folder in Steam"),
    "oodle": (find_oodle, "a file called oo2core_N_win64.dll, which many games have in their folder"),
    "ffmpeg": (lambda: find_program("ffmpeg"), "ffmpeg.exe (ffmpeg.org)"),
    "vgmstream": (lambda: find_program("vgmstream-cli"), "vgmstream-cli.exe (vgmstream.org)"),
}


def locate(arguments):
    settings = {}
    if os.path.exists(SETTINGS):
        with open(SETTINGS, encoding="utf-8") as f:
            settings = json.load(f)
    missing = []
    for name, (find, what) in WANTED.items():
        path = getattr(arguments, name) or settings.get(name)
        if not path or not os.path.exists(path):
            path = find()
        if path and os.path.exists(path):
            settings[name] = os.path.abspath(path)
        else:
            missing.append(f"  --{name}: {what}")
    os.makedirs(ASSETS, exist_ok=True)
    with open(SETTINGS, "w", encoding="utf-8") as f:
        json.dump(settings, f, indent=1)
    if missing:
        raise Failed("not found, name where it is:\n" + "\n".join(missing))
    return settings


# ---- The steps

class Convert:
    def __init__(self, places, jobs, ready):
        self.game, self.oodle, self.ffmpeg, self.vgmstream = (places[name] for name in ("game", "oodle", "ffmpeg", "vgmstream"))
        self.jobs, self.ready = jobs, ready

    def programs(self):
        """the tools' own programs, built"""
        lacking = [name for name, module in (("numpy", "numpy"), ("pillow", "PIL"), ("scipy", "scipy"), ("moderngl", "moderngl"), ("xatlas", "xatlas"),
                                             ("trimesh", "trimesh"), ("pymeshlab", "pymeshlab"), ("rtree", "rtree")) if not importlib.util.find_spec(module)]
        if lacking:
            raise Failed(f"Python lacks {', '.join(lacking)}: {sys.executable} -m pip install -r tools/requirements.txt")
        if subprocess.run(["wsl.exe", "-d", "Ubuntu", "--", "g++", "--version"], capture_output=True, check=False).returncode:
            raise Failed("no g++ in WSL's Ubuntu: wsl --install -d Ubuntu, then in it: sudo apt install g++")
        local = os.path.join(TOOLS, ".dotnet", "dotnet.exe")
        dotnet = local if os.path.exists(local) else shutil.which("dotnet") or ""
        kits = subprocess.run([dotnet, "--list-sdks"], capture_output=True, text=True, check=False).stdout if dotnet else ""
        if not any(int(version) >= 10 for version in re.findall(r"^(\d+)\.", kits, re.M)):
            raise Failed("no .NET SDK 10 or later (dotnet.microsoft.com)")
        source = self.meshoptimizer()
        os.makedirs(os.path.join(ROOT, "build"), exist_ok=True)
        os.makedirs(os.path.join(ASSETS, "bin"), exist_ok=True)
        gcc = ["wsl.exe", "-d", "Ubuntu", "--"]
        together([
            lambda: job("build_exporter", [dotnet, "build", os.path.join(TOOLS, "exporter"), "-c", "Release"]),
            lambda: job("build_xbadpcm", gcc + ["gcc", "-O2", "-o", wsl(self.encoder()), wsl(os.path.join(TOOLS, "xbadpcm.c")), "-lm"]),
            lambda: job("build_lmpack", gcc + ["g++", "-O2", "-o", wsl(os.path.join(TOOLS, "lmpack.bin")), wsl(os.path.join(TOOLS, "lmpack.cpp"))]),
            lambda: job("build_simplify", gcc + ["g++", "-O2", "-I", wsl(source), "-o", wsl(os.path.join(ROOT, "build", "simplify")),
                                                 wsl(os.path.join(TOOLS, "simplify", "simplify.cpp"))] + [wsl(file) for file in glob.glob(os.path.join(source, "*.cpp"))]),
            lambda: job("build_reduce", gcc + ["g++", "-O2", "-I", wsl(source), "-o", wsl(os.path.join(ROOT, "build", "reduce")),
                                               wsl(os.path.join(TOOLS, "simplify", "reduce.cpp"))] + [wsl(file) for file in glob.glob(os.path.join(source, "*.cpp"))] + ["-pthread"]),
        ], self.jobs)

    @staticmethod
    def encoder():
        return os.path.join(ASSETS, "bin", "xbadpcm")

    @staticmethod
    def meshoptimizer():
        commit, digest = MESHOPTIMIZER
        source = os.path.join(ASSETS, "programs", f"meshoptimizer-{commit}", "src")
        if not os.path.isdir(source):
            with urllib.request.urlopen(f"https://codeload.github.com/zeux/meshoptimizer/tar.gz/{commit}") as answer:
                packed = answer.read()
            with tarfile.open(fileobj=io.BytesIO(packed)) as archive:
                archive.extractall(os.path.join(ASSETS, "programs"), filter="data")
        found = hashlib.sha256()
        for path in sorted(glob.glob(os.path.join(source, "*"))):
            with open(path, "rb") as f:
                found.update(f.read())
        if found.hexdigest() != digest:
            raise Failed(f"{source} is not the meshoptimizer it should be ({found.hexdigest()})")
        return source

    def running(self):
        """what only the running game can give: its class layouts, where everything stands, pictures of two rooms"""
        game = running_game.Game(self.game)
        started = game.running()
        if not started or not os.path.isdir(game.mod or ""):
            if started:
                raise Failed("close the game first, so that it finds the console mod when it starts")
            game.install()
        if not self.ready:
            say("    Start the game and press Continue. When you can walk around the bar, come back here.\n"
                "    Leave the game alone until this is done, a few minutes; its window may be behind others but not minimised.")
            input("    Press Enter here when you stand in the bar: ")
        where = game.run('local pc = FindFirstOf("PlayerController"); out(pc.Pawn and pc.Pawn:IsValid() and pc.Pawn:GetFullName() or "nobody")')
        if "BP_Player_Search" not in where:
            raise Failed(f"you are not walking around the bar (the game says: {where})")
        os.makedirs(DUMPS, exist_ok=True)
        before = time.time() - 2
        game.run("DumpUSMAP(); out('done')", 120)
        made = [path for folder in {game.ue4ss, game.binaries} for path in glob.glob(os.path.join(folder, "*.usmap")) if os.path.getmtime(path) >= before]
        if not made:
            raise Failed("UE4SS did not write its class layouts (.usmap)")
        shutil.move(made[0], USMAP)
        say("    " + game.script("capture_paintings.lua", "SHOW = true").replace("\n", "\n    "))
        try:
            for script, path in (("scene_dump.lua", SCENE), ("material_dump.lua", MATERIALS)):
                say("    " + game.script(script, f'DUMP_PATH = "{path}"'.replace("\\", "/")))
            job("captures", [sys.executable, os.path.join(TOOLS, "capture_tour.py"), self.game, CAPTURES, "--only", "walk-femme,walk-restroom"])
        finally:
            game.script("capture_paintings.lua", "SHOW = false")
        say("    You can close the game now.")
        if not self.ready:
            while game.running():
                time.sleep(1)
            game.remove()

    def extract(self):
        """the pictures, films, fonts and tables out of the game's packages"""
        with open(os.path.join(TOOLS, "game_files.json"), encoding="utf-8") as f:
            wanted = json.load(f)
        listed = os.path.join(ASSETS, "extract.txt")
        with open(listed, "w", encoding="utf-8", newline="\n") as f:
            for mode in ("texture", "texarray", "json", "raw"):
                for folder, paths in wanted[mode].items():
                    f.writelines(f"{mode}\t{folder}\t{f'{GAME}/Content/' if mode == 'raw' else '/Game/'}{path}\n" for path in paths)
            f.writelines(f"json\tmouth/voice\t{path}\n" for path in self.voices())
        from_game = [EXPORTER, self.game, USMAP, self.oodle]
        dotnet = {"DOTNET_ROOT": os.path.join(TOOLS, ".dotnet")} if os.path.isdir(os.path.join(TOOLS, ".dotnet")) else {}
        together([
            lambda: job("extract", from_game + [ASSETS, "--list", listed], **dotnet),
            lambda: job("extract_meshes", from_game + [os.path.join(ASSETS, "export"), SCENE, MATERIALS], **dotnet),
            lambda: python("text", "make_text.py", "--game", self.game, "--oodle", self.oodle),
        ], self.jobs)
        for font in glob.glob(os.path.join(ASSETS, "fonts", "*.ufont")):
            with open(font, "rb") as f:  # its length, then the font file
                data = f.read()[4:]
            with open(os.path.splitext(font)[0] + ".ttf", "wb") as f:
                f.write(data)

    def voices(self):
        """Her lines that the title has, for her lips (tools/make_mouth.py)."""
        import make_story_audio
        import ue_iostore
        music, found = make_story_audio.make_music, set()
        for path in ue_iostore.IoStore(os.path.join(self.game, music.UTOC)).entries:
            name, extension = os.path.splitext(path.rsplit("/", 1)[1])
            if extension == ".ubulk" and "/Content/Bacchus/Audio/Voice/" in path and any(name.startswith(prefix) for prefix in music.VOICE_NAMES):
                found.add("/Game/" + os.path.splitext(path.split("/Content/", 1)[1])[0])
        return sorted(found)

    def pictures(self):
        """the packs of pictures, her faces and lips, the look of the levels"""
        os.makedirs(os.path.join(ASSETS, "compare"), exist_ok=True)
        ffmpeg = ("--ffmpeg", self.ffmpeg)
        together([
            lambda: python("battle", "make_battle.py", *ffmpeg, "--jobs", max(1, self.jobs // 2)),
            lambda: python("ui", "make_ui.py", *ffmpeg, "--movie", os.path.join(FAM, "T_FAM_STANDBY_A_TYPEA_03.mp4"), "--boot-movie",
                           os.path.join(FAM, "T_FAM_STANDBY_A_TYPEC_07.mp4")),
            lambda: python("event", "make_event.py", *ffmpeg, "--movie", os.path.join(FILM, "T_EVENT_010_090.mp4")),
            lambda: python("faces", "make_faces.py", *ffmpeg, "--clips", FAM),
            lambda: python("paintings", "make_paintings.py", *ffmpeg, "--movies", FILM),
            *(lambda name=name: python(name, f"make_{name}.py") for name in ("story", "cardfx", "soul", "drunk", "look", "vials", "props")),
            lambda: python("mouth", "make_mouth.py", "--out", os.path.join(DATA, "mouth.bin")),
        ], self.jobs)

    def sound(self):
        """the songs, the sounds and the voices"""
        python("sound", "make_story_audio.py", "--jobs", self.jobs, "--game", self.game, "--oodle", self.oodle, "--vgmstream", self.vgmstream, "--encoder", self.encoder())

    def films(self):
        """the films"""
        os.makedirs(os.path.join(DATA, "movies"), exist_ok=True)
        together([lambda n=n, how=how, clip=clip: python("film_" + clip.split("=")[0] + f"_{n}", "make_movies.py", "--ffmpeg", self.ffmpeg, "--out", os.path.join(DATA, "movies"), *how,
                                                         clip.replace("=", "=" + FILM + os.sep) + ".mp4")
                  for n, (how, clips) in enumerate(FILMS) for clip in clips], self.jobs)

    def rooms(self):
        """the rooms in 3D, with their light"""
        preview = os.path.join(ASSETS, "preview", "match.glb")
        os.makedirs(os.path.dirname(preview), exist_ok=True)
        export = os.path.join(ASSETS, "export")
        python("scene", "scene.py", SCENE, export, preview, "--materials", MATERIALS)
        # (One after the other: each bake takes much of the graphics card.)
        for area in AREAS:
            python("cook_" + area, "cook.py", SCENE, export, preview[:-4] + "_materials.json", CAPTURES, COOKED, "--areas", area)
        together([lambda area=area: self.finish(area) for area in AREAS], self.jobs)
        # The marks made by hand name triangles of the whole bar: the match's part is taken from it before either is thinned.
        bar, matchbar = (os.path.join(DATA, name + ".pkl") for name in ("bar", "matchbar"))
        whole, whole_match = (os.path.join(COOKED, name + "_whole.pkl") for name in ("bar", "matchbar"))
        python("matchbar", "make_matchbar.py", whole, whole_match)
        python("thin_bar", "thin_scene.py", whole, os.path.join(COOKED, "bar", "parts.pkl"), SCENE, whole, bar, whole_match, matchbar)
        python("outlines", "make_glow.py", *(os.path.join(DATA, area + ".pkl") for area in ("bar", "restroom", "femme")))
        for kind, name in (("walk", "bar"), ("match", "matchbar")):  # (last: the outlines are made from the draws as they were cooked)
            at, apart = os.path.join(DATA, name + ".pkl"), os.path.join(COOKED, name + "_apart.pkl")
            os.replace(at, apart)
            python("join_" + name, "join_draws.py", kind, apart, at)

    @staticmethod
    def finish(area):
        """A cooked room without what nobody can see and its light packed, into title/data; the bar is still to be thinned."""
        at = os.path.join(COOKED, area + ".pkl")

        def then(step, tool, *arguments):
            nonlocal at
            made = os.path.join(COOKED, f"{area}_{step}.pkl")
            python(f"{step}_{area}", tool, *(made if argument == "OUT" else at if argument == "IN" else argument for argument in arguments))
            at = made

        if area == "bar":
            seen = os.path.join(COOKED, "bar_seen.npz")
            python("seen_bar", "nodraw.py", "analyse", at, seen)
            then("trimmed", "nodraw.py", "apply", "IN", seen, "OUT")
            python("glow_bar", "glow.py", os.path.join(COOKED, "bar", "pool.png"), at)
        if area != "restroom":
            then("packed", "lmpack.py", "IN", "OUT")
        marks = os.path.join(TOOLS, "marks", area + ".json")
        if os.path.exists(marks):
            then("marked", "nodraw.py", "marks", "IN", marks, "OUT")
        shutil.copyfile(at, os.path.join(COOKED, "bar_whole.pkl") if area == "bar" else os.path.join(DATA, area + ".pkl"))


STEPS = ["programs", "running", "extract", "pictures", "sound", "films", "rooms"]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name, (_, what) in WANTED.items():
        parser.add_argument("--" + name, help=what)
    parser.add_argument("--again", default="", help="steps to do once more: " + ", ".join(STEPS))
    parser.add_argument("--only", default="", help="do these steps and no others")
    parser.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 4) // 2), help="programs at once")
    parser.add_argument("--ready", action="store_true", help="do not ask: the game runs, with the console mod, and you stand in the bar")
    parser.add_argument("--list", action="store_true")
    arguments = parser.parse_args()
    again, only = (set(filter(None, text.split(","))) for text in (arguments.again, arguments.only))
    if (again | only) - set(STEPS):
        parser.error("no such step: " + ", ".join(sorted((again | only) - set(STEPS))))
    stamp = lambda step: os.path.join(ASSETS, "done", step)  # noqa: E731
    if arguments.list:
        for step in STEPS:
            say(f"{'done' if os.path.exists(stamp(step)) else '    '}  {step}: {getattr(Convert, step).__doc__}")
        return 0
    try:
        convert = Convert(locate(arguments), arguments.jobs, arguments.ready)
        os.makedirs(os.path.join(ASSETS, "done"), exist_ok=True)
        os.makedirs(DATA, exist_ok=True)
        for step in STEPS:
            if (only and step not in only) or (os.path.exists(stamp(step)) and step not in again | only):
                continue
            say(f"{step}: {getattr(Convert, step).__doc__}")
            start = time.monotonic()
            getattr(convert, step)()
            with open(stamp(step), "w", encoding="utf-8") as f:
                f.write(time.strftime("%Y-%m-%d %H:%M:%S\n"))
            say(f"  {step} done, {time.monotonic() - start:.0f} s")
    except Failed as wrong:
        say(f"convert: {wrong}")
        return 1
    say("convert: title/data is complete; build the title next (README.md)" if all(os.path.exists(stamp(step)) for step in STEPS) else "convert: done")
    return 0


if __name__ == "__main__":
    sys.exit(main())
