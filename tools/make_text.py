# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Writes the game's English text, one JSON file of key: text for each of its tables (DA_LocalizeTextData_System and so on), for
make_ui.py and the others that take --text. The text comes from your own copy of the game.

    python tools/make_text.py --game GAME_DIR --oodle OODLE_DLL [--out assets/text]
"""
import argparse
import json
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ue_iostore  # noqa: E402
import ue_pak  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
UTOC = os.path.join("PUKEY_GODDESS_SHOT_TRICK", "Content", "Paks", "PUKEY_GODDESS_SHOT_TRICK-Windows.utoc")
TABLE = re.compile(r"/DA_LocalizeTextData_(\w+)\.uasset$")
LANGUAGES = ["ja", "en", "zh-hans", "zh-hant", "ko", "fr", "de", "pl", "ru", "pt-br", "es", "es-419", "it", "tr", "th"]
KEY = re.compile(rb"[A-Za-z0-9_.-]+\0")


def string(data, at):
    """An FString: its length with the closing zero, negative when it is UTF-16."""
    length, = struct.unpack_from("<i", data, at)
    at += 4
    end = at + (length if length >= 0 else -2 * length)
    if end > len(data):
        raise ValueError
    return (data[at:end - 1].decode("utf-8") if length > 0 else data[at:end - 2].decode("utf-16-le") if length else ""), end


def table(data):
    """The rows follow the list of languages: the key, the number of languages, the text in each."""
    last = b"".join(struct.pack("<i", len(name)) + name for name in (b"tr\0", b"th\0"))
    at = data.index(last) + len(last)
    rows = {}
    while at < len(data) - 8:
        length, = struct.unpack_from("<i", data, at)
        if 2 <= length < 128 and KEY.fullmatch(data, at + 4, at + 4 + length):
            try:
                key, next_ = string(data, at)
                count, = struct.unpack_from("<i", data, next_)
                next_ += 4
                if count == len(LANGUAGES):
                    texts = []
                    for _ in LANGUAGES:
                        text, next_ = string(data, next_)
                        texts.append(text)
                    rows[key] = texts[LANGUAGES.index("en")]
                    at = next_
                    continue
            except (ValueError, struct.error):
                pass
        at += 1
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", required=True)
    parser.add_argument("--oodle", required=True)
    parser.add_argument("--out", default=os.path.join(ROOT, "assets", "text"))
    arguments = parser.parse_args()
    store = ue_iostore.IoStore(os.path.join(arguments.game, UTOC))
    decompress = ue_pak.oodle_decompressor(arguments.oodle)
    os.makedirs(arguments.out, exist_ok=True)
    tables = 0
    for entry in sorted(store.entries):
        found = TABLE.search(entry)
        if found:
            rows = table(store.read(entry, decompress))
            with open(os.path.join(arguments.out, found[1] + ".json"), "w", encoding="utf-8", newline="\n") as f:
                json.dump(rows, f, ensure_ascii=False, indent=2)
            tables += 1
            print(f"make_text: {found[1]}: {len(rows)} lines")
    if not tables:
        sys.exit("make_text: no text tables in this game folder")


if __name__ == "__main__":
    main()
