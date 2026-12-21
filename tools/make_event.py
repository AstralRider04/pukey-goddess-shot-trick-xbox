# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes title/data/event.pkl, the pictures of the first event (CS_EVENT_000_00 and _01) from your own copy of the game:
its comic panels, the comic movie (EV010_090, 1.08 s of Femme laughing) as a flipbook, the arm she waves from behind
the pillar (BP_Event000_FamWave's sheet), the shadow strip under the lines, and the frame round the screen. Each is a
DXT1 or DXT5 texture, read on its own when the event needs it (the bar has little memory to spare).

    python tools/make_event.py --ffmpeg ffmpeg.exe --movie T_EVENT_010_090.mp4

The panels (1920 x 1080, the panel drawn on black) keep only their drawn part: its place in the 1920 x 1080 picture goes
with it, so it is drawn where the game draws it. Not committed: they are the game's.

Format "EVP1" v1: u32 count, then per picture: name (32 bytes), u16 x, y, w, h (the drawn part's place in its
1920 x 1080 picture, or the sheet's size), u16 columns, rows (a sheet's cells; 1, 1 for one picture), u16 texture
width, height, u16 format (1 DXT1, 2 DXT1 with 1-bit alpha, 5 DXT5), u16 kept 0, u32 offset of its data in the file, u32 bytes; then the data: u32 level count, each level's u32 size and
blocks (as ui.pkl's).
"""
import argparse
import glob
import math
import os
import struct
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_ui import HD, ROOT, cut_blocks, dds_blocks, dxt5_levels, find_texture, key_green  # noqa: E402

PANELS = ["T_EVENT_000_020", "T_EVENT_000_040", "T_EVENT_000_050", "T_EVENT_000_080", "T_EVENT_000_100", "T_EVENT_000_120"]
# CS_EVENT_020_00: its comic panels and T_ENDING_000 (1708 x 960), kept under their
# full texture names (the last three digits alone would clash with the first event's). T_EVENT_020_001..003 are 1280 x 720
# blood splashes with alpha (DXT5); a picture not 1920 wide has its drawn box scaled to the 1920 x 1080 picture it fills.
PANELS_020 = ["T_EVENT_020_001", "T_EVENT_020_002", "T_EVENT_020_003", "T_EVENT_020_010", "T_EVENT_020_020", "T_EVENT_020_025",
              "T_ENDING_000"]
# The frames (of 24 a second) where Femme's toast clips change drawing; title/src/game/search.cpp plays them at the same times.
FAM_CHEER_CHANGES = [0, 3, 6, 9, 11, 13, 16]
VOMIT_FRAMES = [2, 3, 5, 8, 28, 32, 36, 41, 46, 50]  # the drawings of T_PLAYER_BLOODVOMIT_A (the frame each first shows)
FAM_DRINK_CHANGES = [0, 2, 5, 8, 12, 15, 18, 21, 24]
MOVIE_EVERY = 2          # every second picture of the 24 a second movie: 12 a second
WAVE_GRID = (7, 4)       # T_EVENT_000_060_Wave: 28 drawings of the arm, 7 across and 4 down
MAX_SIDE = 512
FLAME_TOP, FLAME_FOOT = np.array([1.26, 0.6, 0.95]), np.array([1.4, 1.7, 1.8])  # the candle flames' gains


def power_of_two(n):
    return 1 << max(2, int(np.ceil(np.log2(max(n, 1)))))


def drawn_box(image, threshold=6):
    """Where a 1920 x 1080 panel picture is not black (or transparent)."""
    a = np.asarray(image.convert("RGBA")).astype(np.int32)
    lit = (a[..., :3].max(axis=2) > threshold) & (a[..., 3] > 8)
    rows, cols = np.where(lit.any(axis=1))[0], np.where(lit.any(axis=0))[0]
    if len(rows) == 0:
        return 0, 0, image.size[0], image.size[1]
    return int(cols[0]), int(rows[0]), int(cols[-1] + 1 - cols[0]), int(rows[-1] + 1 - rows[0])


def texture_for(image, scale=640 / 1440 * 780 / 1080):
    """The texture a drawn part needs on a 640 x 480 screen (the game draws a panel at 780 / 1080 of its size, a UMG
    unit 640 / 1440 of a pixel): its sides rounded up to powers of two, at most MAX_SIDE."""
    w, h = image.size
    tw = min(MAX_SIDE, power_of_two(w * scale))
    th = min(MAX_SIDE, power_of_two(h * scale))
    # Never narrower than tall: the title hung uploading a 128 x 256 DXT1 picture on xemu (a wider one is drawn the same).
    tw = max(tw, th)
    return image.resize((tw, th), Image.LANCZOS)


def entry(name, box, grid, image, opaque=True, mipmaps=False):
    """One picture: DXT1 when opaque (the panels and the movie: half the memory), else DXT5; mipmaps only for what is
    drawn small (the arm, in 3D)."""
    if mipmaps:
        levels = dxt5_levels(image.convert("RGBA"))
    else:
        levels = [dds_blocks(image.convert("RGB" if opaque else "RGBA"), "DXT1" if opaque else "DXT5")]
    data = struct.pack("<I", len(levels)) + b"".join(struct.pack("<I", len(level)) + level for level in levels)
    return name, box, grid, image.size, 1 if opaque and not mipmaps else 5, data


def without_green(picture):
    """A slice of the hand choice, see-through where it is green."""
    pixels = np.array(picture.convert("RGBA")).astype(np.float32)
    red, green, blue = pixels[..., 0], pixels[..., 1], pixels[..., 2]
    most = np.maximum(red, blue)
    pixels[..., 3] = (1 - np.clip((green - most - 30) / 170, 0, 1)) * 255
    pixels[..., 1] = np.minimum(green, most)
    return Image.fromarray(pixels.astype(np.uint8), "RGBA")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--movie", required=True, help="T_EVENT_010_090.mp4 from the game's pak")
    parser.add_argument("--out", default=os.path.join(ROOT, "title", "data", "event.pkl"))
    arguments = parser.parse_args()

    entries = []
    for name in PANELS:
        picture = find_texture(name)
        x, y, w, h = drawn_box(picture)
        entries.append(entry(name[-3:], (x, y, w, h), (1, 1), texture_for(picture.crop((x, y, x + w, y + h)))))
        print(f"make_event: {name}: drawn part {w} x {h} at ({x}, {y}) -> {entries[-1][3]}")

    for name in PANELS_020:
        picture = find_texture(name)
        x, y, w, h = drawn_box(picture)
        opaque = picture.getchannel("A").getextrema()[0] >= 250
        part = picture.crop((x, y, x + w, y + h))
        k = 1920 / picture.size[0]
        if k != 1:
            x, y, w, h = round(x * k), round(y * k), round(w * k), round(h * k)
            part = part.resize((w, h), Image.LANCZOS)
        entries.append(entry(name, (x, y, w, h), (1, 1), texture_for(part), opaque=opaque))
        print(f"make_event: {name}: {picture.size[0]} x {picture.size[1]}, drawn part {w} x {h} at ({x}, {y}) in 1920 x 1080 -> "
              f"{entries[-1][3]} {'DXT1' if opaque else 'DXT5'}")

    # The comic movie: shown where its last picture (T_EVENT_000_095, the same 1320 x 600 drawing) is.
    still = find_texture("T_EVENT_000_095")
    box = drawn_box(still)
    with tempfile.TemporaryDirectory() as work:
        subprocess.run([arguments.ffmpeg, "-hide_banner", "-loglevel", "error", "-i", arguments.movie, "-vf", HD,
                        os.path.join(work, "f%03d.png")], check=True)
        frames = sorted(glob.glob(os.path.join(work, "f*.png")))
        picked = frames[::MOVIE_EVERY]
        if picked[-1] != frames[-1]:
            picked.append(frames[-1])
        for i, path in enumerate(picked):
            frame = Image.open(path).convert("RGB")
            entries.append(entry(f"movie{i:02d}", box, (1, 1), texture_for(frame.resize((box[2], box[3]), Image.LANCZOS))))
    print(f"make_event: comic movie {len(picked)} pictures at {box}")

    # The waving arm: the sheet has its own alpha (M_Event000_FamWave is masked on it); each cell shrunk so the 7 x 4
    # sheet fits 1024 x 512.
    sheet = find_texture("T_EVENT_000_060_Wave")
    cols, rows = WAVE_GRID
    keyed = sheet.convert("RGBA").resize((1024, 512), Image.LANCZOS)
    entries.append(entry("wave", (0, 0, sheet.size[0], sheet.size[1]), (cols, rows), keyed, opaque=False, mipmaps=True))

    shadow = find_texture("Bacchus_GUI_03_FamLINE_fam_serif_shadow")
    entries.append(entry("shadow", (0, 0, shadow.size[0], shadow.size[1]), (1, 1), shadow.resize((512, 64), Image.LANCZOS), opaque=False))

    # WB_Common_Frame's picture, the 4:3 cut make_ui makes for the title (plain moulding taken out of both sides).
    frame = np.asarray(find_texture("T_MainGame_RunSkillFrame").resize((1920, 1080), Image.LANCZOS))
    frame = np.concatenate([frame[:, :400], frame[:, 640:1280], frame[:, 1520:]], axis=1)
    entries.append(entry("frame", (0, 0, 1440, 1080), (1, 1), Image.fromarray(frame, "RGBA").resize((1024, 512), Image.LANCZOS),
                         opaque=False))

    # The notes (WB_TipsList, the book pile's): its board (DialogueBox_sub, stretched over the screen) and WB_Common_Frame's
    # heading plate (FRAME_HEADING_NORMAL, 883 x 226 units).
    board = find_texture("DialogueBox_sub")
    entries.append(entry("notesbg", (0, 0, 1440, 1080), (1, 1), board.resize((512, 256), Image.LANCZOS), opaque=False))
    head = find_texture("FRAME_HEADING_NORMAL")
    entries.append(entry("noteshead", (0, 0, 883, 226), (1, 1), head.resize((512, 128), Image.LANCZOS), opaque=False))

    # The hand choice (WB_Choise, the comic's @WaitChoice): the player's hands, each animation's pictures (the
    # T2DArray_Choise_* slices, their green taken out) cut to what any of its pictures covers, as DXT1 with its 1-bit
    # alpha; and the labels' brush strips, normal and focused.
    choice = os.path.join(ROOT, "assets", "ui_tex", "choice")
    for array, prefix in (("Wait", "wait"), ("Yes", "yes"), ("No", "no")):
        paths = sorted(glob.glob(os.path.join(choice, f"T2DArray_Choise_{array}_*.png")))
        pictures = [without_green(Image.open(path)) for path in paths]
        boxes = [picture.getchannel("A").point(lambda a: 255 if a > 8 else 0).getbbox() for picture in pictures]
        left, top = min(b[0] for b in boxes), min(b[1] for b in boxes)
        right, bottom = max(b[2] for b in boxes), max(b[3] for b in boxes)
        for i, picture in enumerate(pictures):
            cut = picture.crop((left, top, right, bottom)).resize((256, 512), Image.LANCZOS)
            data = cut_blocks(cut)
            entries.append((f"{prefix}{i}", (left, top, right - left, bottom - top), (1, 1), cut.size, 2,
                            struct.pack("<II", 1, len(data)) + data))
        print(f"make_event: hands {array}: {len(pictures)} pictures, cut to ({left}, {top}) - ({right}, {bottom})")
    strips = {
        "obiL": "Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_normal_obi_1W_Dup_1.png",
        "obiR": "Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_normal_obi_1W_Dup_0.png",
        "obiLf": "Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_Hand_focus_obi_1W_Dup_1.png",
        "obiRf": "Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_Hand_focus_obi_1W_Dup_0.png",
    }
    for name, file in strips.items():
        strip = Image.open(os.path.join(choice, file)).convert("RGBA")
        entries.append(entry(name, (0, 0, strip.size[0], strip.size[1]), (1, 1), strip.resize((256, 64), Image.LANCZOS), opaque=False))

    # The growth screen (WB_GameOver): the gauge's bar and fill, the glass at its left (T_GLASS_A_TYPEA_LOOP_0001_Sprite, 200
    # square), a risen value's arrow (its line is soulline).
    for name, file, size in (("expbase", "EXPbar_Negative", (512, 32)), ("expfill", "EXPbar_Positive", (512, 32)),
                             ("exparrow", "Triangle_arrow", (16, 16)), ("expglass", "T_GLASS_A_TYPEA_LOOP_0001", (128, 128))):
        picture = find_texture(file)
        entries.append(entry(name, (0, 0, picture.size[0], picture.size[1]), (1, 1), picture.resize(size, Image.LANCZOS), opaque=False))

    # A soul in the bar (CS_Search_InteractSoul): PF_GHOST_A's eight drawings (1116 square, each held 3 of 24 frames),
    # WB_CommonDialogue_ForSearch's box, strip and line, and WB_Choise's two-line strips and coin for Swallow's cost.
    for i, number in enumerate(("0001", "0004", "0007", "0010", "0013", "0016", "0019", "0022")):
        ghost = find_texture("T_GHOST_A_" + number)
        entries.append(entry(f"ghost{i}", (0, 0, ghost.size[0], ghost.size[1]), (1, 1), ghost.resize((256, 256), Image.LANCZOS), opaque=False))
    # A special soul's drawings (PF_GHOST_A_00_SilverKey: the same eight, T_GHOST_A_00_SilverKey_NNNN; the Exporter's
    # --texture of /Game/Bacchus/Art/Character/Ghost/Texture/T_GHOST_A_00_SilverKey/ puts them in assets/ui_tex/ghost), and the
    # its item's picture (T_KEY_I_00_SilverKey, 900 x 1600: on its stand, on the palm and in WB_ItemGet; mipmapped, it is
    # drawn small in 3D).
    for i, number in enumerate(("0001", "0004", "0007", "0010", "0013", "0016", "0019", "0022")):
        ghost = find_texture("T_GHOST_A_00_SilverKey_" + number)
        entries.append(entry(f"sghost{i}", (0, 0, ghost.size[0], ghost.size[1]), (1, 1), ghost.resize((256, 256), Image.LANCZOS), opaque=False))
    key = find_texture("T_KEY_I_00_SilverKey")
    entries.append(entry("keyimg", (0, 0, key.size[0], key.size[1]), (1, 1), key.resize((256, 512), Image.LANCZOS), opaque=False, mipmaps=True))
    for name, file, size in (("soulbox", "daialgue_0316", (512, 128)), ("soulobi", "T_MainGame_BeforeStart_V2_Obi", (512, 32)),
                             ("soulline", "line_0316", (512, 4)), ("handcoin", "Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_money_coin", (64, 64)),
                             ("obiR2", "Bacchus_GUI_06_HandUI_OK-Cancel-01_normal_Hand_normal_obi_2W_Dup_1", (512, 256)),
                             ("obiR2f", "Bacchus_GUI_06_HandUI_OK-Cancel-02_Focus_Hand_focus_obi_2W_Dup_1", (512, 256))):
        image = find_texture(file)
        entries.append(entry(name, (0, 0, image.size[0], image.size[1]), (1, 1), image.resize(size, Image.LANCZOS), opaque=False))

    # The rabbit (BP_InteractObject_Rabbit's S_Rabbit_Temp, drawn small in 3D: mipmapped), its puff of smoke
    # (PF_RabbitSmoke_Temp's six drawings) and the search's coin panel (WB_Coin's Money_obi).
    rabbit = find_texture("GUI_Item_340pxSQ_StuffedAnimal")
    entries.append(entry("rabbit", (0, 0, rabbit.size[0], rabbit.size[1]), (1, 1), rabbit.resize((128, 128), Image.LANCZOS), opaque=False,
                         mipmaps=True))
    for i in range(6):
        smoke = find_texture(f"T_RabbitSmoke_Temp_{i + 1:02d}")
        entries.append(entry(f"smoke{i}", (0, 0, smoke.size[0], smoke.size[1]), (1, 1), smoke.resize((128, 128), Image.LANCZOS), opaque=False,
                             mipmaps=True))
    # The candle flames (PF_FIRE_A_TYPEA_LOOP's twelve drawings, 700 square), cut to what any of them covers, side by side
    # in 32 x 128 cells with a 2 pixel edge. The game's exposure shows them brighter than the texture, most at the foot:
    # the gains are from assets/captures/cap_test0.png.
    strip = Image.new("RGBA", (512, 128))
    for i in range(12):
        flame = find_texture(f"T_FIRE_A_TYPEA_LOOP_{2 * i + 1:04d}").crop((318, 373, 383, 675)).resize((28, 124), Image.LANCZOS)
        pixels = np.asarray(flame).astype(np.float64)
        down = np.linspace(0, 1, 124)[:, None, None]
        pixels[..., :3] = np.clip(pixels[..., :3] * (FLAME_TOP + (FLAME_FOOT - FLAME_TOP) * down), 0, 255)
        strip.paste(Image.fromarray(np.round(pixels).astype(np.uint8), "RGBA"), (i * 32 + 2, 2))
    entries.append(entry("flames", (0, 0, 512, 128), (16, 1), strip, opaque=False, mipmaps=True))
    # The lives' candles: PF_FIRE_A_TYPEB_LOOP1's twelve drawings the same way (they cover the same box), and PF_FIRE_A_TYPEB_OUT's
    # twelve, which fly apart, cut to what they cover and laid 4 across in cells of 128 x 84.
    strip, dying = Image.new("RGBA", (512, 128)), Image.new("RGBA", (512, 256))
    for i in range(12):
        flame = find_texture(f"T_FIRE_A_TYPEB_LOOP_{2 * i + 1:04d}").crop((318, 373, 383, 675)).resize((28, 124), Image.LANCZOS)
        strip.paste(flame, (i * 32 + 2, 2))
        out = find_texture(f"T_FIRE_A_TYPEB_OUT_{(1, 3, 6, 9, 12, 15, 18, 20, 22, 23, 24, 26)[i]:04d}").crop((12, 330, 667, 678))
        dying.paste(out.resize((128, 84), Image.LANCZOS), (i % 4 * 128, i // 4 * 84))
    entries.append(entry("candles", (0, 0, 512, 128), (16, 1), strip, opaque=False, mipmaps=True))
    entries.append(entry("candleout", (0, 0, 512, 256), (1, 1), dying, opaque=False))
    obi = find_texture("Bacchus_GUI_08_Money_Money_obi")
    entries.append(entry("moneyobi", (0, 0, obi.size[0], obi.size[1]), (1, 1), obi.resize((512, 128), Image.LANCZOS), opaque=False))

    # The toast (CS_EVENT_000_01): the player's hand raising the glass and drinking (T2DArray_Player_Cheer and _Drink,
    # 1920 x 1080 slices keyed from their green by BaseM_T2DArrayAnimation), each cut to what any of its slices covers;
    # and Femme's cheers and drink (T_FAM_CHEERS_A_TYPEA, T_FAM_DRINK_A_TYPEA_01: 2560 x 1440 green screen at 24 a
    # second), each distinct drawing once, cut to what any of them covers. All DXT1 with its 1-bit alpha.
    toast = os.path.join(ROOT, "assets", "ui_tex", "toast")
    for array, prefix, size in (("Cheer", "pcheer", (256, 512)), ("Drink", "pdrink", (512, 256))):
        paths = sorted(glob.glob(os.path.join(toast, f"T2DArray_Player_{array}_*.png")))
        pictures = [key_green(Image.open(path)) for path in paths]
        boxes = [b for b in (picture.getchannel("A").point(lambda a: 255 if a > 128 else 0).getbbox() for picture in pictures) if b]
        left, top = min(b[0] for b in boxes), min(b[1] for b in boxes)
        right, bottom = max(b[2] for b in boxes), max(b[3] for b in boxes)
        for i, picture in enumerate(pictures):
            cut = picture.crop((left, top, right, bottom)).resize(size, Image.LANCZOS)
            data = cut_blocks(cut)
            entries.append((f"{prefix}{i}", (left, top, right - left, bottom - top), (1, 1), cut.size, 2,
                            struct.pack("<II", 1, len(data)) + data))
        print(f"make_event: player {array}: {len(pictures)} slices, cut to ({left}, {top}) - ({right}, {bottom})")
    for movie, prefix, changes in (("T_FAM_CHEERS_A_TYPEA.mp4", "fcheer", FAM_CHEER_CHANGES),
                                   ("T_FAM_DRINK_A_TYPEA_01.mp4", "fdrink", FAM_DRINK_CHANGES)):
        with tempfile.TemporaryDirectory() as work:
            subprocess.run([arguments.ffmpeg, "-hide_banner", "-loglevel", "error", "-i", os.path.join(toast, movie), "-vf", HD,
                            os.path.join(work, "f%03d.png")], check=True)
            frames = sorted(glob.glob(os.path.join(work, "f*.png")))
            pictures = [key_green(Image.open(frames[i])) for i in changes]
        boxes = [picture.getchannel("A").point(lambda a: 255 if a > 128 else 0).getbbox() for picture in pictures]
        left, top = min(b[0] for b in boxes), min(b[1] for b in boxes)
        right, bottom = max(b[2] for b in boxes), max(b[3] for b in boxes)
        for i, picture in enumerate(pictures):
            cut = picture.crop((left, top, right, bottom)).resize((512, 512), Image.LANCZOS)
            data = cut_blocks(cut)
            entries.append((f"{prefix}{i}", (left, top, right - left, bottom - top), (1, 1), cut.size, 2,
                            struct.pack("<II", 1, len(data)) + data))
        print(f"make_event: Femme {movie}: {len(pictures)} drawings, cut to ({left}, {top}) - ({right}, {bottom})")

    # The clip of CS_Search_GetKey_Silver (@PlayFullscreenMovie T_PLAYER_BLOODVOMIT_A ChromaKey, 2560 x 1440 green screen
    # at 24 a second, 69 frames; exported with the Exporter's --raw into assets/ui_tex/toast like the Femme clips). The clip
    # is a held animation: its distinct drawings (frames 2, 3, 5, 8, then 28, 32, 36, 41, 46, 50; frames 0 and 1 are empty
    # green, 14 to 27 all black) are keyed and cut each to its own box, at about 0.3 of the clip's size (at most 1024 x 512).
    # All its width is kept: a wide screen shows the whole 16:9 movie, 4:3 its middle (x 320 to 2240).
    vomit = os.path.join(toast, "T_PLAYER_BLOODVOMIT_A.mp4")
    with tempfile.TemporaryDirectory() as work:
        subprocess.run([arguments.ffmpeg, "-hide_banner", "-loglevel", "error", "-i", vomit, "-vf", HD, os.path.join(work, "f%03d.png")], check=True)
        frames = sorted(glob.glob(os.path.join(work, "f*.png")))
        total = 0
        for i, frame in enumerate(VOMIT_FRAMES):
            picture = key_green(Image.open(frames[frame]))
            box = picture.getchannel("A").point(lambda a: 255 if a > 128 else 0).getbbox()
            width, height = box[2] - box[0], box[3] - box[1]
            size = tuple(min(most, 1 << max(2, math.ceil(math.log2(max(1, extent * 0.3))))) for extent, most in ((width, 1024), (height, 512)))
            cut = picture.crop(box).resize(size, Image.LANCZOS)
            data = cut_blocks(cut)
            entries.append((f"vomit{i}", (box[0], box[1], width, height), (1, 1), cut.size, 2, struct.pack("<II", 1, len(data)) + data))
            total += len(data)
            print(f"make_event: vomit frame {frame}: ({box[0]}, {box[1]}) {width} x {height} -> {cut.size[0]} x {cut.size[1]} ({len(data) // 1024} KB)")
        print(f"make_event: the vomit's {len(VOMIT_FRAMES)} drawings: {total // 1024} KB of textures")

    header_bytes = 4 + 4 + 4 + len(entries) * (32 + 2 * 10 + 8)
    out, blobs, offset = b"EVP1" + struct.pack("<II", 1, len(entries)), b"", header_bytes
    for name, (x, y, w, h), (cols, rows), (tw, th), fmt, data in entries:
        out += struct.pack("<32sHHHHHHHHHHII", name.encode(), x, y, w, h, cols, rows, tw, th, fmt, 0, offset, len(data))
        blobs += data
        offset += len(data)
    out += blobs
    os.makedirs(os.path.dirname(arguments.out), exist_ok=True)
    with open(arguments.out, "wb") as f:
        f.write(out)
    print(f"make_event: {arguments.out}: {len(entries)} pictures, {len(out) / 1024:.0f} KB")


if __name__ == "__main__":
    main()
