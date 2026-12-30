#!/usr/bin/env python3
"""Full recompilation pipeline for the game with Title Update 3 applied (the
only build the app runs).

  python tools/tu3.py        # first: the disc's default.xex with TU3 applied
  python tools/recomp.py     # (both take --toolchains <toolchain.yml>)

1. tools/find_switches.py out/private/tu3/image.bin -> out/recomp/switch_tables.toml
   (XenonAnalyse finds no jump table in this executable)
2. XenonRecomp recomp/shift.toml -> out/recomp/ppc
3. summarises warnings/errors from out/recomp/recomp.log (exit 1 on errors)

extract_xex (reading default.xex out of the ISO) is used by tools/tu3.py.
"""
import argparse
import bisect
import os
import re
import shutil
import struct
import subprocess
import sys
from collections import Counter

import config

ROOT = config.ROOT
BASES = (0xFD90000, 0x2080000, 0x18300000, 0)


def extract_xex(iso, dst):
    with open(iso, "rb") as f:
        for base in BASES:
            f.seek(base + 32 * 2048)
            vd = f.read(28)
            if vd[:20] == b"MICROSOFT*XBOX*MEDIA":
                break
        else:
            raise SystemExit("not an Xbox 360 ISO")
        root, size = struct.unpack("<II", vd[20:28])
        f.seek(base + root * 2048)
        table = f.read(size)

        def walk(off):
            if off + 14 > len(table):
                return
            l, r, sec, sz, _attr, nl = struct.unpack("<HHIIBB", table[off:off + 14])
            if l == 0xFFFF:
                return
            if l:
                yield from walk(l * 4)
            yield table[off + 14:off + 14 + nl].decode(), sec, sz
            if r:
                yield from walk(r * 4)

        for name, sec, sz in walk(0):
            if name.lower() == "default.xex":
                f.seek(base + sec * 2048)
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                with open(dst, "wb") as o:
                    o.write(f.read(sz))
                return
    raise SystemExit("default.xex not found on the disc")


# The recompiler emits the PowerPC memory barriers as comments only. The
# console orders memory weakly, as ARM does, and the game relies on these to
# publish data between threads (job threads, producer/consumer queues). x86
# hides the omission (stores are not reordered there); on the iPhone it does
# not. Each becomes a fence: sync a full one, lwsync and eieio acquire/release
# (they do not order a store before a later load).
FENCES = {"sync": "__ATOMIC_SEQ_CST", "lwsync": "__ATOMIC_ACQ_REL", "eieio": "__ATOMIC_ACQ_REL"}
FENCE_RE = re.compile(r"(\t// (sync|lwsync|eieio) )(\r?\n)(?!\t__atomic_thread_fence)")


def add_fences(ppc):
    total = 0
    for f in sorted(os.listdir(ppc)):
        if not f.endswith(".cpp"):
            continue
        path = os.path.join(ppc, f)
        with open(path, newline="") as h:
            src = h.read()
        out, n = FENCE_RE.subn(lambda m: f"{m.group(1)}{m.group(3)}\t__atomic_thread_fence({FENCES[m.group(2)]});{m.group(3)}",
                               src)
        if n:
            total += n
            with open(path, "w", newline="") as h:
                h.write(out)
    return total


TOML_SIZED = set()  # (routines recomp/shift.toml gives a size)


def lost_branches(ppc, image):
    """Branches the recompiler could not place: it leaves "// ERROR <target>" and
    a bare return, with no warning. Returns those in routines without .pdata,
    whose end is guessed: give such a routine its size in recomp/shift.toml.
    (A target inside a .pdata function comes from exception-table words or
    handlers taken for code; the function itself is whole.)"""
    with open(image, "rb") as f:
        img = f.read()
    pe = struct.unpack_from("<I", img, 0x3C)[0]
    sections = pe + 24 + struct.unpack_from("<H", img, pe + 20)[0]
    known = []
    for i in range(struct.unpack_from("<H", img, pe + 6)[0]):
        s = img[sections + i * 40:sections + i * 40 + 40]
        if s[:8].rstrip(b"\0") == b".pdata":
            size, va = struct.unpack_from("<II", s, 8)
            for k in range(va, va + size, 8):
                start, info = struct.unpack_from(">II", img, k)
                if start:
                    known.append((start, start + ((info >> 8) & 0x3FFFFF) * 4))
    if not known:
        raise SystemExit("no .pdata in the image: lost branches cannot be checked")
    known.sort()
    starts = [a for a, _ in known]
    lost = []
    for f in sorted(os.listdir(ppc)):
        if not f.endswith(".cpp"):
            continue
        fn = "?"
        with open(os.path.join(ppc, f)) as h:
            for line in h:
                if line.startswith("PPC_FUNC_IMPL("):
                    fn = line[len("PPC_FUNC_IMPL("):].split(")")[0]
                elif "// ERROR " in line:
                    target = int(line.split("// ERROR ")[1].split()[0].rstrip(":"), 16)
                    i = bisect.bisect_right(starts, target) - 1
                    if i < 0 or target >= known[i][1]:
                        lost.append(f"{fn}: branch to {target:08X} became a return")
    return lost


def cut_short(ppc):
    """Routines whose last instruction can fall through: a conditional return or
    branch. The recompiler took that for their end, with no warning, so the code
    after it never runs (memset lost its last two stores this way). Give such a
    routine its size in recomp/shift.toml. (Ending on a call is fine: those
    calls, throw and exit, never return.)"""
    cut = []
    for f in sorted(os.listdir(ppc)):
        if not f.endswith(".cpp"):
            continue
        fn, last = None, ""
        with open(os.path.join(ppc, f)) as h:
            for line in h:
                if line.startswith("PPC_FUNC_IMPL("):
                    fn, last = line[len("PPC_FUNC_IMPL("):].split(")")[0], ""
                elif line.startswith("\t// ") and not line.startswith("\t// ERROR"):
                    last = line[4:].strip()
                elif line.startswith("}") and fn:
                    op = last.split()[0] if last else ""
                    if op.startswith("b") and op not in ("b", "bl", "blr", "bctr", "bctrl"):
                        cut.append(f"{fn}: ends on \"{last}\", the code after it is lost")
                    fn = None
    return cut


def update(new, old):
    """Makes `old` the same as `new`, touching only the files that differ; removes `new`."""
    os.makedirs(old, exist_ok=True)
    changed = 0
    names = set(os.listdir(new))
    for f in names:
        a, b = os.path.join(new, f), os.path.join(old, f)
        if not os.path.exists(b) or open(a, "rb").read() != open(b, "rb").read():
            os.replace(a, b)
            changed += 1
    for f in set(os.listdir(old)) - names:
        os.remove(os.path.join(old, f))
    shutil.rmtree(new)
    return changed


def main():
    ap = argparse.ArgumentParser()
    config.add_argument(ap)
    a = ap.parse_args()
    XR = config.load(a.toolchains).xenonrecomp
    exe = ".exe" if os.name == "nt" else ""
    recomp = os.path.join(XR, "build", "XenonRecomp", "XenonRecomp" + exe)
    out = os.path.join(ROOT, "out", "recomp")
    private = os.path.join(ROOT, "out", "private", "tu3")
    xex = os.path.join(private, "default.xex")
    if not os.path.exists(xex):
        raise SystemExit("out/private/tu3/default.xex is missing; run tools/tu3.py first")
    tables = os.path.join(out, "switch_tables.toml")
    os.makedirs(out, exist_ok=True)
    final = os.path.join(out, "ppc")
    ppc = os.path.join(out, "ppc.new")  # (made aside: files that come out the same keep their time, so
    #                                       only what changed is compiled again)
    log = os.path.join(out, "recomp.log")
    image = os.path.join(private, "image.bin")
    if not os.path.exists(image):
        subprocess.run([os.path.join(ROOT, "out", "xexdump" + exe), xex, image], check=True)
    found = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "find_switches.py"), image],
                           check=True, capture_output=True, text=True)
    with open(tables, "w") as t:
        t.write(found.stdout)
    print(found.stdout.splitlines()[0].lstrip("# "))
    # Code pointers are recomputed from scratch every run, so stale entries drop out.
    pointers_file = os.path.join(ROOT, "recomp", "code_pointers.txt")
    pointers = set()
    base_toml = open(os.path.join(ROOT, "recomp", "shift.toml")).read()
    TOML_SIZED.update(a.upper() for a in re.findall(r"^\s*\{ address = 0x([0-9A-Fa-f]{8})", base_toml, re.M))
    gen_toml = os.path.join(ROOT, "recomp", ".shift.gen.toml")

    # Recompile, then look for code pointers that are not function starts yet;
    # add them as analysed functions (size 0) and repeat until none are new.
    # Routines the recompiler cut get their size from tools/find_leaf_bounds.py the same way.
    sized = {}
    for rnd in range(12):
        extra = "".join(f"    {{ address = {p}, size = 0 }},\n" for p in sorted(pointers)
                        if not any(int(a, 16) <= int(p, 16) < int(a, 16) + int(n, 16) for a, n in sized.items()))
        extra += "".join(f"    {{ address = {a}, size = {n} }},\n" for a, n in sorted(sized.items()))
        with open(gen_toml, "w") as g:
            g.write(base_toml.replace("functions = [\n", "functions = [\n" + extra, 1)
                    .replace('"../out/recomp/ppc"', '"../out/recomp/ppc.new"', 1))
        shutil.rmtree(ppc, ignore_errors=True)
        os.makedirs(ppc)
        with open(log, "w") as lf:
            try:  # (well under a minute; analysis that runs away takes all the memory there is)
                subprocess.run([recomp, gen_toml, os.path.join(XR, "XenonUtils", "ppc_context.h")], check=True,
                               stdout=lf, stderr=subprocess.STDOUT, timeout=300)
            except subprocess.TimeoutExpired:
                raise SystemExit("XenonRecomp ran away: an entry in the functions list is probably mid-function "
                                 f"(see {os.path.relpath(gen_toml, ROOT)})")
        found = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "find_code_pointers.py"),
                                "--skip-reloc", image,
                                os.path.join(ppc, "ppc_func_mapping.cpp"), tables], check=True,
                               capture_output=True, text=True).stdout.split()
        new = set(found) - pointers
        print(f"round {rnd + 1}: {len(pointers)} code-pointer functions, {len(new)} new", flush=True)
        pointers |= new
        cut = {re.search(r"sub_([0-9A-F]{8})", l)[1] for l in lost_branches(ppc, image) + cut_short(ppc)} - TOML_SIZED
        cut |= {a[2:] for a in sized}
        more = {}
        if cut:
            more = dict(l.split() for l in subprocess.run(
                [sys.executable, os.path.join(ROOT, "tools", "find_leaf_bounds.py"), image, tables, *sorted(cut)],
                check=True, capture_output=True, text=True).stdout.splitlines())
        print(f"  {len(more)} cut routines sized")
        if not new and more == sized:
            break
        sized = more
    with open(pointers_file, "w") as f:
        f.write("# Function entry points known only from code pointers (tools/find_code_pointers.py).\n")
        f.write("# Generated by tools/recomp.py; recompiled as analysed functions.\n")
        f.write("".join(p + "\n" for p in sorted(pointers)))

    print(f"memory barriers made fences: {add_fences(ppc)}")

    lines = [l.strip() for l in open(log) if l.strip() and not l.startswith("Recompiling functions")]
    kinds = Counter(re.sub(r"[0-9A-F]{8}", "X", l) for l in lines)
    files = len(os.listdir(ppc))
    print(f"generated {files} files in {os.path.relpath(ppc, ROOT)}")
    for k, n in kinds.most_common():
        print(f"  {n:6d}  {k}")
    lost = lost_branches(ppc, image) + cut_short(ppc)
    for l in lost:
        print(f"  ERROR {l}")
    if not kinds and not lost:
        print("  no warnings or errors")
    print(f"changed: {update(ppc, final)} files")
    return 1 if kinds or lost else 0


if __name__ == "__main__":
    sys.exit(main())
