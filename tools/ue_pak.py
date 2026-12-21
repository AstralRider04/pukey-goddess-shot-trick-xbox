# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Lists and extracts files from the game's legacy .pak (Unreal pak version 12, unencrypted index, Oodle blocks).

    python tools/ue_pak.py list PAK [FILTER...]
    python tools/ue_pak.py extract PAK OUT_DIR --oodle oo2core_9_win64.dll FILTER [FILTER...]

FILTER keeps the files whose path contains it. Oodle decompression needs a Windows oo2core_*_win64.dll from any title
that ships one (the game keeps its own inside the executable); stored (uncompressed) files need none.
"""

import argparse
import ctypes
import os
import struct
import sys

PAK_MAGIC = 0x5A6F12E1
FOOTER_SEARCH_BYTES = 512


def read_fstring(buffer, position):
    """An Unreal FString at position: its text and the position after it."""
    length = struct.unpack_from("<i", buffer, position)[0]
    position += 4
    if length < 0:
        text = buffer[position:position - 2 * length].decode("utf-16-le")
        position += -2 * length
    else:
        text = buffer[position:position + length].decode("latin-1")
        position += length
    return text.rstrip("\x00"), position


class Pak:
    """A pak's index: every file's path and where its encoded entry is, and the compression methods by number."""

    def __init__(self, path):
        self.file = open(path, "rb")
        self.file.seek(0, os.SEEK_END)
        size = self.file.tell()
        self.file.seek(size - FOOTER_SEARCH_BYTES)
        tail = self.file.read()
        magic_at = tail.rfind(struct.pack("<I", PAK_MAGIC))
        if magic_at < 0:
            raise ValueError("not an Unreal pak (no footer magic)")
        version, index_offset, index_size = struct.unpack_from("<iqq", tail, magic_at + 4)
        if version != 12:
            raise ValueError(f"pak version {version}; only 12 is read")
        methods_at = magic_at + 4 + 4 + 8 + 8 + 20
        self.methods = [tail[methods_at + 32 * i:methods_at + 32 * (i + 1)].rstrip(b"\x00").decode() for i in range(5)]
        self.file.seek(index_offset)
        self._read_index(self.file.read(index_size))

    def _read_index(self, index):
        position = 0
        _mount, position = read_fstring(index, position)
        position += 12  # file count, path hash seed
        has_path_hash_index = struct.unpack_from("<i", index, position)[0]
        position += 4
        if has_path_hash_index:
            position += 8 + 8 + 20  # its offset, size and SHA-1
        position += 4  # has the full directory index (always, in a pak this reads)
        directory_offset, directory_size = struct.unpack_from("<QQ", index, position)
        position += 16 + 20
        encoded_size = struct.unpack_from("<i", index, position)[0]
        position += 4
        self.encoded = index[position:position + encoded_size]
        self.file.seek(directory_offset)
        directory = self.file.read(directory_size)
        self.entries = {}
        position = 0
        directory_count = struct.unpack_from("<i", directory, position)[0]
        position += 4
        for _ in range(directory_count):
            folder, position = read_fstring(directory, position)
            file_count = struct.unpack_from("<i", directory, position)[0]
            position += 4
            for _ in range(file_count):
                name, position = read_fstring(directory, position)
                self.entries[folder + name] = struct.unpack_from("<i", directory, position)[0]
                position += 4

    def read(self, name, decompress):
        """The file's bytes; decompress(data, size) undoes one compressed block."""
        position = self.entries[name]
        flags = struct.unpack_from("<I", self.encoded, position)[0]
        position += 4
        if flags & 0x3F == 0x3F:
            position += 4
        offset = struct.unpack_from("<I" if flags >> 31 & 1 else "<Q", self.encoded, position)[0]
        self.file.seek(offset)
        header = self.file.read(64 * 1024)
        _offset, _compressed, uncompressed, method = struct.unpack_from("<QQQI", header, 0)
        position = 48
        blocks = []
        if method:
            block_count = struct.unpack_from("<I", header, position)[0]
            position += 4
            blocks = [struct.unpack_from("<QQ", header, position + 16 * i) for i in range(block_count)]
            position += 16 * block_count
        position += 1  # encrypted
        block_size = struct.unpack_from("<I", header, position)[0]
        position += 4
        if not method:
            self.file.seek(offset + position)
            return self.file.read(uncompressed)
        if decompress is None:
            raise ValueError(f"{name} is compressed: give --oodle")
        if self.methods[method - 1] != "Oodle":
            raise ValueError(f"{name}: compression {self.methods[method - 1]} is not read")
        data = bytearray()
        for start, end in blocks:
            self.file.seek(offset + start)
            data += decompress(self.file.read(end - start), min(block_size, uncompressed - len(data)))
        return bytes(data)


def oodle_decompressor(dll_path):
    """A decompress(data, size) through the Oodle DLL at dll_path."""
    oodle = ctypes.CDLL(dll_path)
    function = oodle.OodleLZ_Decompress
    function.restype = ctypes.c_ssize_t
    function.argtypes = [ctypes.c_char_p, ctypes.c_ssize_t, ctypes.c_char_p, ctypes.c_ssize_t] + [ctypes.c_int] * 3 + \
        [ctypes.c_void_p, ctypes.c_ssize_t, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_ssize_t, ctypes.c_int]

    def decompress(data, size):
        out = ctypes.create_string_buffer(size)
        got = function(data, len(data), out, size, 1, 0, 0, None, 0, None, None, None, 0, 3)
        if got != size:
            raise ValueError(f"Oodle returned {got} of {size} bytes")
        return out.raw

    return decompress


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["list", "extract"])
    parser.add_argument("pak")
    parser.add_argument("rest", nargs="*", help="list: filters; extract: OUT_DIR then filters")
    parser.add_argument("--oodle", help="path of an oo2core_*_win64.dll")
    # Intermixed: the filters may follow --oodle. Paths may hold characters the console's code page lacks.
    arguments = parser.parse_intermixed_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    pak = Pak(arguments.pak)
    if arguments.command == "list":
        for name in sorted(pak.entries):
            if not arguments.rest or any(f in name for f in arguments.rest):
                print(name)
        return 0
    if len(arguments.rest) < 2:
        parser.error("extract needs OUT_DIR and at least one filter")
    out_dir, filters = arguments.rest[0], arguments.rest[1:]
    decompress = oodle_decompressor(arguments.oodle) if arguments.oodle else None
    os.makedirs(out_dir, exist_ok=True)
    for name in sorted(pak.entries):
        if not any(f in name for f in filters):
            continue
        data = pak.read(name, decompress)
        target = os.path.join(out_dir, os.path.basename(name))
        with open(target, "wb") as out:
            out.write(data)
        print(f"{name} -> {target} ({len(data)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
