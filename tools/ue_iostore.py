# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Lists and extracts files from the game's IoStore container (.utoc with its .ucas: TOC version 8, unencrypted,
Oodle blocks), where UE5 keeps the cooked assets the legacy .pak does not hold: the voices among them.

    python tools/ue_iostore.py list UTOC [FILTER...]
    python tools/ue_iostore.py extract UTOC OUT_DIR --oodle oo2core_9_win64.dll FILTER [FILTER...]

FILTER keeps the files whose path contains it. Oodle: as tools/ue_pak.py.
"""

import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ue_pak import oodle_decompressor, read_fstring  # noqa: E402

TOC_MAGIC = b"-==--==--==--==-"
CHUNK_ID_BYTES = 12
OFFSET_AND_LENGTH_BYTES = 10
COMPRESSION_BLOCK_BYTES = 12
BLOCK_HASH_BYTES = 20
NO_ENTRY = 0xFFFFFFFF

# Container flags.
ENCRYPTED = 2
SIGNED = 4
INDEXED = 8


class IoStore:
    """A container's table of contents: every file's path and chunk, and where each compressed block is."""

    def __init__(self, utoc_path):
        with open(utoc_path, "rb") as toc_file:
            toc = toc_file.read()
        if toc[:16] != TOC_MAGIC:
            raise ValueError("not an IoStore table of contents (no magic)")
        version = toc[16]
        if version != 8:
            raise ValueError(f"TOC version {version}; only 8 is read")
        (header_size, entry_count, block_count, _block_entry_size, method_count, method_length, self.block_size,
         directory_size, self.partition_count) = struct.unpack_from("<9I", toc, 20)
        flags = toc[80]
        if flags & ENCRYPTED:
            raise ValueError("the container is encrypted")
        seed_count = struct.unpack_from("<I", toc, 84)[0]
        self.partition_size = struct.unpack_from("<Q", toc, 88)[0]
        without_hash_count = struct.unpack_from("<I", toc, 96)[0]

        position = header_size + CHUNK_ID_BYTES * entry_count
        self.chunks = []  # (offset, length) in the uncompressed stream, by entry
        for i in range(entry_count):
            entry = toc[position + OFFSET_AND_LENGTH_BYTES * i:position + OFFSET_AND_LENGTH_BYTES * (i + 1)]
            self.chunks.append((int.from_bytes(entry[:5], "big"), int.from_bytes(entry[5:], "big")))
        position += OFFSET_AND_LENGTH_BYTES * entry_count
        position += 4 * seed_count + 4 * without_hash_count
        self.blocks = []  # (offset in the .ucas, compressed size, uncompressed size, method)
        for i in range(block_count):
            block = toc[position + COMPRESSION_BLOCK_BYTES * i:position + COMPRESSION_BLOCK_BYTES * (i + 1)]
            self.blocks.append((int.from_bytes(block[:5], "little"), int.from_bytes(block[5:8], "little"),
                                int.from_bytes(block[8:11], "little"), block[11]))
        position += COMPRESSION_BLOCK_BYTES * block_count
        self.methods = [toc[position + method_length * i:position + method_length * (i + 1)].rstrip(b"\x00").decode()
                        for i in range(method_count)]
        position += method_length * method_count
        if flags & SIGNED:
            hash_size = struct.unpack_from("<i", toc, position)[0]
            position += 4 + 2 * hash_size + BLOCK_HASH_BYTES * block_count
        if not flags & INDEXED:
            raise ValueError("the container has no directory index, so no file names")
        self.entries = self._read_directory_index(toc[position:position + directory_size])

        base = utoc_path[:-len(".utoc")]
        self.partitions = [open(base + (".ucas" if i == 0 else f"_s{i}.ucas"), "rb") for i in range(self.partition_count)]

    @staticmethod
    def _read_directory_index(index):
        """Every file's path, mapped to its entry number."""
        mount, position = read_fstring(index, 0)
        directory_count = struct.unpack_from("<I", index, position)[0]
        position += 4
        directories = [struct.unpack_from("<4I", index, position + 16 * i) for i in range(directory_count)]
        position += 16 * directory_count
        file_count = struct.unpack_from("<I", index, position)[0]
        position += 4
        files = [struct.unpack_from("<3I", index, position + 12 * i) for i in range(file_count)]
        position += 12 * file_count
        string_count = struct.unpack_from("<I", index, position)[0]
        position += 4
        strings = []
        for _ in range(string_count):
            text, position = read_fstring(index, position)
            strings.append(text)

        entries = {}
        # Each directory: its name, first child, next sibling and first file; each file: its name, next file and entry.
        pending = [(0, mount)]
        while pending:
            directory, prefix = pending.pop()
            name, child, sibling, first_file = directories[directory]
            path = prefix + (strings[name] + "/" if name != NO_ENTRY else "")
            file = first_file
            while file != NO_ENTRY:
                file_name, next_file, entry = files[file]
                entries[path + strings[file_name]] = entry
                file = next_file
            while child != NO_ENTRY:
                pending.append((child, path))
                child = directories[child][2]
        return entries

    def read(self, name, decompress):
        """The file's bytes; decompress(data, size) undoes one compressed block."""
        offset, length = self.chunks[self.entries[name]]
        first = offset // self.block_size
        last = (offset + length - 1) // self.block_size
        data = bytearray()
        for block in range(first, last + 1):
            block_offset, compressed_size, uncompressed_size, method = self.blocks[block]
            partition = self.partitions[block_offset // self.partition_size]
            partition.seek(block_offset % self.partition_size)
            raw = partition.read(compressed_size)
            if method == 0:
                data += raw[:uncompressed_size]
                continue
            if decompress is None:
                raise ValueError(f"{name} is compressed: give --oodle")
            if self.methods[method - 1] != "Oodle":
                raise ValueError(f"{name}: compression {self.methods[method - 1]} is not read")
            data += decompress(raw, uncompressed_size)
        start = offset - first * self.block_size
        return bytes(data[start:start + length])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", choices=["list", "extract"])
    parser.add_argument("utoc")
    parser.add_argument("rest", nargs="*", help="list: filters; extract: OUT_DIR then filters")
    parser.add_argument("--oodle", help="path of an oo2core_*_win64.dll")
    # Intermixed: the filters may follow --oodle. Paths may hold characters the console's code page lacks.
    arguments = parser.parse_intermixed_args()
    sys.stdout.reconfigure(encoding="utf-8", errors="replace")
    store = IoStore(arguments.utoc)
    if arguments.command == "list":
        for name in sorted(store.entries):
            if not arguments.rest or any(f in name for f in arguments.rest):
                print(name)
        return 0
    if len(arguments.rest) < 2:
        parser.error("extract needs OUT_DIR and at least one filter")
    out_dir, filters = arguments.rest[0], arguments.rest[1:]
    decompress = oodle_decompressor(arguments.oodle) if arguments.oodle else None
    os.makedirs(out_dir, exist_ok=True)
    for name in sorted(store.entries):
        if not any(f in name for f in filters):
            continue
        data = store.read(name, decompress)
        target = os.path.join(out_dir, os.path.basename(name))
        with open(target, "wb") as out:
            out.write(data)
        print(f"{name} -> {target} ({len(data)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
