# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Builds the title's UI pack (title/data/ui.pkl) from your own copy of the game's files:

- the UI textures the bar's widgets draw (assets/ui_tex, from the exporter), each shrunk to the size it is drawn at on a
  640 x 480 screen and packed into one RGBA atlas;
- the fonts (assets/fonts: Oswald Medium is the game's Font_Main in English, Noto Serif Black its Font_Heading,
  PromptFont the button glyphs), each baked at the pixel size it is drawn at, with a soft glow for the outlined text;
- the English strings the bar uses (the game's localisation, written by tools/make_text.py);
- Femme behind the bar: her standing picture (T_FAM_STAND1_I_TYPEA, the camera-facing plane of BP_LookPlayerCamera) and
  the six drawings of the loop she plays while she talks to you at the stool (the movie T_FAM_STANDBY_A_TYPEA_03,
  DA_FamAnim_Idle_A_02; green screen, keyed out here), as DXT5.

Layout follows the game's widgets in UMG units: the game lays them out on a 1920 x 1080 canvas scaled by the screen's
height, so a 4:3 screen is a 1440 x 1080 canvas (as the PC game would lay it out at 4:3), drawn at 640 x 480: 4/9 of
a UMG unit a pixel. Font sizes are points at 96 dpi (UMG's): a 24-point font is 32 units, 14.2 pixels here.

    tools/.venv/Scripts/python.exe -I tools/make_ui.py --ffmpeg ffmpeg --movie IDLE.mp4 --boot-movie BOOT.mp4

IDLE.mp4 is T_FAM_STANDBY_A_TYPEA_03.mp4 out of the game's pak, BOOT.mp4 T_FAM_STANDBY_A_TYPEC_07.mp4.
"""

import argparse
import glob
import io
import json
import os
import re
import struct
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SCALE = 640 / 1440  # pixels a UMG unit
POINT = 96 / 72     # UMG units a point

# Image: (name, UMG width, UMG height). The size each is drawn at; the atlas keeps it at that size in pixels.
IMAGES = [
    ("daialgue_0316", 492, 58.5),                                    # WB_InteractInputButton
    ("Bacchus_GUI_05_AcceptBUTTON_Base_Button_Normal", 469.5, 81.5),  # WB_ChoiseSimpleButton
    ("Bacchus_GUI_05_AcceptBUTTON_Base_Button_Hovered", 469.5, 81.5),
    ("Bacchus_GUI_05_AcceptBUTTON_Base_Button_Pressed", 469.5, 81.5),
    ("POSEMENU", 98, 59),                                            # WB_GameMenu_OpenButton
    ("DialogueBox_Obi_White", 500, 34.5),                            # WB_SearchLevelRoundBanner
    ("fam_serif_Wait_icon", 38, 18),                                 # WB_MainGame_DialogueText
    ("Base_Button_Normal_", 400 * 0.8, 70 * 0.8),                    # WB_Title's buttons (400 x 70 in a column at 0.8)
    ("Base_Button_Hovered_", 400 * 0.8, 70 * 0.8),
    ("Base_Button_Pressed_", 400 * 0.8, 70 * 0.8),
    ("zabuton_Normal", 620, 58),                                     # WB_Setting's rows
    ("zabuton_Hover", 620, 58),
    ("title03_Button_Normal_", 450, 70),                             # ... and its buttons (WB_UINavButton_Text)
    ("title03_Button_Hovered_", 450, 70),
    ("checkbox_box", 46, 46),                                        # WB_DifficultyCard
    ("T_CardCheck", 80, 63),
    ("HELP_ICON", 128, 128),                                         # WB_Guide_Button, the "?" (its disc is the middle 54 units)
    ("T_StatusCheckButton_Fill", 440, 86),                           # WB_MainGame_HandCheckButton / StatusCheckButton, behind title03_Button
]
# The black belt (WB_MessageBlackBelt) is a 1920 x 1080 picture of a band: its rows 419-662, the width of the screen.
BELT = ("Bacchus_GUI_28_MessageObi", (0, 419, 1920, 662), 1440, 243 * 0.75)

# Font: (name, file, points, glow radius in UMG units or 0). Glow: MI_FontGlow_Outline's outline of 4 units.
FONTS = [
    ("main24", "Oswald-Medium.ttf", 24, 4),       # WB_MainGame_DialogueText (her lines), WB_ApproachMessage
    ("main24plain", "Oswald-Medium.ttf", 24, 0),  # WB_InteractInputButton's text
    ("main28", "Oswald-Medium.ttf", 28, 0),       # the choices (WB_ChoiseSimpleButton)
    ("main22", "Oswald-Medium.ttf", 22, 0),       # WB_Common_SkipButton's label
    ("main36plain", "Oswald-Medium.ttf", 36, 0),  # WB_Boot's heading
    ("title", "Oswald-Medium.ttf", 24 * 0.8, 0), # WB_Title's button labels (Font_Main 24 in the column at 0.8)
    ("small", "Oswald-Medium.ttf", 18, 0),        # WB_Title's version and copyright
    ("main36", "Oswald-Medium.ttf", 36, 6),       # WB_MessageBlackBelt
    ("heading", "NotoSerif-Black.ttf", 15.75, 0), # WB_SearchLevelRoundBanner
    ("glyph30", "promptfont.ttf", 30, 0),         # the button glyphs (BCS_ButtonGuideGlyph)
    ("glyph28", "promptfont.ttf", 28, 0),
    ("heading24", "NotoSerif-Black.ttf", 24, 0),   # the match's TURN and its count (Font_Heading 48 at render scale 0.5)
    ("heading22", "NotoSerif-Black.ttf", 22.5, 0), # "Challenge Bonus" (Font_Heading 22.5)
    ("score", "Amarante-Regular.ttf", 67.5, 0),    # the scoreboard's numbers (Amarante, scaled onto the board in 3D)
    ("heading38", "NotoSerif-Black.ttf", 38, 0),   # WB_Common_Frame's heading (the notes' "Notes")
    ("death57", "NotoSerif-Black.ttf", 57, 0),     # BCS_DeathCallWidget (Font_Heading at 7 percent of the screen's height): DEATH_CALL only
]
# Smallest pixel size a font is baked at: the round banner's 15.75 points would be 9 pixels, too small to read on a TV.
MIN_PIXELS = 11.0
DEATH_CALL = "ADEGILNR "  # the letters of the one name @ShowDeathCall shows
GLYPHS = "\u21d0\u21d1\u21d2\u21d3\u21f7\u21f8\u21ce\u21cb\u21cc\u21f1"  # X Y B A, back, start, d-pad, sticks, left stick moved (PromptFont)

STRINGS = {
    "System": ["SYS_NEWGAME_000", "SYS_COPYRIGHT", "SYS_VERSION_000"],
    "UI": ["SYS_05BTN_TTL_000", "SYS_05BTN_TTL_010", "SYS_05BTN_TTL_020", "SYS_05BTN_TTL_030", "SYS_05BTN_TTL_090",
           "SYS_05BTN_SET_061", "SYS_05BTN_SET_062", "SYS_ATTENTION_010", "SYS_ATTENTION_020", "SYS_05BTN_EVT_000", "SYS_BAR_FEMME", "SYS_BAR_NOFEMME", "SYS_BAR_TOILET_DOOR", "SYS_05BTN_CHO_000", "SYS_05BTN_CHO_010",
           "SYS_05BTN_CHO_020", "SYS_05BTN_INT_000", "SYS_05BTN_MNU_000", "SYS_BAR_SEARCHSTART", "SYS_BAR_FAMROOM_STOOL"],
    "Bar_Femme": [f"BAR_F_NEXTBATTLE_PHASE000_{n:03d}" for n in range(0, 100, 10)] +
                 [f"BAR_F_START000_PHASE000_{n:03d}" for n in (0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 100)] +
                 [f"BAR_F_START010_PHASE000_{n:03d}" for n in (0, 10, 20, 40, 60)],
    # The first event (CS_EVENT_000_00 and _01): Femme's lines, the choice, the move guide and the skip question.
    "Event": [f"EVE_000_{n:03d}" for n in range(0, 160, 10)] + ["EVE_000_CHOISE_000", "EVE_000_CHOISE_010"],
}
STRINGS["UI"] += ["SYS_05BTN_MOV_000", "SYS_CONTINUE_EVE_SKIP_NORMAL"]
# The drinking match (level 1): its labels, the drinks' names, Femme's lines in it, the first win's event (CS_EVENT_010_00)
# and CS_EVENT_020_00.
STRINGS["UI"] += ["SYS_05BTN_ING_000", "SYS_05BTN_ING_001", "SYS_05BTN_ING_010", "SYS_05BTN_ING_011", "SYS_05BTN_ING_012",
                  "SYS_05BTN_ING_013", "SYS_05BTN_ING_070", "SYS_05BTN_TURN_000", "SYS_05BTN_TURN_010", "SYS_05BTN_TURN_020",
                  "SYS_05BTN_BOARD_000", "SYS_05BTN_BOARD_010", "SYS_BATTLE_GRASSCHOSEN"]
STRINGS["Drink"] = [f"SYS_02BOT_{n}_00" for n in (10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110)]  # the base four and the special seven
STRINGS["Battle"] = ([f"BATTLE_BOTTLE_PHASE000_{n:03d}" for n in range(0, 50, 10)] +
                     [f"BATTLE_B-CHOICE_PHASE000_{n:03d}" for n in range(0, 60, 10)] +
                     [f"BATTLE_B-CONFIRM_PHASE000_{n:03d}" for n in range(0, 40, 10)] +
                     [f"BATTLE_B-CANCEL_PHASE000_{n:03d}" for n in range(0, 40, 10)] +
                     [f"BATTLE_CHEERS_PHASE000_{n:03d}" for n in range(0, 50, 10)] +
                     [f"BATTLE_D-HIGH_PHASE000_{n:03d}" for n in range(0, 50, 10)] +
                     [f"BATTLE_D-LOW_PHASE000_{n:03d}" for n in range(0, 40, 10)] +
                     [f"BATTLE_WIN_PHASE000_{n:03d}" for n in range(0, 30, 10)] +
                     [f"BATTLE_DRAW_{n:03d}" for n in range(0, 50, 10)])
# Her lines by phase (CurrentPhase, title/src/game/match.cpp's FemmePhase): 1 to 3 at levels 1 to 3 and 5, 4 all of level 4; the sealed win's cheers.
STRINGS["Battle"] += ([f"BATTLE_BOTTLE_PHASE{p}_{n}" for p, ns in (("000", (100, 110, 120, 130, 140, 200, 210, 220, 230, 240)), ("010", ("000", "010", "020")),
                                                                   ("020", ("000", "010", "020", "030")), ("030", ("000", "010", "020", "030")),
                                                                   ("040", ("000", "010", "020", "030", "040", 100, 110, 120, 130, 140))) for n in ns] +
                      [f"BATTLE_{kind}_PHASE0{p}0_{n:03d}" for kind in ("B-CONFIRM", "B-CANCEL") for p, count in ((2, 4), (4, 6)) for n in range(0, count * 10, 10)] +
                      [f"BATTLE_CHEERS_PHASE0{p}0_{n:03d}" for p in (2, 4) for n in range(0, 60, 10)] + ["BATTLE_CHEERS_PHASE999_000"] +
                      [f"BATTLE_D-HIGH_PHASE040_{n:03d}" for n in range(0, 60, 10)] + [f"BATTLE_D-LOW_PHASE040_{n:03d}" for n in range(0, 40, 10)] +
                      [f"BATTLE_WIN_PHASE010_{n:03d}" for n in range(0, 50, 10)])
# The settings (WB_Setting; the rows a console has) and Femme's four lines when they open from the title; the in-game menu's words.
STRINGS["UI"] += [f"SYS_05BTN_SET_{n:03d}" for n in (0, 10, 11, 20, 21, 34, 35, 36, 37, 38, 40, 41, 42, 43, 50, 51, 52, 60, 84, 85, 86, 87)]
STRINGS["UI"] += ["SYS_05BTN_SET_ADD_000", "SYS_05BTN_SET_ADD_010", "SYS_05BTN_SET_ADD_020"]
STRINGS["UI"] += [f"SYS_05BTN_MNU_{n:03d}" for n in (0, 10, 11, 12, 13, 30, 40, 41, 50, 51)]
STRINGS["System"] += [f"SYS_SETTINGS_{n:03d}" for n in range(0, 40, 10)]
STRINGS["System"] += [f"SYS_EXIT_{n:03d}" for n in range(0, 30, 10)]  # her goodbye when the game is quit
STRINGS["Help"] = [f"HELP_{n}_{part}" for n in ("000", "010", "020", "030", "040", "050", "060") for part in ("TITLE", "TEXT")]  # the notes (help.cpp)
STRINGS["UI"] += ["SYS_05BTN_ING_090", "SYS_05BTN_ING_091", "SYS_05BTN_MNU_014"]  # View Status, View Hand, Back
STRINGS["EndingCall"] = ["END_HEADING_BAD", "END_000", "END_000_VOICE"]
# One Drink, One Chat (CS_Search_BarDrink / _BarDrinkTalk, story level 1): her talks, two lines each, and the menu's
# "Change the Mood" once the drink is used.
STRINGS["BarTalk"] = [f"BAR_TALK_{s}_{n:03d}_{m:03d}" for s, numbers in (
    ("PHASE000", range(0, 260, 10)), ("PHASE010", range(0, 190, 10)), ("PHASE020", range(0, 150, 10)), ("PHASE030", range(0, 130, 10)),
    ("CHALLENGE", [0, 10, 20, 30, 40, *range(80, 98), 99, 100, 101, 103])) for n in numbers for m in (0, 10)]
STRINGS["UI"] += ["SYS_05BTN_CHO_99", *(f"SYS_05BTN_CHO_99_LEVEL{n}" for n in range(1, 6)), "SYS_05BTN_TTL_005", "SYS_05BTN_TTL_081"]
STRINGS["Battle"] += [f"BATTLE_BOTTLE_PHASE000_{n}" for n in range(400, 500, 10)]
STRINGS["Event"] += [f"EVE_010_{n:03d}" for n in range(0, 80, 10)] + [f"EVE_END01_{n:03d}" for n in range(0, 70, 10)]
# The trick cards (Drunken Deception) of level 1: names and rank-1 texts, the hand's and the panel's labels, and Femme's lines.
# All ten cards at the four ranks (name, then Lv. 1 to MAX's text), the Lv. labels, and the Demon's Liver and Bad Buzz buffs.
STRINGS["Trick"] = ([f"SYS_00TRK_00_0{n}" for n in range(1, 5)] +
                    [f"SYS_00TRK_{card:02d}_0{n}" for card in range(1, 11) for n in range(0, 5)] +
                    [f"SYS_00TRK_{buff}_00_0{n}" for buff in (101, 201) for n in range(1, 5)] +
                    [f"SYS_00TRK_{buff}_0{n}" for buff in (101, 201) for n in range(1, 5)])
STRINGS["UI"] += ["SYS_05BTN_ING_020", "SYS_05BTN_ING_021", "SYS_05BTN_ING_022", "SYS_05BTN_ING_030", "SYS_05BTN_ING_080",
                  "SYS_05BTN_ING_081"]
STRINGS["Battle"] += ([f"BATTLE_D-TRICK_PHASE0{p}0_{n:03d}" for p in (0, 2, 4) for n in range(0, 40, 10)] +
                      [f"BATTLE_TRICK_{kind}_{n:03d}" for kind in ("CHECK", "TWOHAND", "COOLDOWN", "DEMONBLESSING", "MADNESSBELL", "BREAKTHROUGH",
                                                                    "DOPING", "HEAVENHELL", "RESETSHOT") for n in range(0, 40, 10)] +
                      [f"BATTLE_TRICK_PUKEYKISS_{n:03d}" for n in (0, 1, 10, 11, 20, 21, 30, 31)])
# The book pile's notes (WB_TipsList, DA_Tips) and their dialog (WB_TutorialDialog).
TIPS = ["000", "090", "120", "020", "070", "140", "040", "080", "FEMMEART_01", "050", "030", "FEMMEART_02", "010", "100", "FEMMEART_03",
        "060", "110"]
STRINGS["Item"] = [f"SYS_MEMO_{t}_{part}" for t in TIPS if not t.startswith("FEMMEART") for part in ("TITLE", "TEXT")]
STRINGS["UI"] += [f"SYS_DIALOGUE_{t}_{part}" for t in TIPS if t.startswith("FEMMEART") for part in ("TITLE", "TEXT")]
STRINGS["UI"] += ["SYS_BAR_TIPS", "SYS_05BTN_MNU_014", "SYS_05BTN_MNU_060", "SYS_BAR_FAMROOM_DOOR"]
# The rabbit's belt and the entrance's approach message.
STRINGS["UI"] += ["SYS_BAR_DISCOVERYUSAGI", "SYS_BAR_DOOR"]
# The four common souls of level 1 (DA_Soul_Common_*01): their lines before and after swallowing, names and effects,
# and WB_Choise's "Swallow" / "Don't swallow".
SOULS = ["DRUNKARD", "BLESSED", "MISER", "REJECTION"]
# ... and the rest of the souls levels 1 and 2 (and the virtues of the later levels) can show: the virtues, the Lost Soul, the seven
# sins' four each (unlock the drink, rank its card up three times) and their "more likely" commons (souls.cpp's table).
SINS = ["PRIDE", "SLOTH", "LUST", "WRATH", "GREED", "GLUTTONY", "ENVY"]
SOUL_KEYS = ([f"SOULS_COMMON_{s}01" for s in SOULS] +
             [f"SOULS_UNIQUE_{v}01" for v in ("CHARITY", "HOPE", "FAITH", "JUSTICE", "PRUDENCE", "COURAGE", "ORDER")] +
             [f"SOULS_UNIQUE_DAREKA0{n}" for n in (1, 2, 3)] +
             [f"SOULS_UNIQUE_{s}0{n}" for s in SINS for n in (1, 2, 3, 4)] + [f"SOULS_COMMON_{s}05" for s in SINS])
STRINGS["Bar_Souls"] = [f"{k}_{n}" for k in SOUL_KEYS for n in ("010", "020")]
STRINGS["SoulsSkill"] = [f"{k}_{n}" for k in SOUL_KEYS for n in ("NAME", "TEXT")]
STRINGS["UI"] += ["SYS_05BTN_DRK_SOUL_000", "SYS_05BTN_DRK_SOUL_010"]
# The first key item: its soul (DA_Soul_Special_Silver01), its name and text (WB_ItemGet), her talk
# after it (CS_EVENT_030_00) and the stool's talk with it (CS_EVENT_040_00 and _01).
STRINGS["Bar_Souls"] += [f"SOULS_SPECIAL_SILVER01_{n}" for n in ("010", "020")]
STRINGS["SoulsSkill"] += [f"SOULS_SPECIAL_SILVER01_{n}" for n in ("NAME", "TEXT")]
STRINGS["Item"] += ["SYS_00KEY_01_00", "SYS_00KEY_01_01"]
STRINGS["Event"] += [f"EVE_030_{n}" for n in ("000", "010", "020", "030", "040", "045", "050", "055", "060")]
STRINGS["Event"] += ["EVE_040_000", "EVE_040_010"]
STRINGS["Event"] += ["EVE_040_020", "EVE_040_030", "EVE_070_010", "EVE_220_070", "EVE_220_080"]  # the levels' opening scenes
# The growth screen (WB_GameOver): LEVEL and the five things it raises.
STRINGS["UI"] += [f"SYS_05BTN_MNU_{n:03d}" for n in (15, 20, 21, 22, 23, 24)]
# Saving: the overwrite question, the toast, and Femme's lines on Continue (CS_Title_Continue).
STRINGS["UI"] += ["SYS_SELECT_DIFFICULTY", *(f"SYS_SELECT_DIFFICULTY_0{n}_{part}" for n in (1, 2) for part in ("TITLE", "TEXT"))]
STRINGS["UI"] += ["SYS_05BTN_TTL_080", "SYS_AUTOSAVE_000"]
STRINGS["System"] += ["SYS_CONTINUE_000", "SYS_CONTINUE_010", "SYS_CONTINUE_020"]
# Femme's rules (title/src/game/rules.cpp): the suggestion's labels (Rule Change, Change, Accept, Femme's Deception), the rules of the
# story levels 1 and 2 with their texts, and her lines when she suggests one (CS_Battle_FamRule_Suggest).
STRINGS["UI"] += ["SYS_05BTN_ING_040", "SYS_05BTN_ING_050", "SYS_05BTN_ING_051", "SYS_05BTN_ING_060"]
# Levels 3 to 5 add Triple (2), Astaquila (6), Armageddon (11), Limit, Demon's Decree, Last Call, Hangover (12 to 15), Blind Shuffle (16, disabled
# in the data) and Femme's Blessing (17); Prohibition (18) is in no pool.
STRINGS["FamRule"] = [f"SYS_01RUL_{n:02d}_{part:02d}" for n in (1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 14, 15, 16, 17, 18, 19) for part in (0, 1)]
STRINGS["Battle"] += ["BATTLE_F-TRICK_FIRST_000"] + [f"BATTLE_F-TRICK_{v}_{n:03d}" for v in ("DOUBLE", "TRIPLE", "CHASER", "SPIRYTUS", "SEVEN", "ASTARQUIL", "CHAOS", "SUDDENDEATH", "FOG", "ARMAGEDDON", "LIMIT", "DECREE", "LAST", "HANGOVER", "BLESS", "TAX") for n in (0, 10)] + [f"BATTLE_F-TRICK_COMBO_{n:03d}" for n in range(0, 100, 10)]
# Losing with a life left: her lines (CS_Battle_Lose, CS_Search_DoorToBar) and DoorToBar's prompt.
STRINGS["Event"] += [f"EVE_0{k}_{n:03d}" for k, ns in ((21, range(0, 50, 10)), (22, range(0, 40, 10)), (23, range(0, 60, 10))) for n in ns]
STRINGS["UI"] += ["SYS_05BTN_INT_010"]
EXTRA_STRINGS = {"LEVEL": "Level {0}", "ROUND": "Round {0}", "SAVE_FAILED": "Autosave Failed", "TUTORIAL_ON": "Tutorial: On", "TUTORIAL_OFF": "Tutorial: Off", "HELP_NEXT": "Next"}  # WB_SearchLevelRoundBanner's own text


def find_texture(name):
    hits = glob.glob(os.path.join(ROOT, "assets", "ui_tex", "**", name + ".png"), recursive=True)
    if not hits:
        sys.exit(f"make_ui: {name}.png is not in assets/ui_tex (export the widgets' textures first)")
    return Image.open(hits[0]).convert("RGBA")


def pack(images, width):
    """Shelf packing, tallest first: each image's place in an atlas width wide (and the height used)."""
    order = sorted(range(len(images)), key=lambda i: -images[i].size[1])
    places = [None] * len(images)
    x = y = shelf = 0
    for i in order:
        w, h = images[i].size
        if x + w + 1 > width:
            x, y, shelf = 0, y + shelf + 1, 0
        places[i] = (x, y)
        x += w + 1
        shelf = max(shelf, h)
    return places, y + shelf


def dds_blocks(image, fmt):
    """DXT data of one level: DXT1 of a picture without alpha, and DXT5's colours, from tools/dxt.py (half the error of Pillow's, whose colours
    come out lighter: 200 as 206); DXT5's alpha from Pillow's DDS writer."""
    import dxt
    if fmt == "DXT1":
        return dxt.encode_dxt1(np.asarray(image.convert("RGB")))
    buffer = io.BytesIO()
    image.save(buffer, format="DDS", pixel_format=fmt)
    data = buffer.getvalue()
    blocks = np.frombuffer(data[4 + 124 + (20 if data[84:88] == b"DX10" else 0):], np.uint8).reshape(-1, 16).copy()
    blocks[:, 8:] = np.frombuffer(dxt.encode_dxt1(np.asarray(image.convert("RGB"))), np.uint8).reshape(-1, 8)
    return blocks.tobytes()


def cut_blocks(image):
    """DXT1 with its 1-bit alpha, for a picture drawn with BeginCutOut (title/src/game/event.cpp): what is less than half covered is empty
    and black."""
    import dxt
    return dxt.encode_cut(np.asarray(image.convert("RGBA")))


def dxt5_levels(image):
    levels, level = [], image
    while True:
        levels.append(dds_blocks(level, "DXT5"))
        if min(level.size) <= 4:
            return levels
        level = level.resize((max(level.size[0] // 2, 4), max(level.size[1] // 2, 4)), Image.LANCZOS)


# Width, height over the line, depth under it and advance, in ems.
BLOCKS = {"●": (0.62, 0.72, -0.10, 0.86), "\u25a0": (0.80, 0.80, 0.0, 0.88), "\u2588": (0.60, 0.90, 0.15, 0.60)}


def bake_font(name, file, points, glow_units, characters):
    pixels = max(points * POINT * SCALE, MIN_PIXELS)
    font = ImageFont.truetype(os.path.join(ROOT, "assets", "fonts", file), pixels)
    glow = glow_units * SCALE
    pad = int(np.ceil(glow)) + 2
    glyphs = []
    for ch in characters:
        if ch in BLOCKS:  # words blacked out: Oswald has no such glyph (the PC takes another font's), so it is drawn
            wide, top, under, advance = (round(v * pixels) for v in BLOCKS[ch])
            fill = Image.new("L", (wide + 2 * pad, top + under + 2 * pad), 0)
            if ch == "●":
                ImageDraw.Draw(fill).ellipse((pad, pad, pad + wide - 1, pad + top + under - 1), fill=255)
            else:
                fill.paste(255, (pad, pad, pad + wide, pad + top + under))
            size = 2 * int(round(glow)) + 1
            halo = fill.filter(ImageFilter.MaxFilter(size)).filter(ImageFilter.GaussianBlur(glow * 0.6)) if glow > 0 else Image.new("L", fill.size, 0)
            glyphs.append((ch, fill, halo, (advance - wide) // 2 - pad, -top - pad, float(advance)))
            continue
        if font.getmask(ch).size == (0, 0) and ch != " ":
            continue
        x0, y0, x1, y1 = font.getbbox(ch, anchor="ls")
        w, h = max(x1 - x0, 0) + 2 * pad, max(y1 - y0, 0) + 2 * pad
        fill = Image.new("L", (max(w, 1), max(h, 1)), 0)
        ImageDraw.Draw(fill).text((pad - x0, pad - y0), ch, font=font, fill=255, anchor="ls")
        halo = Image.new("L", fill.size, 0)
        if glow > 0:
            size = 2 * int(round(glow)) + 1
            halo = fill.filter(ImageFilter.MaxFilter(size)).filter(ImageFilter.GaussianBlur(glow * 0.6))
        glyphs.append((ch, fill, halo, x0 - pad, y0 - pad, font.getlength(ch)))
    places, height = pack([g[1] for g in glyphs], 256)
    atlas_h = 1 << int(np.ceil(np.log2(max(height, 4))))
    atlas = Image.new("L", (256, 2 * atlas_h), 0)
    for (ch, fill, halo, *_), (x, y) in zip(glyphs, places):
        atlas.paste(fill, (x, y))
        atlas.paste(halo, (x, atlas_h + y))
    kerning = []
    printable = [g[0] for g in glyphs if g[0].isprintable() and ord(g[0]) < 0x2000]
    for a in printable:
        for b in printable:
            k = font.getlength(a + b) - font.getlength(a) - font.getlength(b)
            if abs(k) >= 0.1:
                kerning.append((ord(a), ord(b), k))
    ascent, descent = font.getmetrics()
    out = struct.pack("<16sffffHHII", name.encode(), pixels, ascent, descent, ascent + descent, 256, 2 * atlas_h,
                      len(glyphs), len(kerning))
    for (ch, fill, halo, left, top, advance), (x, y) in zip(glyphs, places):
        out += struct.pack("<IHHHHhhf", ord(ch), x, y, fill.size[0], fill.size[1], left, top, advance)
    for a, b, k in kerning:
        out += struct.pack("<IIf", a, b, k)
    print(f"make_ui: font {name}: {pixels:.1f} px, {len(glyphs)} glyphs, {len(kerning)} kerning pairs, atlas 256 x {2 * atlas_h}")
    return out + atlas.tobytes()


# The game's movies are HD (BT.709) and do not say so: ffmpeg takes them for SD (BT.601), which makes her skin (217, 141, 153) instead of (223, 149, 153).
HD = "scale=in_color_matrix=bt709,format=rgb24"


def key_green(frame):
    """Alpha from the green screen, and the green taken out of the edges."""
    rgb = np.asarray(frame.convert("RGB")).astype(np.float32) / 255
    r, g, b = rgb[..., 0], rgb[..., 1], rgb[..., 2]
    spill = g - np.maximum(r, b)
    alpha = np.clip(1 - (spill - 0.08) / 0.3, 0, 1)
    g = np.minimum(g, np.maximum(r, b))
    out = np.stack([r, g, b], -1) * alpha[..., None]  # colour of the cut-out parts black: her outline is black
    rgba = np.dstack([out, alpha[..., None]]) * 255
    return Image.fromarray(np.round(rgba).astype(np.uint8), "RGBA")


def femme(arguments):
    out = struct.pack("<HH", 512, 1024)
    for name in ("T_FAM_STAND1_I_TYPEA", "T_FAM_STAND2_I_TYPEA"):  # the second: level 4's (DA_GameLevel_04's SearchFamTexture)
        stand = Image.open(glob.glob(os.path.join(ROOT, "assets", "export", "**", name + ".png"), recursive=True)[0]).convert("RGBA")
        levels = dxt5_levels(stand.resize((512, 1024), Image.LANCZOS))
        out += struct.pack("<I", len(levels)) + b"".join(struct.pack("<I", len(l)) + l for l in levels)

    # The talk loop: its distinct drawings (a new one every third of a second), keyed, cropped to what any of them covers.
    with tempfile.TemporaryDirectory() as work:
        subprocess.run([arguments.ffmpeg, "-hide_banner", "-loglevel", "error", "-i", arguments.movie, "-vf", r"select=not(mod(n\,8))," + HD, "-fps_mode", "passthrough",
                        os.path.join(work, "f%02d.png")], check=True)
        frames = [key_green(Image.open(p)) for p in sorted(glob.glob(os.path.join(work, "f*.png")))]
    frames = frames[:6]
    W, H = frames[0].size
    box = None
    for f in frames:
        b = f.getchannel("A").point(lambda v: 255 if v > 8 else 0).getbbox()
        box = b if box is None else (min(box[0], b[0]), min(box[1], b[1]), max(box[2], b[2]), max(box[3], b[3]))
    x0, y0, x1, y1 = box
    side = 512
    fit = min(side / (x1 - x0), side / (y1 - y0))
    w, h = int(round((x1 - x0) * fit)) // 4 * 4, int(round((y1 - y0) * fit)) // 4 * 4
    out += struct.pack("<IfHHffffff", len(frames), 1 / 3, side, side, x0 / W, y0 / H, x1 / W, y1 / H, w / side, h / side)
    for f in frames:
        canvas = Image.new("RGBA", (side, side), (0, 0, 0, 0))
        canvas.paste(f.crop(box).resize((w, h), Image.LANCZOS), (0, 0))
        levels = dxt5_levels(canvas)
        out += struct.pack("<I", len(levels)) + b"".join(struct.pack("<I", len(l)) + l for l in levels)
    print(f"make_ui: Femme standing 512 x 1024, talk loop {len(frames)} drawings of {w} x {h} from the frame's {box}")
    return out


def boot_femme(arguments):
    """Femme in the warning screen's corner (WB_Boot's Fam image: MP_Boot_Fam playing T_FAM_STANDBY_A_TYPEC_07, keyed by
    MI_Boot_Fam_ChromaKey): a one-second loop of 24 pictures, each distinct drawing once, and the order they play in."""
    with tempfile.TemporaryDirectory() as work:
        subprocess.run([arguments.ffmpeg, "-hide_banner", "-loglevel", "error", "-i", arguments.boot_movie, "-vf", HD,
                        os.path.join(work, "f%02d.png")], check=True)
        pictures = [Image.open(p).convert("RGB") for p in sorted(glob.glob(os.path.join(work, "f*.png")))]
    drawings, order = [], []
    for picture in pictures:
        small = np.asarray(picture.resize((320, 180))).astype(np.int16)
        match = next((i for i, (_, s) in enumerate(drawings) if np.abs(s - small).mean() < 1.0), None)
        if match is None:
            drawings.append((picture, small))
            match = len(drawings) - 1
        order.append(match)
    keyed = [key_green(p) for p, _ in drawings]
    W, H = keyed[0].size
    box = None
    for f in keyed:
        b = f.getchannel("A").point(lambda v: 255 if v > 8 else 0).getbbox()
        box = b if box is None else (min(box[0], b[0]), min(box[1], b[1]), max(box[2], b[2]), max(box[3], b[3]))
    x0, y0, x1, y1 = box
    # Shown at 960 x 540 units for the 2560 x 1440 frame: 0.17 pixels a movie pixel here; kept at twice that.
    shown = 960 * SCALE / W * 1.25  # drawn at 960 x 540 units for the whole frame: kept a little sharper than drawn
    w, h = (int(np.ceil((x1 - x0) * shown / 4)) * 4, int(np.ceil((y1 - y0) * shown / 4)) * 4)
    side_w, side_h = 1 << int(np.ceil(np.log2(w))), 1 << int(np.ceil(np.log2(h)))
    out = struct.pack("<IIHHffffff", len(keyed), len(order), side_w, side_h, x0 / W, y0 / H, x1 / W, y1 / H, w / side_w, h / side_h)
    out += bytes(order)
    for f in keyed:
        canvas = Image.new("RGBA", (side_w, side_h), (0, 0, 0, 0))
        canvas.paste(f.crop(box).resize((w, h), Image.LANCZOS), (0, 0))
        levels = dxt5_levels(canvas)
        out += struct.pack("<I", len(levels)) + b"".join(struct.pack("<I", len(l)) + l for l in levels)
    print(f"make_ui: boot Femme {len(keyed)} drawings for {len(order)} pictures, {w} x {h} in {side_w} x {side_h}, from {box}")
    return out


def title_textures():
    """The title screen's own pictures, each a texture of its own (freed after the title): the logo (WB_Title_Logo's
    BACCHUS_logo_mihon_EN, 1874 x 1054 at half size, 150 units above the middle) and the frame round the screen
    (WB_Common_Frame's T_MainGame_RunSkillFrame). The frame is a 16:9 picture: for 4:3 two strips of its plain moulding
    come out (columns 400-640 and 1280-1520 of 1920), so its corners and middle ornaments keep their shape."""
    out = []
    logo = find_texture("BACCHUS_logo_mihon_EN").resize((512, 256), Image.LANCZOS)
    out.append(("logo", round(1874 * 0.5 * SCALE), round(1054 * 0.5 * SCALE), logo))
    frame = np.asarray(find_texture("T_MainGame_RunSkillFrame").resize((1920, 1080), Image.LANCZOS))
    frame = np.concatenate([frame[:, :400], frame[:, 640:1280], frame[:, 1520:]], axis=1)
    out.append(("frame", 640, 480, Image.fromarray(frame, "RGBA").resize((1024, 512), Image.LANCZOS)))
    data = struct.pack("<I", len(out))
    for name, w, h, image in out:
        levels = dxt5_levels(image)
        data += struct.pack("<32sHHHH", name.encode(), w, h, *image.size)
        data += struct.pack("<I", len(levels)) + b"".join(struct.pack("<I", len(l)) + l for l in levels)
    print(f"make_ui: title pictures {', '.join(f'{n} {w} x {h}' for n, w, h, _ in out)}")
    return data


def add_story():
    """The story's texts (story_lists.py), always: a pack without them shows "?" for every line after level 2."""
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import story_lists as s
    for table, keys in (("Event", s.EVENT), ("EndingCall", s.ENDINGS), ("System", s.SYSTEM), ("UI", s.UI), ("Item", s.ITEM),
                        ("Bar_Souls", s.BAR_SOULS), ("SoulsSkill", s.SOULS_SKILL), ("Bar_Femme", s.BAR_FEMME), ("Past", s.PAST)):
        STRINGS[table] = STRINGS.get(table, []) + [key for key in keys if key not in STRINGS.get(table, [])]


def tutorial_strings(strings):
    """The tutorial's texts from docs/tutorial_script.txt: TUT_<NAME>_TITLE, _TEXT and _PRESS for each block (tutorial.cpp)."""
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "docs", "tutorial_script.txt"), encoding="utf-8") as f:
        script = "\n".join(line.rstrip() for line in f.read().split("\n") if not line.startswith("#"))
    for name, block in re.findall(r"^\[(\w+)\]\n(.*?)(?=^\[|\Z)", script, re.S | re.M):
        title, text, press = re.search(r"^TITLE: (.*?)\nTEXT: (.*?)\nPRESS: (.*?)$", block, re.S | re.M).groups()
        if name == "ASK":
            yes, no = re.fullmatch(r"\{A\} (.*?)\s+\{B\} (.*)", press).groups()
            strings.update({"TUT_ASK": title + "\n" + text, "TUT_ASK_YES": yes, "TUT_ASK_NO": no})
            continue
        if name == "GOAL":
            title, text = strings["HELP_000_TITLE"], strings["HELP_000_TEXT"]  # the PC's own words, as the script asks
        strings.update({f"TUT_{name}_TITLE": title, f"TUT_{name}_TEXT": text, f"TUT_{name}_PRESS": "" if press == "{A} OK" else press})


def check_named(strings):
    """Stops when the program names a spoken line or an ending's text that is not in the pack."""
    sources = glob.glob(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "title", "src", "**", "*.cpp"), recursive=True)
    if not sources:
        sys.exit("make_ui: the program's sources are not in title/src")
    named = set()
    for path in sources:
        with open(path, encoding="utf-8") as f:
            named |= set(re.findall(r'"((?:(?:EVE|END|PAST)_|HELP_[0-9])[A-Z0-9_]*[A-Z0-9])"', f.read()))
    missing = sorted(n for n in named - set(strings) if "_SE_" not in n)  # (a scene's sounds are named alike)
    if missing:
        sys.exit(f"make_ui: the program names texts that are not in the pack: {', '.join(missing)}")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--movie", required=True, help="T_FAM_STANDBY_A_TYPEA_03.mp4 from the game")
    parser.add_argument("--boot-movie", required=True, help="T_FAM_STANDBY_A_TYPEC_07.mp4 from the game")
    parser.add_argument("--text", default=os.path.join(ROOT, "assets", "text"))
    parser.add_argument("--out", default=os.path.join(ROOT, "title", "data", "ui.pkl"))
    arguments = parser.parse_args()

    images = []
    for name, w, h in IMAGES:
        images.append((name, find_texture(name).resize((max(1, round(w * SCALE)), max(1, round(h * SCALE))), Image.LANCZOS)))
    name, crop, w, h = BELT
    images.append((name, find_texture(name).crop(crop).resize((round(w * SCALE), round(h * SCALE)), Image.LANCZOS)))
    places, height = pack([i[1] for i in images], 1024)
    atlas_h = 1 << int(np.ceil(np.log2(height)))
    atlas = Image.new("RGBA", (1024, atlas_h), (0, 0, 0, 0))
    for (name, image), (x, y) in zip(images, places):
        atlas.paste(image, (x, y))
    out = b"UIP1" + struct.pack("<I", 1)
    out += struct.pack("<HHI", atlas.size[0], atlas.size[1], len(images))
    for (name, image), (x, y) in zip(images, places):
        assert len(name) <= 64, name
        out += struct.pack("<64sHHHH", name.encode(), x, y, *image.size)
    out += atlas.tobytes()
    print(f"make_ui: {len(images)} images in a 1024 x {atlas_h} atlas")

    add_story()
    strings = dict(EXTRA_STRINGS)
    for table, keys in STRINGS.items():
        text = json.load(open(os.path.join(arguments.text, table + ".json"), encoding="utf-8"))
        for key in keys:
            strings[key] = text[key]
    tutorial_strings(strings)
    check_named(strings)
    characters = sorted(set("".join(chr(c) for c in range(32, 127)) + "\u00d7" + "".join(strings.values())) - {"\n"})  # x: the Type Bonus multiplier
    text_characters = "".join(c for c in characters if ord(c) < 0x2000 or c in "\u25a0\u2588\u2014\u2026\u2018\u2019\u201c\u201d")
    out += struct.pack("<I", len(FONTS))
    for name, file, points, glow in FONTS:
        chosen = GLYPHS if file == "promptfont.ttf" else "0123456789-+/ " if name == "score" else DEATH_CALL if name == "death57" else text_characters
        out += bake_font(name, file, points, glow, chosen)

    out += struct.pack("<I", len(strings))
    for key, value in strings.items():
        k, v = key.encode(), value.encode()
        out += struct.pack("<HH", len(k), len(v)) + k + v
    out += femme(arguments)
    # Two packs: intro.pkl for the warning screen and the title (with the warning screen's Femme and the title's
    # pictures), and ui.pkl for the bar, without them: the bar loads its pack after the scene, with little memory left.
    # loading.pkl is the warning screen's Femme alone, for the loading screen.
    boot = boot_femme(arguments)
    packs = {
        "intro.pkl": out + boot + title_textures(),
        "loading.pkl": boot,
        os.path.basename(arguments.out): out + struct.pack("<IIHHffffff", 0, 0, 0, 0, 0, 0, 0, 0, 0, 0) + struct.pack("<I", 0),
    }
    os.makedirs(os.path.dirname(arguments.out), exist_ok=True)
    for name, data in packs.items():
        path = os.path.join(os.path.dirname(arguments.out), name)
        with open(path, "wb") as f:
            f.write(data)
        print(f"make_ui: {path}: {len(data) / 1024:.0f} KB, {len(strings)} strings")


if __name__ == "__main__":
    main()
