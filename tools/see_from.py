# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Which triangles of a scene can be seen from each piece of its floor: the walls hide most of the bar from the door, and what they hide need not
be sent. Looked at from every place to stand, all round, finer than the screen. A triangle counts as seen with its neighbours, and
in the whole cell with every triangle that touches it: a sliver can show between two of the places."""
import hashlib, heapq, os, struct, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nodraw  # noqa: E402

CELL = 0.25       # metres
GRID = 0.05       # metres between the places looked from (at 0.1 some bottles seen through a gap were missed)
BESIDE = 0.2      # metres round a cell that count to it
PICTURE = 1152    # pixels a side of the cube: 556 to a step as far aside as ahead, the widescreen picture has 508
HEIGHT = 0.03     # metres the eye may be above or below the places looked from
PARTS = 4096      # that the triangles are put in, each left out or sent as one
TRIED = 24        # cells a part is tried to be split by
ADDED = 4         # light added over the rest hides nothing, and is always sent
NOWHERE = 0xFFFF  # a cell nobody stands in
CACHE = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "see_from.npz")


class Floor:
    """origin (x, z), size (columns, rows), place (each cell's number among those stood in, or NOWHERE); for those: heights (the eye's lowest and
    highest) and sees (cells x triangles)."""
    def __init__(self, origin, size, place, heights, sees):
        self.origin, self.size, self.place, self.heights, self.sees = origin, size, place, heights, sees

    def of(self, eye):
        column, row = np.floor((np.asarray(eye)[[0, 2]] - self.origin) / CELL).astype(int)
        return self.place[row * self.size[0] + column]

    def section(self, ends, sees):
        """The SEEN section (scene.cpp): the index each part ends before, and the cells x parts that can be seen."""
        words = -(-len(ends) // 32)
        bits = np.zeros((len(sees), words * 32), bool)
        bits[:, :len(ends)] = sees
        place = self.place.astype("<u2").tobytes()
        return (struct.pack("<2I3f2I", *self.size, *self.origin, CELL, len(sees), len(ends)) + place + b"\0" * (-len(place) % 4) +
                self.heights.astype("<f4").tobytes() + np.asarray(ends, "<u4").tobytes() + np.packbits(bits, axis=1, bitorder="little").tobytes())


def look(scene):
    """The scene's floor and the places looked from."""
    corners, owner, numbers, uvs = nodraw.triangles_of(scene)
    draws, raw = scene.draws(), scene.bytes(b"MATL")
    materials = [struct.unpack_from("<hHf4B", raw, 12 * i) for i in range(len(raw) // 12)]
    collision = np.frombuffer(scene.bytes(b"COLL")[4:], "<f4").reshape(-1, 3, 3)
    seeds = [np.array(struct.unpack_from("<3f", scene.bytes(b"SPWN"))), np.array(nodraw.DOOR_EYE)]
    eyes = np.array(nodraw.walkable_eyes(nodraw.Collision(collision), seeds, GRID) + [seeds[1]])

    mark = hashlib.sha1(corners.tobytes() + uvs.tobytes() + eyes.tobytes() + struct.pack("<I", PICTURE)).hexdigest()
    if os.path.exists(CACHE) and str(np.load(CACHE)["mark"]) == mark:
        seen = np.load(CACHE)["seen"]
    else:
        added = np.array([materials[m][1] & ADDED != 0 for m in draws["material"]])[owner]
        solid = np.nonzero(~added)[0]
        edges = nodraw.edges_of(numbers[solid])
        seen = np.zeros((len(eyes), -(-len(corners) // 8)), "u1")

        def keep(n, triangles):
            here = np.zeros(len(solid), bool)
            here[triangles] = True
            everything = added.copy()
            everything[solid] = nodraw.dilate(here, None, edges)
            seen[n] = np.packbits(everything)
        nodraw.seen_triangles(scene, corners[solid], uvs[solid], owner[solid], draws, materials, eyes, PICTURE, keep)
        np.savez_compressed(CACHE, mark=mark, seen=seen)

    # A cell has what is seen from the places in it and just outside it.
    corner = np.unique(numbers.reshape(-1, 3), axis=0, return_inverse=True)[1].reshape(-1, 3)
    origin = np.floor(eyes[:, [0, 2]].min(0) / CELL) * CELL - CELL
    size = np.ceil((eyes[:, [0, 2]].max(0) - origin) / CELL).astype(int) + 1
    place, heights, sees = np.full(size[0] * size[1], NOWHERE), [], []
    for cell in range(len(place)):
        low = origin + np.array([cell % size[0], cell // size[0]]) * CELL
        near = ((eyes[:, [0, 2]] >= low - BESIDE * 1.01) & (eyes[:, [0, 2]] <= low + CELL + BESIDE * 1.01)).all(1)
        if near.any():
            place[cell] = len(sees)
            heights.append((eyes[near, 1].min() - HEIGHT, eyes[near, 1].max() + HEIGHT))
            there = np.unpackbits(np.bitwise_or.reduce(seen[near]), count=len(corners)).astype(bool)
            touched = np.zeros(corner.max() + 1, bool)
            touched[corner[there]] = True
            sees.append(touched[corner].any(1))
    return Floor(origin, size, place, np.array(heights), np.array(sees)), eyes


def parts(sees, draw_of):
    """Puts each draw's triangles in parts that are seen from much the same cells: the part whose halves save most is split first. Returns the
    triangles in their new order, where each part ends in it, and the cells x parts that can be seen."""
    cells = len(sees)
    padded = np.zeros((sees.shape[1], -(-cells // 64) * 64), bool)
    padded[:, :cells] = sees.T
    bits = np.packbits(padded, axis=1).view("u8")  # a triangle's cells
    union = lambda triangles: np.bitwise_or.reduce(bits[triangles], axis=0)  # noqa: E731
    count = lambda cells_of: int(np.bitwise_count(cells_of).sum())  # noqa: E731
    chance = np.random.default_rng(1)

    def best(triangles):
        """The split that leaves most triangles out, summed over the cells: what it saves and its two halves."""
        mine = np.unpackbits(bits[triangles].view("u1"), axis=1).view(bool)
        seen_by = mine.sum(0)
        choices = np.nonzero((seen_by > 0) & (seen_by < len(triangles)))[0]
        found = (0, None, None)
        for cell in chance.choice(choices, min(TRIED, len(choices)), replace=False):
            first, second = triangles[mine[:, cell]], triangles[~mine[:, cell]]
            saved = count(union(triangles)) * len(triangles) - count(union(first)) * len(first) - count(union(second)) * len(second)
            if saved > found[0]:
                found = (saved, first, second)
        return found

    made, waiting = {}, []

    def put(where, triangles):
        made[where] = triangles
        saved, first, second = best(triangles)
        if saved > 0:
            heapq.heappush(waiting, (-saved, where, first, second))
    for draw in range(draw_of.max() + 1):
        put((draw,), np.nonzero(draw_of == draw)[0])
    while waiting and len(made) < PARTS:
        _, where, first, second = heapq.heappop(waiting)
        del made[where]
        put(where + (0,), first)
        put(where + (1,), second)
    ordered = [made[where] for where in sorted(made)]
    return np.concatenate(ordered), np.cumsum([len(part) for part in ordered]), np.array([sees[:, part].any(1) for part in ordered]).T
