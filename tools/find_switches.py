"""Find the game's jump tables and print them as XenonRecomp [[switch]] entries.

XenonAnalyse finds none in this executable: its patterns want lis, addi, then the index's shift, and
Shift's compiler mixes those. This follows the registers back from each mtctr/bctr instead:

    [cmplwi crN,rX,K ; bgt crN,default]         the bounds check, somewhere above
    lis/addi r12 = table ; slwi r0,rX,2 ; lwzx  a table of addresses
    or lbzx/lhzx [; slwi r0,r0,n] ; lis/addi r12 = base ; add     a table of offsets from a base

Usage: python tools/find_switches.py <image.bin>      (what it can't work out goes to stderr)
"""
import bisect
import struct
import sys

BASE = 0x82000000


def sections(img):
    o = struct.unpack_from("<I", img, 0x3C)[0]
    count, opt = struct.unpack_from("<H", img, o + 6)[0], struct.unpack_from("<H", img, o + 20)[0]
    for i in range(count):
        e = o + 24 + opt + i * 40
        size, va = struct.unpack_from("<II", img, e + 8)
        yield img[e:e + 8].rstrip(b"\0").decode("latin1"), BASE + va, BASE + va + size


def sext16(v):
    return v - 0x10000 if v & 0x8000 else v


class Finder:
    def __init__(self, img):
        self.img = img
        self.sec = {n: (a, b) for n, a, b in sections(img)}
        lo, hi = self.sec[".pdata"]
        self.known = sorted((self.word(a), self.word(a) + ((self.word(a + 4) >> 8) & 0x3FFFFF) * 4)
                            for a in range(lo, hi - 7, 8) if self.word(a))
        self.starts = [s for s, _ in self.known]
        self.code = [self.sec[n] for n in (".text", "BINK") if n in self.sec]

    def word(self, a):
        return struct.unpack_from(">I", self.img, a - BASE)[0]

    def routine(self, a):
        """The .pdata routine `a` is in, or None."""
        i = bisect.bisect_right(self.starts, a) - 1
        return self.known[i] if i >= 0 and a < self.known[i][1] else None

    def in_code(self, v):
        return v % 4 == 0 and any(lo <= v < hi for lo, hi in self.code)

    def sequence(self, bctr):
        """(kind, start, index register, table, base, shift) of the jump at `bctr`, or None when it isn't through a table."""
        w = self.word
        m = w(bctr - 4)
        if m & 0xFC1FFFFF != 0x7C0903A6:  # mtctr rS
            return None
        want, state = (m >> 21) & 31, "target"
        add, consts, half, load = None, {}, {}, None
        shift = 0
        a = bctr - 8
        for a in range(bctr - 8, bctr - 64, -4):
            i = w(a)
            op, d, s, b = i >> 26, (i >> 21) & 31, (i >> 16) & 31, (i >> 11) & 31
            xo = (i >> 1) & 0x3FF
            if i == 0x60000000:
                continue
            if state == "target" and op == 31 and xo == 266 and d == want:  # add
                add, state = (s, b), "offset"
            elif op == 14 and d == s and d in (add or ()) + ((load[1], load[2]) if load else ()):  # addi rD,rD,lo
                half[d] = sext16(i & 0xFFFF)
            elif op == 15 and s == 0 and d in half and d not in consts:  # lis rD,hi
                consts[d] = (((i & 0xFFFF) << 16) + half.pop(d)) & 0xFFFFFFFF
                if load is None:  # (the base; the same register then holds the table's address)
                    base = consts.pop(d)
                    add = tuple(r for r in add if r != d)
                    want = add[0]
                    state = "load:" + str(base)
                else:
                    table = consts[d]
                    if load[3] is not None or load[0] == 1:
                        return self.done(load, table, state, shift, a, bctr)
            elif op == 21 and load is None and state.startswith("load") and s == want and (i & 0x7FF) >> 1 & 31 == 31 - (b):
                shift = b  # slwi rD,rS,n of the loaded offset
                want = d if s == want and d == want else s
            elif op == 31 and xo in (23, 279, 87) and load is None and d == want and (state == "target" or state.startswith("load")):
                load = ({23: 4, 279: 2, 87: 1}[xo], s, b, None)
            elif op == 21 and load and load[3] is None and s is not None and d >= 0 and s in (load[1], load[2]) or (
                    op == 21 and load and load[3] is None and s in (load[1], load[2])):
                sh, me = b, (i >> 1) & 31
                if (1 << sh) != load[0] or me != 31 - sh:
                    return ("?", a, 0, 0, 0, 0)
                load = (load[0], load[1], load[2], d, s)  # rlwinm rA,rS: (d is rS, s is rA)
                if consts:
                    return self.done(load, next(iter(consts.values())), state, shift, a, bctr)
            elif op in (16, 18, 19):
                break
        return ("?", a, 0, 0, 0, 0) if load else None

    def done(self, load, table, state, shift, start, bctr):
        if load[3] is not None:
            rx = load[3]
        else:  # (a byte table: no shift; the index is the register that isn't the table)
            tables = {(self.word(a) >> 21) & 31 for a in range(start, bctr, 4) if self.word(a) >> 26 == 15}
            rx = next(r for r in (load[1], load[2]) if r not in tables)
        base = int(state[5:]) if state.startswith("load:") else 0
        return ({4: "address", 2: "half", 1: "byte"}[load[0]], start, rx, table, base, shift)

    def guard(self, start, rx):
        """(count, default) from the bounds check above `start`. A copy of the index (mr, or a reload of the
        same stack slot) counts as the index."""
        w = self.word
        for back in range(1, 40):
            a = start - back * 4
            i = w(a)
            op, bo, bi = i >> 26, (i >> 21) & 31, (i >> 16) & 31
            lr = op == 19 and (i >> 1) & 0x3FF == 16  # bgtlr
            if (op == 16 or lr) and bo & 0x1E == 12 and bi % 4 == 1 and not i & 1:
                crf = bi // 4
                default = 0 if lr else (a + sext16(i & 0xFFFC)) & 0xFFFFFFFF
                regs = {rx}
                for x in range(a + 4, start, 4):  # what the index was copied from after the check
                    j = w(x)
                    jd, js = (j >> 21) & 31, (j >> 16) & 31
                    if j >> 26 == 32 and jd == rx and js == 1:
                        regs.add(("slot", j & 0xFFFF))
                    if j >> 26 == 31 and (j >> 1) & 0x3FF == 444 and js == rx:
                        regs.add(jd)
                for back2 in range(1, 60):
                    c = w(a - back2 * 4)
                    if c >> 26 == 10 and (c >> 23) & 7 == crf and not (c >> 21) & 1:
                        r = (c >> 16) & 31
                        same = r in regs
                        for x in range(a - back2 * 4 - 4, a - back2 * 4 - 160, -4):  # or copied before it (mr)
                            j = w(x)
                            if j >> 26 == 31 and (j >> 1) & 0x3FF == 444 and (j >> 21) & 31 == (j >> 11) & 31:
                                if {(j >> 21) & 31, (j >> 16) & 31} == {r, rx}:
                                    same = True
                            if j == 0x4E800020:
                                break
                        for b3 in range(1, 6):  # the compared register was loaded from (or stored to) that slot
                            j = w(a - back2 * 4 - b3 * 4)
                            if j >> 26 in (32, 36) and (j >> 21) & 31 == r and ("slot", j & 0xFFFF) in regs:
                                same = True
                        return ((c & 0xFFFF) + 1, default, same)
                return None
            if i == 0x4E800020:  # another routine
                return None
        return None

    def labels(self, kind, table, base, shift, count):
        size = {"address": 4, "half": 2, "byte": 1}[kind]
        o = table - BASE
        raw = self.img[o:o + size * count]
        v = struct.unpack(">%d%s" % (count, {4: "I", 2: "H", 1: "B"}[size]), raw)
        return list(v) if kind == "address" else [(base + (x << shift)) & 0xFFFFFFFF for x in v]

    def run(self):
        found, odd, tails = [], [], 0
        for lo, hi in self.code:
            for a in range(lo + 64, hi, 4):
                if self.word(a) != 0x4E800420:
                    continue
                s = self.sequence(a)
                if s is None:
                    tails += 1
                    continue
                kind, start, rx, table, base, shift = s
                if kind == "?":
                    odd.append((a, "sequence not understood"))
                    continue
                g = self.guard(start, rx)
                note = ""
                if g and g[2]:
                    count, default = g[0], g[1]
                else:
                    # No check of this index: the table runs as far as its entries are code near the jump, up to
                    # the first label when it sits in the code itself.
                    count, end = 0, 1 << 32
                    own = self.routine(a) or (0, 1 << 32)
                    while count < 512:
                        l = self.labels(kind, table, base, shift, count + 1)[-1]
                        here = table + count * {"address": 4, "half": 2, "byte": 1}[kind]
                        if not self.in_code(l) or abs(l - a) > 0x8000 or here >= end or not own[0] <= l < own[1]:
                            break
                        if kind == "address" and l > table:
                            end = min(end, l)
                        count += 1
                    default, note = 0, "no bounds check"
                if not 1 <= count <= 1024:
                    odd.append((a, f"count {count}"))
                    continue
                labels = self.labels(kind, table, base, shift, count)
                if not all(self.in_code(l) for l in labels):
                    odd.append((a, f"{kind} table {table:08X} x{count} has entries that aren't code"))
                    continue
                found.append((start, a, rx, default or 0, labels, kind, table, note))
        return found, odd, tails


def main():
    f = Finder(open(sys.argv[1], "rb").read())
    found, odd, tails = f.run()
    kinds = {}
    for x in found:
        k = x[5] + (", " + x[7] if x[7] else "")
        kinds[k] = kinds.get(k, 0) + 1
    print(f"# {len(found)} jump tables ({', '.join(f'{n} {k}' for k, n in sorted(kinds.items()))}); "
          f"{tails} other bctr; {len(odd)} not understood")
    for start, bctr, rx, default, labels, kind, table, note in found:
        print(f"\n# {kind} table {table:08X}, bctr {bctr:08X}{', ' + note if note else ''}\n[[switch]]\nbase = 0x{start:08X}\nr = {rx}\n"
              f"default = 0x{default or labels[0]:08X}\nlabels = [\n" + "".join(f"    0x{l:08X},\n" for l in labels) + "]")
    for a, why in odd:
        print(f"{a:08X}: {why}", file=sys.stderr)


if __name__ == "__main__":
    main()
