# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""The running game, for the tools that need it (the rooms: tools/capture_tour.py and tools/convert.py). UE4SS must be installed in the
game. install() adds the small console mod of tools/console_mod, remove() takes it out again, and run() has the game run Lua."""
import os
import re
import shutil
import subprocess
import time

TOOLS = os.path.dirname(os.path.abspath(__file__))
NAME = "PukeyXBoxConsole"
PROGRAM = "PUKEY_GODDESS_SHOT_TRICK-Win64-Shipping.exe"
SCREENSHOTS = os.path.expandvars(r"%LOCALAPPDATA%\PUKEY_GODDESS_SHOT_TRICK\Saved\Screenshots\Windows")


class Game:
    def __init__(self, folder):
        self.binaries = os.path.join(folder, "PUKEY_GODDESS_SHOT_TRICK", "Binaries", "Win64")
        # UE4SS keeps its files beside the program (3.x) or in a folder of its own (later ones).
        self.ue4ss = next((f for f in (os.path.join(self.binaries, "ue4ss"), self.binaries) if os.path.isdir(os.path.join(f, "Mods"))), None)
        self.mod = os.path.join(self.ue4ss, "Mods", NAME) if self.ue4ss else None
        self.list = os.path.join(self.ue4ss, "Mods", "mods.txt") if self.ue4ss else None

    def running(self):
        return PROGRAM.lower()[:25] in subprocess.run(["tasklist"], capture_output=True, text=True, errors="replace").stdout.lower()

    def install(self):
        """Puts the console mod in. The game only sees it when it starts after this."""
        if not self.ue4ss:
            raise SystemExit("UE4SS is not in the game's folder. Install it first (docs/convert.md).")
        shutil.copytree(os.path.join(TOOLS, "console_mod"), self.mod, dirs_exist_ok=True)
        with open(self.list, encoding="utf-8-sig", newline="") as f:
            text = f.read()
        if not re.search(rf"^\s*{NAME}\s*:", text, re.M):
            with open(self.list, "w", encoding="utf-8", newline="") as f:
                f.write(f"{NAME} : 1\r\n" + text)

    def remove(self):
        """Takes the console mod out again."""
        if not self.mod:
            return
        with open(self.list, encoding="utf-8-sig", newline="") as f:
            text = f.read()
        with open(self.list, "w", encoding="utf-8", newline="") as f:
            f.write(re.sub(rf"^\s*{NAME}\s*:.*\r?\n?", "", text, flags=re.M))
        if os.path.isdir(self.mod):
            shutil.rmtree(self.mod)

    def run(self, lua, seconds=30):
        """Has the game run Lua and returns what it says with out()."""
        out, source = os.path.join(self.mod, "out.txt"), os.path.join(self.mod, "run.lua")
        if os.path.exists(out):
            os.remove(out)
        with open(source + ".new", "w", encoding="utf-8") as f:
            f.write(lua)
        end = time.monotonic() + seconds
        while True:
            try:  # (the game may have the last one open for a moment)
                os.replace(source + ".new", source)
                break
            except PermissionError:
                if time.monotonic() > end:
                    raise
                time.sleep(0.02)
        while time.monotonic() < end:
            if os.path.exists(out):
                with open(out, encoding="utf-8", errors="replace") as f:
                    text = f.read()
                if "<<END>>" in text:
                    text = text.replace("<<END>>", "").strip()
                    if text.startswith("ERROR "):
                        raise RuntimeError(f"the game could not run that: {text}")
                    return text
            time.sleep(0.02)
        if os.path.exists(source):
            os.remove(source)
        raise RuntimeError("the game did not answer (is it running, with UE4SS?)")

    def script(self, name, before=""):
        with open(os.path.join(TOOLS, name), encoding="utf-8") as f:
            return self.run(before + "\n" + f.read(), 120)
