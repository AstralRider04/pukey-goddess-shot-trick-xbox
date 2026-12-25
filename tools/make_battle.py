# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes title/data/battle.pkl, the 2D pictures of the drinking match (level 1), from your own copy of the game, and
title/src/game/battle_data.hpp, the tables the game needs to play them (docs/battle/assets.md explains both).

    python tools/make_battle.py --ffmpeg ffmpeg.exe

Same "EVP1" format as event.pkl (tools/make_event.py): the game reads each picture with EventPack::Load and a whole
clip with LoadPictures(pack, prefix, list), prefix0, prefix1, ... until one is missing. Textures are powers of two; DXT1
with 1-bit alpha (format 2) for Femme's clips (as the toast's fcheer/fdrink), DXT5 (format 5) for what has soft edges.

Not committed: the pictures are the game's (title/data and assets are gitignored); this script and the header are.

Femme's clips (T_FAM_*.mp4, 2560 x 1440 green screen, 24 a second) are drawn on twos and threes: each distinct drawing
is kept once, keyed from the green, and the whole clip is cut to one box (what any of its drawings covers), so the game
places every picture of a clip the same way, from the clip's box alone. Her flipbooks (PF_FAM_*, 1920 x 1080 sprites with
alpha, FRONT and BACK planes) are cut the same way, one box per prefix.
"""
import argparse
from concurrent.futures import ProcessPoolExecutor
import glob
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_ui import HD, ROOT, cut_blocks, dds_blocks, dxt5_levels, key_green  # noqa: E402

TEX = os.path.join(ROOT, "assets", "ui_tex")
BATTLE = os.path.join(TEX, "battle")
UNIT = 640 / 1440            # pixels a UMG unit at 640 x 480 (1440 x 1080 of the 1920 x 1080 canvas is shown)
FEMME_SCALE = 0.35           # pixels on screen per source pixel of her 2560 x 1440 frame (about her size at 4:3 from the stool)
FLIP_SCALE = FEMME_SCALE * 2560 / 1920
DIFF = 20                    # a pixel differs between two frames by more than this (of 255) ...
DIFF_PIXELS = 150            # ... in this many pixels of the 640 x 360 frame: a new drawing (the codec noise is 0 of them)

# Femme's mp4 clips: (prefix, file, loops). The toast's T_FAM_CHEERS_A_TYPEA / T_FAM_DRINK_A_TYPEA_01 are the same files
# (identical bytes) as the battle's Cheers and Drink.Weak; fcheer is reused from event.pkl, fdrw is made again because
# the battle plays the whole 3.3 s drink (the toast cut it at 1 s).
CLIPS = [
    ("fidle1", "T_FAM_STANDBY_A_TYPEA_01", True),
    ("fidle3", "T_FAM_STANDBY_A_TYPEA_03", True),
    ("fidle4", "T_FAM_STANDBY_A_TYPEA_04", True),
    ("fidle5", "T_FAM_STANDBY_A_TYPEA_05", True),    # Idle.Happy: the challenge's opening
    ("fblink", "T_FAM_STANDBY_A_TYPEA_MABATAKI", True),
    ("fshuf", "T_FAM_SHUFFLE_A_TYPEB", False),
    ("fdrw", "T_FAM_DRINK_A_TYPEA_01", False),
    ("fdrs", "T_FAM_DRINK_A_TYPEA_02", False),
    ("fres", "T_FAM_RESULT_A_TYPEA_02", True),
    ("fwinb", "T_FAM_WIN_A_TYPEB", True),
    ("fsug", "T_FAM_SUGGEST_A_TYPEA", False),
    ("fyes", "T_FAM_YES_A_TYPEA", False),
    # Her later drawings: CT_MovieSource_Fam_V3 picks them by the level and her intoxication (title/src/game/battle.cpp's FemmeArt). B: drunk, C: the
    # far end of it and all of level 4.
    ("fidleb", "T_FAM_STANDBY_A_TYPEB_02", True),    # Idle_B_01
    ("fidled", "T_FAM_STANDBY_A_TYPEB", True),       # Idle_B_00
    ("fstare", "T_FAM_STANDBY_A_TYPEC_03", True),    # Idle_C_03: level 4
    ("fwander", "T_FAM_STANDBY_A_TYPEC_01", True),   # Idle_C_01: level 4 from 36, her plane crossing the bar
    ("fsquash", "T_FAM_STANDBY_A_TYPEC_07", True),   # Idle_C_07: level 4's Result.Strong, and Result_Final
    ("fhands", "T_FAM_STANDBY_A_TYPEC_05", True),    # Idle_C_05: level 4's Suggest
    ("ftoss", "T_FAM_STANDBY_A_TYPEC_06", False),    # Idle_C_06: level 4's Suggest.Yes (looped behind the cut-in)
    ("fchb", "T_FAM_CHEERS_A_TYPEB", False),
    ("fchc", "T_FAM_CHEERS_A_TYPEC_01", False),
    ("fchz", "T_FAM_CHEERS_A_TYPEC_02", False),      # Cheer_C_01: FinalCheers
    ("fdwb", "T_FAM_DRINK_B_TYPEA_01", False),
    ("fdsb", "T_FAM_DRINK_B_TYPEA_02", False),
    ("fdwc", "T_FAM_DRINK_A_TYPEC_01", False),
    ("fdsc", "T_FAM_DRINK_A_TYPEC_02", False),       # (and FinalDrink)
    ("fresb", "T_FAM_RESULT_A_TYPEB_02", True),
    ("fresc", "T_FAM_RESULT_A_TYPEC", True),
    ("fsugb", "T_FAM_SUGGEST_A_TYPEB", False),
    ("fsugc", "T_FAM_SUGGEST_A_TYPEC", False),
    ("fyesb", "T_FAM_YES_A_TYPEB", False),
    ("fyesc", "T_FAM_YES_A_TYPEC", False),
    ("fpukd", "T_FAM_PUKE_A_03", False),             # Puke_02: levels 3 and 5
    ("fpuks", "T_FAM_PUKE_A_05", True),              # Puke_04: level 4
    ("fpuko", "T_FAM_PUKE_A_04", False),             # Puke_03: the overkill of levels 1 to 3
    ("fpukx", "T_FAM_PUKE_A_06", False),             # Puke_05: the overkill of level 4
    ("flast", "T_FAM_STANDBY_A_TYPEC_04", True),     # Idle_C_04: CS_EVENT_230_00's words
]
# Where the size by FEMME_SCALE does not do: her plane crossing the bar (nearer 256 than 512, and blocky at it), and the vomit's flat boxes.
TEXTURE_SIZE = {"fwander": (512, 512), "fpukef": (512, 256), "fpukcf": (512, 128)}
# fblink is fidle1 with a blink at the end: its drawings that are fidle1's are not made again (fidle1 is on screen anyway).
SHARES = {"fblink": "fidle1"}
BASES = {}  # prefix -> (the 640 x 360 frames of its distinct drawings, its box), for what is shared
# The toast's own clips, cut as make_event.py cuts them, to put their box in the header (and check it against event.pkl).
TOAST_CHEER_CHANGES = [0, 3, 6, 9, 11, 13, 16]

# Femme's flipbooks (key frames read from the PaperFlipbook assets): prefix, sprite texture prefix, then runs of
# (sprite id, frames held), the frames per second (the asset's FramesPerSecond; 15 is the default of FP_FAM_RESULT_*), loops.
PUKE = [("0001", 3), ("0004", 3), ("0007", 3), ("0010", 4), ("0014", 5), ("0019", 3), ("0022", 3), ("0025", 3), ("0028", 6)]
RESULT = [("0001", 9), ("0010", 3), ("0013", 3), ("0001", 5)]
PUKE2 = [("0001", 6), ("0007", 3), ("0010", 3), ("0013", 4), ("0017", 4), ("0021", 4), ("0025", 4), ("0029", 2), ("0031", 4), ("0035", 3)]
RESULT_C = [("0001", 1), ("0002", 1), ("0003", 1), ("0004", 1)]
ROLL = [("0001", 2), ("0003", 2), ("0005", 2)]
WIN_BACK = [("0001", 3), ("0004", 3), ("0007", 3), ("0010", 3), ("0013", 3), ("0016", 1), ("0017", 1), ("0018", 2), ("0020", 13)]
WIN_FRONT = [("0001", 16), ("0017", 1), ("0018", 2), ("0020", 13)]
FLIPBOOKS = [
    ("fpukef", "T_FAM_PUKE_A_01_FRONT_", PUKE, 24, False),
    ("fpukeb", "T_FAM_PUKE_A_01_BACK_", PUKE, 24, False),
    ("frsbf", "T_FAM_RESULT_A_TYPEB_01_FRONT_", RESULT, 15, True),
    ("frsbb", "T_FAM_RESULT_A_TYPEB_01_BACK_", RESULT, 15, True),
    ("fwinaf", "T_FAM_WIN_A_TYPEA_FRONT_", WIN_FRONT, 24, False),
    ("fwinab", "T_FAM_WIN_A_TYPEA_BACK_", WIN_BACK, 24, False),
    # Later drawings (as CLIPS' B and C): Result.Weak's A_01 and C_01, level 4's (Idle_C_02), and level 2's puke (Puke_01).
    ("frsaf", "T_FAM_RESULT_A_TYPEA_01_FRONT_", RESULT, 24, True),
    ("frsab", "T_FAM_RESULT_A_TYPEA_01_BACK_", RESULT, 24, True),
    ("frscf", "T_FAM_RESULT_A_TYPEC_01_FRONT_", RESULT_C, 15, True),
    ("frscb", "T_FAM_RESULT_A_TYPEC_01_BACK_", RESULT_C, 15, True),
    ("frollf", "T_FAM_STANDBY_A_TYPEC_02_FRONT_", ROLL, 15, True),
    ("frollb", "T_FAM_STANDBY_A_TYPEC_02_BACK_", ROLL, 15, True),
    ("fpukcf", "T_FAM_PUKE_A_02_FRONT_", PUKE2, 24, False),
    ("fpukcb", "T_FAM_PUKE_A_02_BACK_", PUKE2, 24, False),
]

# The glass flipbooks (1200 x 1200 sprites, pivot at the centre): prefix, sprite names, then the frame sequence (the
# sprite shown on each frame of 24 a second).
G_START = ["T_GLASS_A_TYPEA_START_" + n for n in ("0001", "0003", "0005", "0008", "0011", "0014")]
G_LOOP = ["T_GLASS_A_TYPEA_LOOP_" + n for n in ("0001", "0004", "0007", "0010")]
G_SELECT = ["T_GLASS_A_TYPEA_SELECT_%04d" % n for n in range(1, 10)]
G_TYPEB = ["T_GLASS_A_TYPEB_" + n for n in ("0001", "0004", "0007", "0010", "0013", "0016", "0019", "0022")]
GLASS = [("gstart", G_START), ("gloop", G_LOOP), ("gsel", G_SELECT), ("gtypeb", G_TYPEB)]

BOTTLES = [
    ("bottle_hellmouth", "T_BOTTLE_I_00_Hellmouth_010"),
    ("bottle_hellquila", "T_BOTTLE_I_00_Hellquila_020"),
    ("bottle_water", "T_BOTTLE_I_01_Water_030"),
    ("bottle_hellspirytus", "T_BOTTLE_I_01_Hellspiritus_040"),
    # The special drinks (DA_Drink_0050 to 0110; Astaquila, 0120, only turns into another drink and is not drawn).
    ("bottle_lucifabsinthe", "T_BOTTLE_I_01_Lucifabsinthe_050"),
    ("bottle_belphemead", "T_BOTTLE_I_01_Belphemead_060"),
    ("bottle_asmoretto", "T_BOTTLE_I_01_Asmoretto_070"),
    ("bottle_satavodka", "T_BOTTLE_I_01_Satavodka_080"),
    ("bottle_mamontreau", "T_BOTTLE_I_01_Mamontreau_090"),
    ("bottle_leviavit", "T_BOTTLE_I_01_Leviavit_100"),
    ("bottle_beelzebourbon", "T_BOTTLE_I_01_Beelzebourbon_110"),
    # Astaquila (DA_Drink_0120): only Femme's rule 6 makes it, of a Hellquila.
    ("bottle_astaquila", "T_BOTTLE_I_01_Astarquila_120"),
]
# Femme's rules (title/src/game/rules.cpp): the board's rule cards (the assets/agent_rules exports) and the cut-in flipbooks of her
# accepted rule, one per category (PF_FAM_TRICK_TYPE-BOTTLE / -RULE / -CARD: 42 frames at 24 a second, sprites centred on a
# 1280 x 720 canvas; the bottle's are 720 x 720 and sit in its middle). The double ones (two rules at once) are not made.
RULES = os.path.join(ROOT, "assets", "agent_rules")
RULE_CARDS = [("ricon01", "RuleIcon_01"), ("ricon02", "RuleIcon_02"), ("ricon03", "RuleIcon_03"), ("ricon05", "RuleIcon_05"),
              ("ricon06", "RuleIcon_06"), ("ricon08", "RuleIcon_08"), ("ricon09", "RuleIcon_09")]
# The cut-ins: one rule's (by its category) and two rules' at once (the DOUBLE flipbooks: first rule's category, then the partner's, as
# DA_FamTrickCutIn keys them: BottleRule is a Bottle rule with a Rule one, the pair in either order).
CUTINS = [("cib", "PF_FAM_TRICK_TYPE-BOTTLE"), ("cir", "PF_FAM_TRICK_TYPE-RULE"), ("cic", "PF_FAM_TRICK_TYPE-CARD"),
          ("cxbb", "PF_FAM_TRICK_TYPE-BOTTLE-BOTTLE"), ("cxbr", "PF_FAM_TRICK_TYPE-BOTTLE-RULE"), ("cxbc", "PF_FAM_TRICK_TYPE-BOTTLE-CARD"),
          ("cxrr", "PF_FAM_TRICK_TYPE-RULE-RULE"), ("cxrc", "PF_FAM_TRICK_TYPE-RULE-CARD"), ("cxcc", "PF_FAM_TRICK_TYPE-CARD-CARD")]
# The trick cards' art (DA_SkillItemV2 Icon) by card id: c<id>r<rank 0..3> is its LEVEL<rank + 1>; cl<rank> and cb<rank> are the
# Demon's Liver and Bad Buzz cards (ids 101 to 104 and 201 to 204).
CARDS = {"c1": "00_Check_010", "c2": "00_Twohand_020", "c3": "01_Cooldown_030", "c4": "01_Demonblessing_090", "c5": "01_Madnessbell_060",
         "c6": "01_Breakthrough_080", "c7": "01_Doping_110", "c8": "01_Heavenhell_050", "c9": "01_Pukeykiss_070", "c10": "01_Resetshot_100",
         "cl": "02_Demonliver_500", "cb": "02_Baddrunk_510"}
RL_TEX = os.path.join(ROOT, "assets", "agent_rl", "tex")  # Femme's rules 2 and 6 and Astaquila's bottle, exported later
CARDS_TEX = os.path.join(ROOT, "assets", "agent_cards", "tex")  # the cards' and special bottles' art exported beside the UI's
DIGITS = ["-"] + [str(n) for n in range(10)]
FIRE_SPRITES = ["0001", "0002", "0004", "0007", "0009", "0012", "0014", "0017", "0020", "0022", "0024", "0026", "0028", "0029",
                "0030", "0032", "0035"]


def find(name):
    hits = (glob.glob(os.path.join(TEX, "**", name + ".png"), recursive=True) or glob.glob(os.path.join(CARDS_TEX, name + ".png"))
            or glob.glob(os.path.join(RL_TEX, name + ".png")))
    if not hits:
        sys.exit(f"make_battle: {name}.png is not in assets/ui_tex (see docs/battle/assets.md for how to export it)")
    return Image.open(hits[0]).convert("RGBA")


def find_rules(sub, name):
    path = os.path.join(RULES, sub, name + ".png")
    if not os.path.exists(path) and sub == "icons":
        path = os.path.join(RL_TEX, name + ".png")
    if not os.path.exists(path):
        sys.exit(f"make_battle: {path} is missing (export it with the Exporter's --texture, see docs/battle/rules.md section 9)")
    return Image.open(path).convert("RGBA")


def pow2_near(n, low=4, high=512):
    """The power of two nearest n (in the log), within low .. high."""
    return int(min(high, max(low, 1 << int(round(np.log2(max(n, 1)))))))


def pow2_up(n, low=4, high=512):
    return int(min(high, max(low, 1 << int(np.ceil(np.log2(max(n, 1)))))))


def resize(image, size):
    """Resizes RGBA with the colour weighted by its alpha, so a soft edge does not darken."""
    a = np.asarray(image.convert("RGBA")).astype(np.float32)
    alpha = a[..., 3:] / 255
    premult = np.dstack([a[..., :3] * alpha, a[..., 3:]])
    planes = [np.asarray(Image.fromarray(premult[..., i]).resize(size, Image.LANCZOS)) for i in range(4)]
    out = np.stack(planes, -1)
    alpha = np.clip(out[..., 3:] / 255, 0, 1)
    rgb = np.where(alpha > 1e-4, out[..., :3] / np.maximum(alpha, 1e-4), 0)
    return Image.fromarray(np.clip(np.round(np.dstack([rgb, out[..., 3:]])), 0, 255).astype(np.uint8), "RGBA")


def drawn(image, threshold=128):
    """The box (left, top, right, bottom) where the alpha is above threshold."""
    return image.getchannel("A").point(lambda a: 255 if a > threshold else 0).getbbox()


def union(boxes):
    return (min(b[0] for b in boxes), min(b[1] for b in boxes), max(b[2] for b in boxes), max(b[3] for b in boxes))


def picture(name, box, image, fmt, mipmaps=False, grid=(1, 1)):
    """One entry: box = (x, y, w, h) of the drawn part in its source canvas; fmt 2 DXT1 with 1-bit alpha, 5 DXT5."""
    if mipmaps:
        levels = dxt5_levels(image)
    elif fmt == 2:
        levels = [cut_blocks(image)]
    else:
        levels = [dds_blocks(image, "DXT5")]
    data = struct.pack("<I", len(levels)) + b"".join(struct.pack("<I", len(level)) + level for level in levels)
    assert len(name.encode()) < 32, name
    return name, box, grid, image.size, fmt, data


def extract(ffmpeg, mp4, work):
    subprocess.run([ffmpeg, "-hide_banner", "-loglevel", "error", "-i", mp4, "-vf", HD, os.path.join(work, "f%03d.png")], check=True)
    return sorted(glob.glob(os.path.join(work, "f*.png")))


def distinct_drawings(frames):
    """Where a clip changes drawing: (change frames, the picture each change shows, the frame of each distinct picture).
    A drawing that comes back (A B A) is the same picture."""
    small = [np.asarray(Image.open(f).convert("RGB").resize((640, 360), Image.BILINEAR)).astype(np.int32) for f in frames]

    def differs(a, b):
        return int((np.abs(small[a] - small[b]).max(axis=2) > DIFF).sum()) >= DIFF_PIXELS

    changes, shows, firsts = [0], [0], [0]
    for i in range(1, len(small)):
        if not differs(i, i - 1):
            continue
        same = next((k for k, first in enumerate(firsts) if not differs(i, first)), None)
        if same is None:
            firsts.append(i)
            same = len(firsts) - 1
        changes.append(i)
        shows.append(same)
    return changes, shows, firsts, small


def same_drawing(a, b):
    return int((np.abs(a - b).max(axis=2) > DIFF).sum()) < DIFF_PIXELS


def femme_clip(ffmpeg, prefix, name, loops, entries, tables):
    with tempfile.TemporaryDirectory() as work:
        frames = extract(ffmpeg, os.path.join(BATTLE, "fam", name + ".mp4"), work)
        changes, shows, firsts, small = distinct_drawings(frames)
        keyed = {i: key_green(Image.open(frames[i])) for i in firsts}
    base = BASES.get(SHARES.get(prefix))
    sharing = None
    if base is not None:
        # Which drawings are the base clip's; the rest need the base's box to hold them (else it is not shared).
        match = {k: next((j for j, b in enumerate(base[0]) if same_drawing(small[first], b)), None) for k, first in enumerate(firsts)}
        fresh = [k for k in range(len(firsts)) if match[k] is None]
        bl, bt, bw, bh = base[1]
        boxes = [drawn(keyed[firsts[k]]) for k in fresh]
        if all(b is None or (b[0] >= bl and b[1] >= bt and b[2] <= bl + bw and b[3] <= bt + bh) for b in boxes):
            sharing = (SHARES[prefix], len(base[0]), match, fresh)
    if sharing:
        left, top, right, bottom = bl, bt, bl + bw, bt + bh
        order = sharing[3]
        number = {k: len(base[0]) + n for n, k in enumerate(order)}
        number.update({k: j for k, j in sharing[2].items() if j is not None})
        shows = [number[k] for k in shows]
        kept = [firsts[k] for k in order]
    else:
        # A drawing with nothing in it (she is off the screen) is no picture: its changes show -1.
        seen = [k for k, i in enumerate(firsts) if drawn(keyed[i]) is not None]
        shows = [seen.index(k) if k in seen else -1 for k in shows]
        firsts = [firsts[k] for k in seen]
        left, top, right, bottom = union([drawn(keyed[i]) for i in firsts])
        left, top, right, bottom = max(left - 2, 0), max(top - 2, 0), min(right + 2, 2560), min(bottom + 2, 1440)
        kept = firsts
    tw, th = TEXTURE_SIZE.get(prefix) or (pow2_near((right - left) * FEMME_SCALE), pow2_near((bottom - top) * FEMME_SCALE))
    tw = th = max(tw, th) if prefix not in TEXTURE_SIZE else tw  # never narrower than tall (see make_event.texture_for)
    for n, i in enumerate(kept):
        entries.append(picture(f"{prefix}{n}", (left, top, right - left, bottom - top),
                               keyed[i].crop((left, top, right, bottom)).resize((tw, th), Image.LANCZOS), 2))
    BASES[prefix] = ([small[i] for i in firsts], (left, top, right - left, bottom - top))
    tables.append(dict(prefix=prefix, source=name + ".mp4", frames=len(frames), fps=24, loop=loops, canvas=(2560, 1440),
                       box=(left, top, right - left, bottom - top), pictures=len(kept), changes=changes, shows=shows, tex=(tw, th),
                       shared=(sharing[0], sharing[1]) if sharing else (None, 0)))
    print(f"make_battle: {prefix}: {len(frames)} frames, {len(kept)} pictures"
          f"{' (+ ' + str(sharing[1]) + ' of ' + sharing[0] + ')' if sharing else ''}, box {tables[-1]['box']}, {tw}x{th}")


def clip_job(ffmpeg, clips):
    """Clips made one after the other in a process of their own (one that shares another's drawings comes with it): [(prefix, entries, tables)]."""
    made = []
    for prefix, name, loops in clips:
        entries, tables = [], []
        femme_clip(ffmpeg, prefix, name, loops, entries, tables)
        made.append((prefix, entries, tables))
    return made


def toast_box(ffmpeg, name, changes):
    with tempfile.TemporaryDirectory() as work:
        frames = extract(ffmpeg, os.path.join(TEX, "toast", name), work)
        boxes = [drawn(key_green(Image.open(frames[i]))) for i in changes]
    left, top, right, bottom = union(boxes)
    return left, top, right - left, bottom - top


def flipbook(prefix, texture, runs, fps, loops, entries, tables):
    ids = []
    for sprite, _ in runs:
        if sprite not in ids:
            ids.append(sprite)
    all_images = {sprite: find(texture + sprite) for sprite in ids}
    # A sprite with nothing drawn (the front plane before it is wanted) is no picture: its change shows -1.
    blank = {sprite for sprite, image in all_images.items() if drawn(image, 8) is None}
    images = [all_images[sprite] for sprite in ids if sprite not in blank]
    left, top, right, bottom = union([drawn(i) for i in images])
    left, top, right, bottom = max(left - 2, 0), max(top - 2, 0), min(right + 2, 1920), min(bottom + 2, 1080)
    # Soft alpha (a lot of partly transparent pixels) needs DXT5; otherwise DXT1's 1-bit alpha does, at half the size.
    a = np.concatenate([np.asarray(i.getchannel("A")).ravel() for i in images])
    soft = float(((a > 8) & (a < 248)).sum()) / max(1, int((a > 8).sum()))
    fmt = 5 if soft > 0.02 else 2
    tw = pow2_near((right - left) * FLIP_SCALE, 8)
    th = pow2_near((bottom - top) * FLIP_SCALE, 8)
    tw, th = TEXTURE_SIZE.get(prefix) or (max(tw, th), max(tw, th))
    for i, image in enumerate(images):
        entries.append(picture(f"{prefix}{i}", (left, top, right - left, bottom - top),
                               resize(image.crop((left, top, right, bottom)), (tw, th)), fmt))
    picture_of = {sprite: (-1 if sprite in blank else [s for s in ids if s not in blank].index(sprite)) for sprite in ids}
    changes, shows, frame = [], [], 0
    for sprite, held in runs:
        changes.append(frame)
        shows.append(picture_of[sprite])
        frame += held
    # Runs of the same sprite in a row are one change.
    keep = [i for i in range(len(changes)) if i == 0 or shows[i] != shows[i - 1]]
    changes, shows = [changes[i] for i in keep], [shows[i] for i in keep]
    tables.append(dict(prefix=prefix, source=texture + "*", frames=frame, fps=fps, loop=loops, canvas=(1920, 1080),
                       box=(left, top, right - left, bottom - top), pictures=len(images), changes=changes, shows=shows, tex=(tw, th)))
    print(f"make_battle: {prefix}: {frame} frames, {len(images)} sprites ({len(blank)} blank), box {tables[-1]['box']}, {tw}x{th}, "
          f"{'DXT5' if fmt == 5 else 'DXT1'} (soft alpha {soft:.1%})")


def cutin(prefix, flipbook, entries, tables, tex=(256, 256)):
    """One cut-in flipbook of the rules (PF_FAM_TRICK_TYPE-*): its sprites cut to one box of the 1280 x 720 canvas."""
    import json
    keys = json.load(open(os.path.join(RULES, "pf", flipbook + ".json")))[0]["Properties"]["KeyFrames"]
    names = [k["Sprite"]["ObjectName"].split("'")[1][:-len("_Sprite")] for k in keys]
    ids = []
    for n in names:
        if n not in ids:
            ids.append(n)
    images = {n: find_rules("tex", n) for n in ids}
    offset = {n: ((1280 - im.size[0]) // 2, (720 - im.size[1]) // 2) for n, im in images.items()}
    blank = {n for n, im in images.items() if drawn(im, 8) is None}
    kept = [n for n in ids if n not in blank]
    boxes = [drawn(images[n], 8) for n in kept]
    left = min(b[0] + offset[n][0] for b, n in zip(boxes, kept))
    top = min(b[1] + offset[n][1] for b, n in zip(boxes, kept))
    right = max(b[2] + offset[n][0] for b, n in zip(boxes, kept))
    bottom = max(b[3] + offset[n][1] for b, n in zip(boxes, kept))
    left, top, right, bottom = max(left - 2, 0), max(top - 2, 0), min(right + 2, 1280), min(bottom + 2, 720)
    tw, th = tex
    for i, n in enumerate(kept):
        canvas = Image.new("RGBA", (1280, 720), (0, 0, 0, 0))
        canvas.alpha_composite(images[n], offset[n])
        entries.append(picture(f"{prefix}{i}", (left, top, right - left, bottom - top),
                               resize(canvas.crop((left, top, right, bottom)), (tw, th)), 5))
    changes, shows = [], []
    for frame, n in enumerate(names):
        show = -1 if n in blank else kept.index(n)
        if not shows or shows[-1] != show:
            changes.append(frame)
            shows.append(show)
    tables.append(dict(prefix=prefix, source=flipbook, frames=len(names), fps=24, loop=False, canvas=(1280, 720),
                       box=(left, top, right - left, bottom - top), pictures=len(kept), changes=changes, shows=shows, tex=(tw, th)))
    print(f"make_battle: {prefix}: {len(names)} frames, {len(kept)} sprites ({len(blank)} blank), box {tables[-1]['box']}, {tw}x{th} DXT5")


def nine_slice(source, margin, units, k=2):
    """The 9-slice plate drawn at units (w, h), its corners at their source pixel size in units (as UMG draws a Box brush),
    rendered k pixels a unit."""
    l, t = margin
    w, h = units
    src = source.convert("RGBA")
    sw, sh = src.size
    xs, ys = [0, l, sw - l, sw], [0, t, sh - t, sh]
    ox, oy = [0, l * k, (w - l) * k, w * k], [0, t * k, (h - t) * k, h * k]
    out = Image.new("RGBA", (int(w * k), int(h * k)))
    for j in range(3):
        for i in range(3):
            part = src.crop((xs[i], ys[j], xs[i + 1], ys[j + 1]))
            size = (int(round(ox[i + 1] - ox[i])), int(round(oy[j + 1] - oy[j])))
            out.paste(resize(part, size), (int(round(ox[i])), int(round(oy[j]))))
    return out


def glass(entries, tables):
    images = {name: find(name) for _, names in GLASS for name in names}
    left, top, right, bottom = union([drawn(i, 8) for i in images.values()])
    left, top, right, bottom = max(left - 2, 0), max(top - 2, 0), min(right + 2, 1200), min(bottom + 2, 1200)
    tw = th = 128  # drawn about 55 to 150 pixels wide on a 640 x 480 screen (the quad is 30 cm of a ~150 cm view)
    for prefix, names in GLASS:
        for i, name in enumerate(names):
            entries.append(picture(f"{prefix}{i}", (left, top, right - left, bottom - top),
                                   resize(images[name].crop((left, top, right, bottom)), (tw, th)), 5, mipmaps=True))
    tables.append(dict(box=(left, top, right - left, bottom - top), tex=(tw, th)))
    print(f"make_battle: glass sprites: {len(images)} at box {tables[-1]['box']} of 1200 x 1200, {tw}x{th} DXT5 with mipmaps")


GLOW_EDGE = 72  # texels round a number for its glow


CIRCLE_LINES, CIRCLE_LIGHT = 640, (960, 1760)  # texels of T_MAT_CIRCLE (800 are the plane) in the two pictures


def circle(entries):
    """The turning circle under an open glass (NS_Glass: T_MAT_CIRCLE, white x 2000) in two pictures: its lines with the light close to them, which turn,
    and the wide light, which does not and is stretched in depth to look round from the player's seat. The four strengths and sizes are fitted to the
    circles in the game's first trailer on Steam at 42.3 seconds (docs/battle/props.md); there the ring of 284 texels is 62 pixels wide and 22.5 high."""
    art = np.asarray(Image.open(os.path.join(ROOT, "assets", "glass_circle", "T_MAT_CIRCLE.png")).convert("RGBA").getchannel("A"), np.float32) / 255
    across, deep = 284 / 62, 284 / 22.5  # texels of the picture a pixel of the trailer

    def blur(values, columns, rows):
        for axis, sigma in ((0, rows), (1, columns)):
            kernel = np.exp(-0.5 * (np.arange(-int(3 * sigma) - 1, int(3 * sigma) + 2) / sigma) ** 2)
            values = np.apply_along_axis(lambda line: np.convolve(line, kernel / kernel.sum(), "same"), axis, values)
        return values

    def add(name, alpha, size):
        rgba = np.full((*alpha.shape, 4), 255, np.uint8)
        rgba[..., 3] = (alpha * 255 + 0.5).astype(np.uint8)
        entries.append(picture(name, (0, 0, alpha.shape[1], alpha.shape[0]), resize(Image.fromarray(rgba, "RGBA"), size), 5, mipmaps=True))

    pixel = np.sqrt(across * deep)
    lines = np.clip(1.773 * blur(art, 0.29 * pixel, 0.29 * pixel), 0, 1)
    near = np.clip(1.22 * blur(art, 1.758 * pixel, 1.758 * pixel), 0, 1)
    alpha = 1 - (1 - lines) * (1 - near)
    edge = (800 - CIRCLE_LINES) // 2
    add("circle", alpha[edge:-edge, edge:-edge], (256, 256))

    wide, tall = CIRCLE_LIGHT
    y, x = np.mgrid[0:800, 0:800] - 399.5
    ring = np.hypot(x, y).astype(int)
    turned = (np.bincount(ring.ravel(), art.ravel()) / np.bincount(ring.ravel()))[ring]
    padded = np.pad(turned, (((tall - 800) // 2,) * 2, ((wide - 800) // 2,) * 2))
    add("circlelight", np.clip(1.613 * blur(padded, 13.828 * across, 13.828 * deep), 0, 1), (64, 64))


def number_glow(entries):
    """The red light round the number pointed at, at levels 3 and 4 (M_PP_LevelLook's FocusGlow: docs/look.md), white with its strength as alpha: the
    share of 32 places round a pixel that lie in the number. Its 24 pixels of a 1080 line screen are on the number's 14 cm plane, at 11.2 pixels a centimetre."""
    for i in (*range(11, 22), 23):
        art = np.asarray(find(f"T2DA_Number_{i:02d}").convert("RGBA").getchannel("A"))
        tall, wide = art.shape
        number = np.zeros((tall + 2 * GLOW_EDGE, wide + 2 * GLOW_EDGE), bool)
        number[GLOW_EDGE:-GLOW_EDGE, GLOW_EDGE:-GLOW_EDGE] = art >= 128
        padded = np.pad(number, GLOW_EDGE)
        near = np.zeros(number.shape, np.float32)
        for reach, weight, turn in ((0.25, 4, 11.25), (0.5, 3, 22.5), (0.75, 2, 33.75), (1.0, 1, 0)):
            for angle in np.radians(turn + 45 * np.arange(8)):
                x, y = (int(round(24 * reach * side * texels / (size * 11.2))) for side, texels, size in ((np.cos(angle), wide, 10.5), (np.sin(angle), tall, 14)))
                near += weight * padded[GLOW_EDGE + y:GLOW_EDGE + y + number.shape[0], GLOW_EDGE + x:GLOW_EDGE + x + number.shape[1]]
        rgba = np.full((*number.shape, 4), 255, np.uint8)
        rgba[..., 3] = np.where(number, 0, near / 80 * 0.6 * 255 + 0.5).astype(np.uint8)
        alpha = Image.fromarray(rgba[..., 3]).resize((128, 128), Image.BOX)
        entries.append(picture(f"glow{i}", (0, 0, number.shape[1], number.shape[0]), Image.merge("RGBA", [Image.new("L", (128, 128), 255)] * 3 + [alpha]), 5))


def hud(entries):
    """The HUD pieces: each at the size it is drawn at 640 x 480 (the widget's units x 640/1440), its texture the next
    power of two up. A note says which widget the piece is from."""
    def add(name, image, units, note="", tex=None, mipmaps=False, rotate=False):
        w, h = units
        if tex is None:
            tex = (pow2_up(w * UNIT, 8, 512), pow2_up(h * UNIT, 8, 512))
        sized = resize(image, (tex[1], tex[0]) if rotate else tex)
        if rotate:
            sized = sized.transpose(Image.ROTATE_90)
        entries.append(picture(name, (0, 0, image.size[0], image.size[1]), sized, 5, mipmaps=mipmaps))

    add("plate", nine_slice(find("Bacchus_GUI_01_DaialogueBASE-01_DialogueBox"), (108, 16), (670, 90)), (670, 90),
        "WB_MainGame_SelectGlassGuide Image_Plate, the 9-slice (margins 0.055 / 0.025 of 1970 x 660) already drawn at 670 x 90")
    add("obiwhite", find("DialogueBox_Obi_White"), (500, 34.5), "WB_MainGame_RountTurnCount / CurrentFamRule bar (1000 x 69 at render scale 0.5); tint it for the rule")
    add("bonus", find("daialgue_0316"), (984, 234), "WB_MainGame_DrinkDeckBonus panel")
    add("bonusobi", find("Bacchus_GUI_01_DaialogueBASE-02_Fam_Obi"), (570, 38), "WB_MainGame_DrinkDeckBonus header strip")
    add("coin", find("Bacchus_GUI_10_CoinFlip_coin_back"), (80, 80), "WB_MainGame_DrinkDeckBonus coin_back")
    add("handcoin", find("Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_money_coin"), (50.5, 50.5), "WB_Choise Hand_money_coin (the cost under Change)")
    add("moneyobi", find("Bacchus_GUI_08_Money_Money_obi"), (456, 107.5), "WB_Coin Money_obi (coin counter strip, left edge)")
    for d in DIGITS:
        # Each digit's cell is 114.5 x 165 units at DrinkResult scale 0.6; they differ in width (the 1 is 136 x 328) and are all stretched to it.
        add(f"dig{d}" if d != "-" else "digminus", find(f"N2_{d}_Number_blackborder"), (114.5 * 0.6, 165 * 0.6),
            "DrinkResult digit N2_%s_Number_blackborder" % d, tex=(64, 64))
    # T2DA_Number (BaseM_T2DArrayAnimation's slices, exported with the exporter's --texarray): 0-9, "?" (10), the same
    # pink for a focused label (11-21), "-" (22, focused 23). BP_Drink's and BP_Glass's number planes.
    for i in range(24):
        add(f"num{i:02d}", find(f"T2DA_Number_{i:02d}"), (317 * 0.2, 438 * 0.2), f"T2DA_Number slice {i}", tex=(128, 128))
    for name, file in RULE_CARDS:
        add(name, find_rules("icons", file), (175, 107.5), "BP_Board RuleIcon_Right: " + file, tex=(128, 64))
    add("ricon_bowl", find_rules("icons", "T_Bowl01_C"), (175, 107.5), "the icon of rules without one of their own (T_Bowl01_C, a plain card)", tex=(32, 32))
    add("rule01", find_rules("icons", "Bacchus_GUI_09_BOARDlayout_02_rule01"), (100, 100), "BP_Board RuleIcon_Left", tex=(128, 128))
    add("divider", find("Bacchus_GUI_09_BOARDlayout_02_shikiri"), (10, 335), "board face divider; TEXTURE IS TURNED 90 DEGREES (256 x 16): draw it upright with the UVs turned",
        tex=(256, 16), rotate=True)
    add("underline", find("Bacchus_GUI_09_BOARDlayout_02_line_Dup_0"), (143.5, 17), "board face score underline", tex=(64, 8))
    add("lineabv", find("line_alcohol"), (654, 36), "WB_MainGame_Board_Drink Image_Line0 on the board's back: stretched across its box, drawn turned 180 degrees",
        tex=(256, 32))
    # The hand choice's 2-line labels (Change with its cost; the 1-line ones are in event.pkl: obiL obiR obiLf obiRf).
    choice = os.path.join(TEX, "choice")
    for name, file in (("obiL2", "Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_normal_obi_2W_Dup_0"),
                       ("obiL2f", "Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_Hand_focus_obi_2W_Dup_0"),
                       ("obiR2", "Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_normal_obi_2W_Dup_1"),
                       ("obiR2f", "Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_Hand_focus_obi_2W_Dup_1")):
        add(name, Image.open(os.path.join(choice, file + ".png")).convert("RGBA"), (504, 174.5),
            "WB_Choise two-line label strip " + ("normal" if not name.endswith("f") else "focused"), tex=(256, 128))
    # The trick cards (WB_MainGame_SkillCard: 225 x 400, the 452 x 800 BC7 art at rank 1) and their info panel's pieces.
    cards = [(f"{key}r{rank}" if key[1:].isdigit() else f"{key}{rank}", f"T_CARD_I_{art}_LEVEL{rank + 1}") for key, art in CARDS.items() for rank in range(4)]
    for name, file in cards + [("cardback", "T_CARD_I_99_Background")]:
        add(name, find(file), (225, 400), "trick card " + file, tex=(128, 256))
    add("cardcheck", find("T_CardCheck"), (104, 78), "WB_MainGame_SkillCard DiscardCheck (a card to discard)", tex=(64, 32))
    add("cardobi", find("T_MainGame_BeforeStart_V2_Obi"), (570, 38), "WB_CommonDialogue heading strip (the player's)", tex=(256, 16))
    add("cardline", find("line_0316"), (906, 4), "WB_CommonDialogue divider", tex=(512, 4))
    # Check's flame (PF_TRICKEFFECT_FIRE_A: 17 drawings of 35 frames at 24 a second, on the glass): fire0 .. fire16, each
    # the union box of the 640 x 480 canvas (the box in the entry), 128 x 128 DXT5.
    fires = [find(f"T_TRICKEFFECT_FIRE_A_{n}").resize((640, 480), Image.LANCZOS) for n in FIRE_SPRITES]
    box = union([b for b in (drawn(f, 8) for f in fires) if b is not None])  # the last drawing is empty: the flame gone
    for i, f in enumerate(fires):
        crop = f.crop(box)
        entries.append(picture(f"fire{i}", (box[0], box[1], box[2] - box[0], box[3] - box[1]), resize(crop, (128, 128)), 5))


def write_pack(entries, path):
    header_bytes = 4 + 4 + 4 + len(entries) * (32 + 2 * 10 + 8)
    out, blobs, offset = b"EVP1" + struct.pack("<II", 1, len(entries)), b"", header_bytes
    for name, (x, y, w, h), (cols, rows), (tw, th), fmt, data in entries:
        out += struct.pack("<32sHHHHHHHHHHII", name.encode(), x, y, w, h, cols, rows, tw, th, fmt, 0, offset, len(data))
        blobs += data
        offset += len(data)
    out += blobs
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(out)
    return len(out)


def array(name, values, comment):
    body = ", ".join(str(v) for v in values)
    return f"// {comment}\nconstexpr int {name}[] = {{{body}}};"


def write_header(path, tables, cheer_box, glass_table):
    lines = [
        "// SPDX-License-Identifier: MIT",
        "// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors",
        "",
        "// Generated by tools/make_battle.py: the tables for title/data/battle.pkl's pictures. Do not edit by hand.",
        "// A clip's pictures are prefix0, prefix1, ... in the pack (EventPack::Load / LoadPictures). CHANGES are the frames (at the",
        "// clip's fps) where the drawing changes; SHOWS the picture each change shows (a drawing that comes back is the same picture).",
        "// The box is where the pictures' drawn part sits in the source canvas: place a picture as search.cpp places the toast's",
        "// (x / canvasW and y / canvasH of her plane). The clip's last drawing is held once it is over (or it loops).",
        "#pragma once",
        "",
        "namespace battle_data {",
        "",
        "struct Clip {",
        "    const char *prefix;      // the pack's prefix",
        "    int frames, fps;         // length in frames, frames a second",
        "    bool loop;",
        "    int canvasW, canvasH;    // the source canvas: 2560 x 1440 (mp4 clips), 1920 x 1080 (flipbooks)",
        "    int boxX, boxY, boxW, boxH;  // the drawn part in the canvas; every picture of the clip is cut to it",
        "    int pictures;            // pictures in the pack under the prefix",
        "    int changeCount;",
        "    const int *changes;      // frame of each change",
        "    const int *shows;        // the picture each change shows: 0 .. pictures - 1; -1 draws nothing",
        "    const char *sharedPrefix;  // if not null: shows < sharedCount are that prefix's pictures (loaded with it), the rest are ours",
        "    int sharedCount;",
        "    int textureW, textureH;  // the pictures' texture size",
        "};",
        "",
    ]
    clips = []
    for t in tables:
        p = t["prefix"].upper()
        lines.append(array(f"{p}_CHANGES", t["changes"], f"{t['prefix']}: {t['source']}, {t['frames']} frames at {t['fps']} a second"))
        lines.append(array(f"{p}_SHOWS", t["shows"], f"{t['prefix']}: the picture each change shows"))
        clips.append(f'    {{"{t["prefix"]}", {t["frames"]}, {t["fps"]}, {"true" if t["loop"] else "false"}, {t["canvas"][0]}, {t["canvas"][1]}, '
                     f'{t["box"][0]}, {t["box"][1]}, {t["box"][2]}, {t["box"][3]}, {t["pictures"]}, {len(t["changes"])}, {p}_CHANGES, {p}_SHOWS, '
                     f'{chr(34) + t["shared"][0] + chr(34) if t.get("shared", (None,))[0] else "nullptr"}, {t.get("shared", (None, 0))[1]}, {t["tex"][0]}, {t["tex"][1]}}},')
    lines += ["// Every clip above, in pack order.", f"constexpr Clip CLIPS[] = {{", *clips, "};", ""]
    lines += [
        "// Her planes (cm), centre (0, -200, 170) in the bar. The mp4 clips (2560 x 1440 canvas) fill the movie plane. The flipbooks'",
        "// sprites are authored at 3840 x 2160 (PaperSprite BakedSourceDimension, pivot at the centre, 1 pixel = 0.075 cm on",
        "// PaperFlipbook_Root) and the 1920 x 1080 textures stand for that, so their canvas is a 288 x 162 cm rectangle, 2.3% bigger",
        "// than the movie plane, on the same centre (the puke one is raised 5 cm).",
        "constexpr float MOVIE_PLANE_W = 281.6f, MOVIE_PLANE_H = 158.4f, FLIPBOOK_PLANE_W = 288.0f, FLIPBOOK_PLANE_H = 162.0f;",
        "constexpr float FEMME_CENTRE[3] = {0.0f, -200.0f, 170.0f};",
        "",
        "// event.pkl's fcheer0..6 are T_FAM_CHEERS_A_TYPEA (byte for byte the battle's Cheers clip), so the battle reuses them with",
        "// FAM_CHEER_CHANGES of title/src/game/search.cpp (frames 0 3 6 9 11 13 16 of 24, 1.0 s) and the same two player hands (pcheer0..6, pdrink0..11).",
        "// Her box in the 2560 x 1440 canvas.",
        f"constexpr int FCHEER_BOX[4] = {{{', '.join(str(v) for v in cheer_box)}}};  // x, y, w, h",
        "",
        "// Glass flipbooks (T_GLASS_A_TYPEA_START / LOOP / SELECT, TYPEB: 1200 x 1200 sprites, pivot at the centre, a 30 cm quad on",
        "// the glass actor). Every sprite is cut to this one box of the 1200 x 1200 canvas.",
        f"constexpr int GLASS_BOX[4] = {{{', '.join(str(v) for v in glass_table['box'])}}};  // x, y, w, h",
        "constexpr int GLASS_CANVAS = 1200;  // the canvas is a 30 cm square quad (scale 0.025), centred on the glass actor",
        "constexpr int GLASS_FPS = 24;",
        "// Pictures: gstart0..5 (START 0001 0003 0005 0008 0011 0014), gloop0..3 (LOOP 0001 0004 0007 0010), gsel0..8 (SELECT 0001..0009),",
        "// gtypeb0..7 (TYPEB 0001 0004 ... 0022). Sequences below give the picture of each frame: 0..5 gstart, 6..9 gloop0..3.",
        array("GLASS_START_FRAMES", [0, 0, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6, 6, 7, 7, 7, 8, 8, 8, 9, 9, 9],
              "PF_GLASS_A_TYPEA_START: 28 frames (1.167 s), then it goes on as the loop, no repeat; 6 + n is gloop n"),
        array("GLASS_LOOP_FRAMES", [0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3], "PF_GLASS_A_TYPEA_LOOP: 12 frames (0.5 s), loops; gloop n"),
        array("GLASS_SELECT_FRAMES", list(range(9)), "PF_GLASS_A_TYPEA_SELECT: 9 frames (0.375 s); gsel n"),
        "constexpr int GLASS_START_COUNT = 28, GLASS_LOOP_COUNT = 12, GLASS_SELECT_COUNT = 9;",
        "",
        "// DrinkResult digits (WB_MainGame_DrinkResult_Number, N2_<d>_Number_blackborder): pictures digminus, dig0 .. dig9, each the whole",
        "// source image squeezed to 64 x 64. The widget calls SetBrushFromTexture(texture, bMatchSize = False) (its bytecode), so EVERY digit is",
        "// stretched to the same 114.5 x 165 cell (UMG units); the widget is at scale 0.6, two digits side by side.",
        "constexpr float DIGIT_CELL_W = 114.5f, DIGIT_CELL_H = 165.0f, DIGIT_SCALE = 0.6f;",
        "",
        "}  // namespace battle_data",
        "",
    ]
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(lines))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--out", default=os.path.join(ROOT, "title", "data", "battle.pkl"))
    parser.add_argument("--header", default=os.path.join(ROOT, "title", "src", "game", "battle_data.hpp"))
    parser.add_argument("--jobs", type=int, default=8)
    arguments = parser.parse_args()

    entries, tables = [], []
    together = [[c] + [d for d in CLIPS if SHARES.get(d[0]) == c[0]] for c in CLIPS if c[0] not in SHARES]
    with ProcessPoolExecutor(arguments.jobs) as pool:
        made = {prefix: rest for job in pool.map(clip_job, [arguments.ffmpeg] * len(together), together) for prefix, *rest in job}
    for prefix, _, _ in CLIPS:
        entries += made[prefix][0]
        tables += made[prefix][1]
    for prefix, texture, runs, fps, loops in FLIPBOOKS:
        flipbook(prefix, texture, runs, fps, loops, entries, tables)
    cheer_box = toast_box(arguments.ffmpeg, "T_FAM_CHEERS_A_TYPEA.mp4", TOAST_CHEER_CHANGES)
    print(f"make_battle: the toast's box (fcheer {cheer_box})")
    for prefix, flipbook_name in CUTINS:
        # The pairs' sprites are two panels side by side, 1209 x 720 of the canvas: twice as wide a picture as the single ones' (512 x 256 against 256 x 256).
        cutin(prefix, flipbook_name, entries, tables, (512, 256) if prefix.startswith("cx") else (256, 256))
    glass_table = []
    glass(entries, glass_table)

    for prefix, name in BOTTLES:
        image = find(name)
        entries.append(picture(prefix, (0, 0, image.size[0], image.size[1]), resize(image, (256, 256)), 5, mipmaps=True))
    print(f"make_battle: {len(BOTTLES)} bottle icons, 256 x 256 DXT5 with mipmaps")

    hud(entries)
    circle(entries)
    number_glow(entries)

    # CS_EVENT_110_00's items (BP_EVE110_Key_Gold, _Silver), and BP_EVE_GoddessFragment.
    for name, path in (("kgold", ("agent_story", "tex", "T_KEY_I_01_GoldKey.png")), ("ksilver", ("ui_tex", "key", "T_KEY_I_00_SilverKey.png")),
                       ("kfragment", ("agent_story", "tex", "T_KEY_I_02_GoddessKey.png"))):
        key = Image.open(os.path.join(ROOT, "assets", *path)).convert("RGBA")
        entries.append(picture(name, (0, 0, key.size[0], key.size[1]), resize(key, (256, 512)), 5, mipmaps=True))

    # The player's hand while he chooses a glass: T2DArray_Player_WaitCheer, one 1920 x 1080 slice (the Cheer and Drink
    # arrays are the toast's: pcheer0..6, pdrink0..11 of event.pkl, with PLAYER_CHEER_SLICES / PLAYER_DRINK_SLICES).
    wait = key_green(Image.open(os.path.join(BATTLE, "hands", "T2DArray_Player_WaitCheer_00.png")))
    left, top, right, bottom = drawn(wait)
    cut = wait.crop((left, top, right, bottom)).resize((256, 256), Image.LANCZOS)
    entries.append(picture("pwait0", (left, top, right - left, bottom - top), cut, 2))
    print(f"make_battle: player WaitCheer: one slice, cut to ({left}, {top}) - ({right}, {bottom})")

    size = write_pack(entries, arguments.out)
    glass_table = glass_table[0]
    write_header(arguments.header, tables, cheer_box, glass_table)

    per = {}
    for name, _, _, tex, _, data in entries:
        key = name.rstrip("0123456789")
        per.setdefault(key, [0, 0, tex])
        per[key][0] += 1
        per[key][1] += len(data)
    for key, (count, nbytes, tex) in per.items():
        print(f"  {key:22s} {count:3d} pictures {tex[0]}x{tex[1]:<4d} {nbytes / 1024:8.0f} KB")
    print(f"make_battle: {arguments.out}: {len(entries)} pictures, {size / 1024:.0f} KB; {arguments.header}")


if __name__ == "__main__":
    main()
