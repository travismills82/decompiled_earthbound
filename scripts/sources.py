#!/usr/bin/env python3
"""Fetch just the pinned source trees. No emulator, ROM, game audio or release binaries."""
import argparse
from pathlib import Path
import subprocess as sp

ROOT = Path(__file__).resolve().parents[1]
ENGINE = ROOT / "upstream/earthbound"
REV = "228e93914f7d7859ac39caae8aa5259c754f2068"
TAMP = "32034abf367d6bf2ee7a25cce8f64482cb955a65"
NATIVE = ["/src/", "/.gitmodules", "/.gitignore", "/README.md", "/docs/", "/cmake/"]
RECOVERY = [
    "/asm/", "/include/", "/ebtools/", "/port/unix/", "/Makefile",
    "/snes.cfg", "/pyproject.toml", "/earthbound.yml", "/commondefs.yml",
    "!/asm/data/sound_stone_melodies.asm", "!/asm/data/music/sound_stone_music.asm",
    "!/asm/spc700/",
]


def git(repo, *cmd, read=False):
    args = ["git", "-C", str(repo), *cmd]
    if read:
        return sp.check_output(args, text=True).strip()
    sp.run(args, check=True)


def sparse(repo, url, sha, patterns, probe):
    if not (repo / ".git").exists():
        repo.mkdir(parents=True, exist_ok=True)
        if any(repo.iterdir()):
            raise SystemExit(f"Expected a new or pinned checkout in {repo}")
        git(repo, "init", "-q")
        git(repo, "remote", "add", "origin", url)
        git(repo, "config", "remote.origin.promisor", "true")
        git(repo, "config", "remote.origin.partialclonefilter", "blob:none")
    if sp.run(["git", "-C", str(repo), "rev-parse", "--verify", "-q", "HEAD"],
              stdout=sp.DEVNULL).returncode:
        git(repo, "fetch", "--filter=blob:none", "--no-tags", "--depth=1", "origin", sha)
        git(repo, "sparse-checkout", "set", "--no-cone", *patterns)
        git(repo, "checkout", "--detach", sha)
    if git(repo, "rev-parse", "HEAD", read=True) != sha:
        raise SystemExit(f"Different upstream version in {repo}. Preserve your work and move it aside first.")
    if not (repo / probe).is_file():
        git(repo, "sparse-checkout", "set", "--no-cone", *patterns)
    if not (repo / probe).is_file():
        raise SystemExit(f"Missing {repo / probe}")


def ensure(full=False):
    sparse(ENGINE, "https://github.com/BrianPugh/earthbound.git", REV,
           NATIVE + (RECOVERY if full else []), "earthbound.yml" if full else "src/game_main.c")
    sparse(ENGINE / "src/vendor/tamp", "https://github.com/BrianPugh/tamp.git", TAMP,
           ["/tamp/_c_src/", "/LICENSE", "/README.md"], "tamp/_c_src/tamp/common.c")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--full", action="store_true", help="also fetch the disassembly and asset tools")
    ensure(parser.parse_args().full)
