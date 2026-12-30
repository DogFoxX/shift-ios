"""Work out the bounds of routines without .pdata (leaf routines), for XenonRecomp's `functions` list.

XenonRecomp guesses where such a routine ends, and gets it wrong when blocks jump back or over one another: the
branch then becomes a bare return. Here the code in each gap between .pdata routines is followed instead: from
every entry (called with bl, tail-called from elsewhere, or pointed to by data) along branches, falls-through
and jump tables. Code reached from one entry is one routine, up to the end of its last block.

Usage: python tools/find_leaf_bounds.py <image.bin> <switch_tables.toml>
Prints "0xADDRESS 0xSIZE" for each routine.
"""
import bisect
import re
import struct
import sys

from find_switches import BASE, Finder, sext16


def bounds(img, tables, extra=()):
    f = Finder(img)
    size = len(img) // 4
    W = struct.unpack(f">{size}I", img[:size * 4])
    word = lambda a: W[(a - BASE) >> 2]
    lo, hi = f.sec[".pdata"]
    known = sorted((word(a), word(a) + ((word(a + 4) >> 8) & 0x3FFFFF) * 4) for a in range(lo, hi - 7, 8) if word(a))
    starts = [s for s, _ in known]

    def inside(v):
        i = bisect.bisect_right(starts, v) - 1
        return i >= 0 and v < known[i][1]

    jumps = {}  # bctr -> labels
    for m in re.finditer(r"base = 0x([0-9A-F]+)\n.*\n.*\nlabels = \[([^\]]*)\]", tables):
        a = int(m[1], 16)
        while word(a) != 0x4E800420:
            a += 4
        jumps[a] = [int(x, 16) for x in re.findall(r"0x([0-9A-F]+)", m[2])]

    # Entries outside .pdata: calls anywhere; branches out of .pdata routines; pointers in data.
    entries = set()
    for a0, a1 in f.code:
        for a in range(a0, a1, 4):
            i = word(a)
            op = i >> 26
            if op == 18 and not i & 2:
                t = a + ((i & 0x03FFFFFC) ^ 0x02000000) - 0x02000000
                if f.in_code(t) and not inside(t) and (i & 1 or inside(a)):
                    entries.add(t)
            elif op == 16 and not i & 3 and inside(a):
                t = a + sext16(i & 0xFFFC)
                if f.in_code(t) and not inside(t):
                    entries.add(t)
    labels = {l for ls in jumps.values() for l in ls}
    for n, (a0, a1) in f.sec.items():
        if n in (".text", "BINK", ".pdata", ".reloc"):
            continue
        for a in range((a0 + 3) & ~3, min(a1, BASE + len(img) - 3), 4):
            v = word(a)
            if v % 4 == 0 and f.in_code(v) and not inside(v) and v not in labels:
                p = word(v - 4)
                if p in (0x4E800020, 0x4E800420, 0, 0x60000000) or (p >> 26 == 18 and not p & 1) or inside(v - 4):
                    entries.add(v)

    def target(a, i):
        """Where the b or bc at `a` goes."""
        d = ((i & 0x03FFFFFC) ^ 0x02000000) - 0x02000000 if i >> 26 == 18 else sext16(i & 0xFFFC)
        return (d if i & 2 else a + d) & 0xFFFFFFFF

    def ties_back(t, entry):
        """Does the straight code at `t` branch, on a condition, back between `entry` and itself? (a loop's test)"""
        a = t
        while f.in_code(a) and not inside(a) and a < t + 0x400:
            i = word(a)
            op = i >> 26
            if op == 16 and entry < target(a, i) < t:
                return True
            if i == 0 or op == 18 and not i & 1 or op == 19 and (i >> 21) & 0x14 == 0x14 and not i & 1:
                return False
            a += 4
        return False

    def follow(entry):
        """The routine's end. Conditional branches, jump tables and falling through stay in the routine; a plain b
        does when it lands within what is known of it, or at the test of a loop in it. Any other is a tail call."""
        seen, todo, later, end = set(), [entry], set(), entry
        while todo:
            a = todo.pop()
            while f.in_code(a) and a not in seen and not inside(a):
                i = word(a)
                if i == 0:
                    break
                seen.add(a)
                end = max(end, a + 4)
                op = i >> 26
                if op == 18 and not i & 1:
                    t = target(a, i)
                    if t > a and t not in entries and ties_back(t, entry):
                        todo.append(t)
                    else:
                        later.add(t)
                    break
                if op == 16 and not i & 1:
                    if target(a, i) >= entry:
                        todo.append(target(a, i))
                    if (i >> 21) & 0x14 == 0x14:
                        break
                elif op == 19 and (i >> 1) & 0x3FF in (16, 528) and not i & 1:
                    todo += jumps.get(a, [])
                    if (i >> 21) & 0x14 == 0x14:
                        break
                a += 4
            if not todo:
                todo = [t for t in later if entry <= t < end and t not in seen]
        return end

    def whole(entry):
        """The end, with the pieces only a plain b leads to: code that isn't an entry belongs to the routine before
        it. (Routines are padded with zero words.)"""
        end = follow(entry)
        while f.in_code(end) and end not in entries and not inside(end) and word(end):
            end = max(end + 4, follow(end) if word(end - 4) >> 26 == 18 or word(end - 4) == 0x4E800020 else 0)
        return end

    return {e: whole(e) - e for e in sorted(entries | set(extra)) if not inside(e)}


def main():
    """With addresses after the tables: only those routines (tools/recomp.py's, which it found cut)."""
    img = open(sys.argv[1], "rb").read()
    want = [int(x, 16) for x in sys.argv[3:]]
    out = bounds(img, open(sys.argv[2]).read(), want)
    done = 0
    for e in sorted(want) or out:
        if e >= done and out.get(e):  # (one inside the routine before it was only a piece of that)
            done = e + out[e]
            print(f"0x{e:08X} 0x{out[e]:X}")


if __name__ == "__main__":
    main()
