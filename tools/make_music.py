# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes the game's music for the console from your own copy of the game: each song (BGM) and jingle (ME) is taken out
of the IoStore, decoded with vgmstream and encoded as XBox ADPCM by tools/xbadpcm.c, which the APU streams itself.

    python tools/make_music.py --game "C:\\...\\PUKEY_GODDESS_SHOT_TRICK" --oodle oo2core_8_win64.dll \\
        --vgmstream vgmstream-cli.exe --encoder assets/bin/xbadpcm [--out title/data/music] [NAME...]

NAME keeps the tracks whose name starts with it (default: all). The songs loop whole in the game (their SoundWave's
bLooping, 48 kHz stereo), so each one is made a whole number of ADPCM blocks long (--loop) and loops without a gap;
the jingles play once. A few sound effects and Femme's voice lines for the talk at the bar and the level-1 battle go beside the music, in
OUT/../sound. Output: OUT/<name>.wav (XBox ADPCM, format 0x0069), not committed: they are the game's.

The encoder is a Linux program here (built in WSL: cc -O2 -o assets/bin/xbadpcm tools/xbadpcm.c -lm), run through
wsl.exe when this runs on Windows.
"""

import argparse
import array
import os
import subprocess
import sys
import tempfile
import wave

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ue_iostore  # noqa: E402
import ue_pak  # noqa: E402

UTOC = os.path.join("PUKEY_GODDESS_SHOT_TRICK", "Content", "Paks", "PUKEY_GODDESS_SHOT_TRICK-Windows.utoc")
# Sound effects taken (name prefixes; "Drinking" also takes DrinkingReaction): the talk at the bar, then the level-1 battle
# (docs/battle/audio.md says where each is played).
SE_NAMES = [
    "SitDown", "FocusButton", "ClickButton", "CancelSelected", "DoorBell", "ArtNext", "CloseBarDoor", "JustLocked", "LightOn",
    "PutGlass", "Drinking", "FocusHand", "ClickHand", "ClickLeftHand2", "ClickRightHand2",
    "SwitchPhase", "BottleChange", "SpecialBottleApper", "JudgeBottleSlotin", "FocusGlass", "SelectGlass", "CheersReaction",
    "PaperPuke", "Blackout", "FemmeTrick_Rule", "FemmeTrick_Bottle", "FemmeTrick_Card", "FemmeTrick_Combo", "FamPunch", "Playerlimit", "PlayerVomit",
    "Trick_Lighter", "Trick_TwoHand", "Trick_IcePick", "RackDown", "Framein", "TrickCard_Lost", "RoundCountUp", "RoundStart",
    "OpenInfoPanel", "Baccuhs_NumberUp_", "Baccuhs_NumberDown_",
    # The trick cards (draw, hand, use) and the bar's things to look at (focus, the book pile).
    "TakeTrickCard", "TrickCardServe", "TrickCardError", "Trick_Check_Ignite", "SearchFocus", "Book_Open",
    # The other trick cards: their hand movies' sounds (played at the press: the movies are not shown) and Pukey Kiss's two
    # lines in one voice (Audio/SE), with its film's own sound.
    "Trick_DemonBlessing", "Trick_Bell", "Trick_MadnessBell_Fail", "Trick_Hammer", "Trick_Breakthrough_Shatter", "Trick_Doping",
    "Cointoss", "Trick_HeavenHell_", "Trick_ResetShot", "BATTLE_TRICK_PUKEYKISS_", "T_PLAYER_PUKEYKISS_A_SE",
    "CheckButton", "DoorIsLocked", "Memo_Open", "Soul_Interact", "SoulAura_Loop", "Soul_Confess", "Soul_Gain", "TextType_SOUL",
    # The rabbits (CS_Search_Rabbit: its vanishing, WB_Coin's count).
    "TrickCardVanish", "GainCoins", "LoseCoins",
    # The scoreboard head's eyes lighting (BP_Board's FamTrickGlowSound).
    "GainTP",
    # CS_Search_GetKey_Silver.
    "CRIME", "KeyReveal", "KeyPuke", "RewardKey", "Bodyfall",
    # The growth screen (WB_GameOver_Gauge, WB_GameOver_StatusUp).
    "ExpGauge_Loop", "ExpGauge_Stop", "LevelUp", "LevelCountUp", "StatUp",
]
# Femme's voice lines taken (name prefixes): the bar talk, then the level-1 battle (phases 0 to 3; phase 4 is level 4 only).
VOICE_NAMES = [
    "BAR_F_NEXTBATTLE_PHASE000_0", "EVE_000_", "EVE_030_", "EVE_040_000", "EVE_040_010", "SYS_NEWGAME_000", "SYS_CONTINUE_",
    "BATTLE_CHEERS_PHASE000_", "BATTLE_CHEERS_PHASE020_", "BATTLE_D-HIGH_PHASE000_", "BATTLE_D-LOW_PHASE000_",
    "BATTLE_B-CHOICE_PHASE000_", "BATTLE_B-CONFIRM_PHASE000_", "BATTLE_B-CONFIRM_PHASE020_",
    "BATTLE_B-CANCEL_PHASE000_", "BATTLE_B-CANCEL_PHASE020_",
    "BATTLE_BOTTLE_PHASE000_0", "BATTLE_BOTTLE_PHASE010_", "BATTLE_BOTTLE_PHASE020_", "BATTLE_BOTTLE_PHASE030_",
    "BATTLE_D-TRICK_PHASE000_", "BATTLE_D-TRICK_PHASE020_", "BATTLE_D-TRICK_PHASE040_",
    "BATTLE_TRICK_CHECK_", "BATTLE_TRICK_TWOHAND_", "BATTLE_TRICK_COOLDOWN_", "BATTLE_TRICK_DEMONBLESSING_", "BATTLE_TRICK_MADNESSBELL_",
    "BATTLE_TRICK_BREAKTHROUGH_", "BATTLE_TRICK_DOPING_", "BATTLE_TRICK_HEAVENHELL_", "BATTLE_TRICK_RESETSHOT_",
    "BATTLE_F-TRICK_FIRST_", "BATTLE_F-TRICK_DOUBLE_", "BATTLE_F-TRICK_CHASER_", "BATTLE_F-TRICK_SPIRYTUS_",
    # Femme's rules of levels 1 and 2 (title/src/game/rules.cpp): the lines of the rules, and of two at once.
    "BATTLE_F-TRICK_SEVEN_", "BATTLE_F-TRICK_CHAOS_", "BATTLE_F-TRICK_SUDDENDEATH_", "BATTLE_F-TRICK_FOG_", "BATTLE_F-TRICK_TAX_", "BATTLE_F-TRICK_COMBO_",
    # and of levels 3 to 5: Triple, Astaquila, Armageddon, Limit, Demon's Decree, Last Call, Hangover, Femme's Blessing.
    "BATTLE_F-TRICK_TRIPLE_", "BATTLE_F-TRICK_ASTARQUIL_", "BATTLE_F-TRICK_ARMAGEDDON_", "BATTLE_F-TRICK_LIMIT_", "BATTLE_F-TRICK_DECREE_",
    "BATTLE_F-TRICK_LAST_", "BATTLE_F-TRICK_HANGOVER_", "BATTLE_F-TRICK_BLESS_",
    "BATTLE_WIN_PHASE000_", "BATTLE_WIN_PHASE010_000", "BATTLE_WIN_PHASE010_020", "BATTLE_WIN_PHASE010_040", "BATTLE_DRAW_",
    # The greetings after a win in levels 1 to 3 (level 4 has numbers of its own: the second list of 010 has them, story_lists.py those of 000).
    "BAR_F_START000_PHASE000_000", "BAR_F_START000_PHASE000_010", "BAR_F_START000_PHASE000_020", "BAR_F_START000_PHASE000_030",
    "BAR_F_START000_PHASE000_050", "BAR_F_START000_PHASE000_060", "BAR_F_START000_PHASE000_090", "BAR_F_START000_PHASE000_100",
    "BAR_F_START010_PHASE000_000", "BAR_F_START010_PHASE000_010", "BAR_F_START010_PHASE000_020", "BAR_F_START010_PHASE000_040",
    "BAR_F_START010_PHASE000_060", "BAR_F_START010_PHASE000_030", "BAR_F_START010_PHASE000_050",
    # What she says as the in-game menu opens (CS_Battle_Pose).
    "SYS_POSE_",
    "EVE_010_", "EVE_END01_", "END_000_VOICE",
    # One Drink, One Chat (CS_Search_BarDrinkTalk, story level 1): her 26 two-line talks.
    "BAR_TALK_PHASE000_",
]
# Losing with a life left (CS_Battle_Lose, LS_PukePlayer, CS_Search_DoorToBar): the candle going out, the doors, the movie's sound,
# and her lines EVE_021 to EVE_023.
SE_NAMES += ["ExtinguishLife", "PlayerVomit_Toilet", "OpenToiletDoor", "TOILET_STAIRS", "T_PRERENDER_TOILET_STAIRS_DEATH", "OpenBarDoor_Entrance"]
VOICE_NAMES += ["EVE_021_", "EVE_022_", "EVE_023_"]
# Femme in phase 4 (all of level 4), the sealed win's cheers, her first words on the bottles at levels 2 and 3, and the overkills'
# puke (levels 1 to 3 as a voice, level 4 as a sound).
VOICE_NAMES += ["BATTLE_CHEERS_PHASE040_", "BATTLE_CHEERS_PHASE999_", "BATTLE_D-HIGH_PHASE040_", "BATTLE_D-LOW_PHASE040_",
                "BATTLE_B-CONFIRM_PHASE040_", "BATTLE_B-CANCEL_PHASE040_", "BATTLE_BOTTLE_PHASE040_", "BATTLE_BOTTLE_PHASE000_1",
                "BATTLE_BOTTLE_PHASE000_2", "BATTLE_WIN_PHASE010_010", "BATTLE_WIN_PHASE010_030", "BATTLE_WIN_PHASE040_"]
SE_NAMES += ["LEVEL4_OVERKILL_PUKE_SE", "OpenMenu"]
# CS_EVENT_090_00.
SE_NAMES += ["EVE_090_020_SE_", "EVE_090_030_SE_BLACK"]
# The settings and the in-game menu.
SE_NAMES += ["MoveSlider", "SwitchTab", "Opendialog"]
# BP_Board's Rotate: the scoreboard turning to a known glass's drink and back.
SE_NAMES += ["RotateBoard"]
VOICE_NAMES += ["SYS_SETTINGS_", "SYS_EXIT_"]
# One Drink, One Chat after level 1 and in the challenge, and her first words on the bottles there.
VOICE_NAMES += ["BAR_TALK_PHASE010_", "BAR_TALK_PHASE020_", "BAR_TALK_PHASE030_", "BAR_TALK_CHALLENGE_", "BATTLE_BOTTLE_PHASE000_4"]
# ... and her greetings after a win there.
VOICE_NAMES += ["BAR_F_START000_PHASE000_040", "BAR_F_START000_PHASE000_070", "BAR_F_START000_PHASE000_080"]
# Folder, whether its tracks loop, the output folder under --out's parent, and the name prefixes taken (None: all).
GROUPS = [
    ("/Content/Bacchus/Audio/BGM/", True, "music", None),
    ("/Content/Bacchus/Audio/ME/", False, "music", None),
    # The battle (and the title, its Continue) plays these jingles over its songs (PlaySE, not the BGM), so they are also made as sounds: they fit a slot.
    ("/Content/Bacchus/Audio/ME/", False, "sound", ["me001", "me002", "me004", "me006", "me007", "me008"]),
    ("/Content/Bacchus/Audio/SE/", False, "sound", SE_NAMES),
    ("/Content/Bacchus/Audio/Voice/", False, "sound", VOICE_NAMES),
]
# Pukey Kiss's voice (both lines of a rank in one 12.25 s stereo file) is past the sound slots (320 KB): made mono and cut to the
# seconds below (the second line is over well before). The film's own sound, as long, is made mono whole.
MONO_CUT = {"BATTLE_TRICK_PUKEYKISS_": 11.0, "T_PLAYER_PUKEYKISS_A_SE": 12.25, "T_PRERENDER_PAINFUL": 10.1}
# SoulAura_Loop (the soul spots' hum while choosing; 10.7 s of swell that starts and ends in silence, 576 KB in stereo at 48 kHz) is
# past the sound slots too: made mono at half the rate (144 KB), low-passed first. Played again when it ends (search.cpp).
MONO_HALF_RATE = ("SoulAura_Loop",)
UEBA_MAGIC = b"ABEU"
UEBA_HEADER_BYTES = 0x1C
UEBA_SEEK_ENTRIES_AT = 0x18


def binka_from_asset(name, uasset, ubulk):
    """The .binka file vgmstream reads: the stream header from the end of the .uasset, then the .ubulk."""
    at = uasset.find(UEBA_MAGIC)
    if at < 0:
        raise ValueError(f"{name}: no Bink Audio header in the asset")
    seek_entries = int.from_bytes(uasset[at + UEBA_SEEK_ENTRIES_AT:at + UEBA_SEEK_ENTRIES_AT + 2], "little")
    return uasset[at:at + UEBA_HEADER_BYTES + 2 * seek_entries] + ubulk


def wsl_path(path):
    path = os.path.abspath(path).replace("\\", "/")
    return f"/mnt/{path[0].lower()}{path[2:]}" if len(path) > 1 and path[1] == ":" else path


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("names", nargs="*", help="names the tracks start with (default: all)")
    parser.add_argument("--game", required=True)
    parser.add_argument("--oodle", required=True)
    parser.add_argument("--vgmstream", required=True)
    parser.add_argument("--encoder", required=True, help="the built xbadpcm (a Linux program, run through WSL on Windows)")
    parser.add_argument("--width", type=int, default=8, help="the encoder's search width (1: plain IMA)")
    parser.add_argument("--out", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "title", "data", "music"))
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    arguments = parser.parse_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")

    store = ue_iostore.IoStore(os.path.join(arguments.game, UTOC))
    decompress = ue_pak.oodle_decompressor(arguments.oodle)
    tracks = {}
    for path in store.entries:
        for folder, loops, group, prefixes in GROUPS:
            if folder in path:
                name, extension = os.path.splitext(path.rsplit("/", 1)[1])
                if prefixes is not None and not any(name.startswith(n) for n in prefixes):
                    continue
                if not arguments.names or any(name.startswith(n) for n in arguments.names):
                    tracks.setdefault((group, name), {"loops": loops, "group": group})[extension] = path
    data = os.path.dirname(os.path.abspath(arguments.out))
    os.makedirs(arguments.out, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=os.path.dirname(os.path.abspath(arguments.out))) as work:
        jobs = []
        for group, name in sorted(tracks):
            entry = tracks[group, name]
            if ".uasset" not in entry or ".ubulk" not in entry:
                continue  # a sound cue, not a stream
            os.makedirs(os.path.join(data, entry["group"]), exist_ok=True)
            binka = binka_from_asset(name, store.read(entry[".uasset"], decompress), store.read(entry[".ubulk"], decompress))
            binka_path = os.path.join(work, name + ".binka")
            pcm_path = os.path.join(work, name + ".wav")
            with open(binka_path, "wb") as out:
                out.write(binka)
            subprocess.run([arguments.vgmstream, "-o", pcm_path, binka_path], check=True, stdout=subprocess.DEVNULL)
            for prefix, seconds in MONO_CUT.items():
                if name.startswith(prefix):
                    with wave.open(pcm_path, "rb") as source:
                        rate, channels, frames = source.getframerate(), source.getnchannels(), source.readframes(source.getnframes())
                    samples = array.array("h", frames)
                    mono = array.array("h", (sum(samples[i:i + channels]) // channels for i in range(0, len(samples), channels)))
                    with wave.open(pcm_path, "wb") as target:
                        target.setnchannels(1)
                        target.setsampwidth(2)
                        target.setframerate(rate)
                        target.writeframes(mono[:int(seconds * rate)].tobytes())
            if name in MONO_HALF_RATE:
                import numpy as np
                with wave.open(pcm_path, "rb") as source:
                    rate, channels, frames = source.getframerate(), source.getnchannels(), source.readframes(source.getnframes())
                samples = np.frombuffer(frames, np.int16).reshape(-1, channels).astype(np.float64).mean(axis=1)
                taps = np.sinc(np.arange(-31, 32) / 2.0) / 2.0 * np.kaiser(63, 8.0)  # cut at a quarter of the old rate
                half = np.convolve(samples, taps / taps.sum(), "same")[::2]
                with wave.open(pcm_path, "wb") as target:
                    target.setnchannels(1)
                    target.setsampwidth(2)
                    target.setframerate(rate // 2)
                    target.writeframes(np.clip(np.round(half), -32768, 32767).astype(np.int16).tobytes())
            command = [wsl_path(arguments.encoder), wsl_path(pcm_path), wsl_path(os.path.join(data, entry["group"], name + ".wav")),
                       "--width", str(arguments.width)] + (["--loop"] if entry["loops"] else [])
            jobs.append(command)
        # The encoder runs in parallel: a song takes it about a minute.
        prefix = ["wsl.exe", "-d", "Ubuntu", "--"] if os.name == "nt" else []
        running = []
        for command in jobs:
            running.append(subprocess.Popen(prefix + command))
            if len(running) >= arguments.jobs:
                running.pop(0).wait()
        for process in running:
            process.wait()
    print(f"{len(jobs)} tracks -> {arguments.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
