#!/usr/bin/env python3
"""Verify a donor, recover editable assets and rebuild the USA retail cartridge."""
import argparse
import concurrent.futures as futures
import hashlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess as sp
import sys
from sources import ROOT, ENGINE, REV, TAMP, ensure

ROM_SIZE = 0x300000
SHA = "a8fe2226728002786d68c27ddddf0b90a894db52e4dfe268fdf72a68cae5f02e"


def read_cartridge(path):
    if path.stat().st_size not in (ROM_SIZE, ROM_SIZE + 512):
        raise SystemExit("Need an uncompressed US EarthBound cartridge, optionally with a 512-byte header.")
    data = path.read_bytes()[-ROM_SIZE:]
    if hashlib.sha256(data).hexdigest() != SHA:
        raise SystemExit("Cartridge differs from US retail. The input was not modified.")
    return data


def import_asm(work):
    # Bind three sound resources to the donor. The driver is the third upload
    # in audio pack 1, between the upload header and the following data region.
    b = work / "asm/bin"
    pack = (b / "audiopacks/1.ebm").read_bytes()
    pos = 0
    for _ in range(2):
        pos += 4 + struct.unpack_from("<H", pack, pos)[0]
    size, start = struct.unpack_from("<HH", pack, pos)
    assert start == 0x500 and pos + 4 == 0x42 and size + pos + 4 == 0x41cd
    (work / "build/main.spc700.bin").write_bytes(bytes(start) + pack[pos+4:0x2b1f])
    (work / "asm/data/music/sound_stone_music.asm").write_text(
        'SOUND_STONE_MUSIC:\n\tBINARY "data/sound_stone_config.bin", 84, 9\n')
    ptrs = struct.unpack_from("<9I", (b / "data/sound_stone_config.bin").read_bytes())
    offsets = [ptr - ptrs[0] for ptr in ptrs] + [(b / "data/sound_stone_melodies.bin").stat().st_size]
    assert sorted(offsets) == offsets
    (work / "asm/data/sound_stone_melodies.asm").write_text("".join(
        f'SOUND_STONE_MELODY_{i+1}:\n\tBINARY "data/sound_stone_melodies.bin", {a}, {b-a}\n'
        for i, (a, b) in enumerate(zip(offsets, offsets[1:]))))


def assemble(work, data, jobs):
    out = work / "build"
    (out / "US").mkdir(exist_ok=True)
    files = sorted((work / "asm/bankconfig/US").glob("*.asm"))
    if len(files) != 50:
        raise SystemExit("Incomplete US source tree. Expected 48 ROM banks plus RAM and SRAM.")
    def bank(f):
        stem = "build/US/" + f.stem
        sp.run(["ca65", "-t", "none", "--cpu", "65816", "--bin-include-dir", "asm",
                "--include-dir", "asm", "--include-dir", "include", "--bin-include-dir", "build",
                "-D", "USA", "-g", "--listing", stem+".lst", "-o", stem+".o", f.relative_to(work)],
               check=True, cwd=work)
        return stem + ".o"
    print("Assembling the 48 ROM banks and RAM definitions", flush=True)
    with futures.ThreadPoolExecutor(jobs) as pool:
        objects = list(pool.map(bank, files))
    sp.run(["ld65", "-C", "snes.cfg", "-m", "build/earthbound.map",
            "--dbgfile", "build/earthbound.dbg", "-Ln", "build/earthbound.sym",
            "-o", "build/earthbound.sfc", *objects], check=True, cwd=work)
    rebuilt = (out / "earthbound.sfc").read_bytes()
    if rebuilt != data:
        mismatch = next((i for i,(a,b) in enumerate(zip(rebuilt,data)) if a != b), min(len(data),len(rebuilt)))
        raise SystemExit(f"Reassembly first differs at file offset 0x{mismatch:06x}")
    print(f"PASS · {len(data):,} identical bytes · {SHA}", flush=True)
    (out / "verification.json").write_text(json.dumps({
        "sha256": SHA, "bytes": len(data), "mismatches": 0, "banks": 48, "objects": len(objects),
        "engine": REV, "tamp": TAMP, "source": "US 65816 assembly + local donor resources",
        "driver": "SPC700 program from donor upload at file offset 0x260042",
        "toolchain": [sp.run([t,"--version"], capture_output=True, text=True).stderr.strip()
                      for t in ("ca65", "ld65")]
    }, indent=2) + "\n")


def pack(work):
    # Ask the pinned upstream build to produce only the reference registries.
    # This also builds the human-editable dialogue back to flat bytecode.
    wrapper = work / "build/tools/ebtools"
    wrapper.parent.mkdir(exist_ok=True)
    wrapper.write_text('#!/bin/sh\nexec "$EB_PYTHON" -m ebtools "$@"\n')
    wrapper.chmod(0o755)
    env = dict(os.environ, PYTHONPATH=str(work), EB_PYTHON=sys.executable)
    for args in (["cmake", "-G", "Ninja", "-S", "src", "-B", "build/reference",
                  "-DEBTOOLS_EXE=" + str(wrapper)],
                 ["cmake", "--build", "build/reference", "--target",
                  "generated/embedded_assets_array.c", "items_header", "music_header"]):
        sp.run(args, env=env, check=True, cwd=work)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("cartridge", type=Path, nargs="?", default=ROOT / "EarthBound.smc")
    p.add_argument("--work", type=Path, default=ROOT / "private/recovered")
    p.add_argument("--reuse", action="store_true", help="keep existing edited sources and only rebuild")
    p.add_argument("--jobs", type=int, default=min(4,os.cpu_count() or 1))
    args = p.parse_args()
    data = read_cartridge(args.cartridge)
    work = args.work.resolve()
    os.umask(0o077)
    if not args.reuse:
        if work.exists():
            raise SystemExit(f"Preserving {work}. Use --reuse to rebuild or --work for a fresh extraction.")
        ensure(True)
        work.mkdir(parents=True)
        for name in ("asm", "src", "include", "cmake", "ebtools", "port/unix"):
            shutil.copytree(ENGINE/name, work/name, ignore=shutil.ignore_patterns(".git","__pycache__","*.pyc"))
        for name in ("snes.cfg", "earthbound.yml", "commondefs.yml"):
            shutil.copy(ENGINE/name, work/name)
        (work / "build").mkdir()
        donor = work / "build/donor.sfc"
        donor.write_bytes(data)
        try:
            sp.run([sys.executable,"-m","ebtools","extract","earthbound.yml",donor],
                   cwd=work, check=True)
        finally:
            donor.unlink(missing_ok=True)
        import_asm(work)
    with futures.ThreadPoolExecutor(2) as tasks:
        snes = tasks.submit(assemble, work, data, max(1, args.jobs))
        native = tasks.submit(pack, work)
        native.result()
        snes.result()
    print("Editable sources and rebuilt cartridge in", work)


if __name__ == "__main__":
    main()
