#!/usr/bin/env python3
"""Plays the same scripts with two builds of the game and compares what they did and drew.

    compare_builds.py <expected build> <actual build> [script ...] [options]

Each script (tools/autoplay/, all the worlds' when none is named) is played by both builds, each in
its own folder. Compared are the trace (where Blupi was, what he collected, every 60th step), the
sounds asked for, and the pictures of every Nth step, pixel by pixel. Everything is kept in the
output folder, with results.tsv. Returns 1 when anything differs. Both builds get the same random
numbers (tools/fixed_random_device.cpp), so that crates blown up fly the same way.

    --level NAME    the 3D effects: 0, low, medium, high or ultra (0)
    --shots N       a picture every N steps (300; 0: none)
    --out FOLDER    build-probe/compare
    --jobs N        scripts at a time (2)
    --allow N       pixels a picture may differ in, each by at most 1 of 255 (0)
    --mission N     the mission for scripts that are not named worldNNN (999)

AUTOPLAY_CARD=1 plays on the graphics card instead of the software driver (tools/autoplay.sh).
The builds must use the same kind of driver to be the same: GALAXY_GRAPHICS=gl33 for a comparison
with a desktop OpenGL build. The game runs in a virtual screen and without sound.
"""

import argparse
import concurrent.futures
import os
import pathlib
import re
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image

REPOSITORY = pathlib.Path(__file__).resolve().parent.parent


def play(build, script, mission, folder, options):
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    environment = dict(os.environ, AUTOPLAY_RUN=str(folder), GALAXY_EFFECTS=options.level, GALAXY_SOUND_LOG="1",
                       LD_PRELOAD=str(options.out / "fixed_random_device.so"))
    if options.shots:
        environment["AUTOPLAY_SHOTS"] = str(options.shots)
    try:
        code = subprocess.run([REPOSITORY / "tools/autoplay.sh", build, script, str(mission)], env=environment,
                              stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=1800).returncode
    except subprocess.TimeoutExpired:
        code = "timeout"
    # The assets are links to the repository's; the program is a hard link.
    for link in ("Content", "avatars3d", "textures3d", "worlds3d", "GalaxyEggbert"):
        (folder / link).unlink(missing_ok=True)
    return code


def text(path):
    return path.read_text(errors="replace") if path.exists() else None


def compare(script, options):
    name = script.stem
    number = re.fullmatch(r"world(\d+)", name)
    mission = int(number.group(1)) if number else options.mission
    folders = [options.out / options.level / name / side for side in ("expected", "actual")]
    codes = [play(build, script, mission, folder, options)
             for build, folder in zip((options.expected, options.actual), folders)]
    problems = []
    if codes[0] != codes[1]:
        problems.append(f"exit codes {codes[0]} and {codes[1]}")
    elif codes[0] != 0:
        problems.append(f"the script fails in both (exit {codes[0]})")
    traces = [text(folder / "autoplay_trace.txt") for folder in folders]
    if traces[0] is None or traces[0] != traces[1]:
        problems.append("the traces differ" if None not in traces else "no trace")
    sounds = [re.findall(r"sound request.*", text(folder / "game.log") or "") for folder in folders]
    if sounds[0] != sounds[1]:
        problems.append(f"the sounds differ ({len(sounds[0])} and {len(sounds[1])})")
    pictures = [{p.name for p in (folder / "autoplay_shots").glob("*.png")} for folder in folders]
    if pictures[0] != pictures[1]:
        problems.append(f"{len(pictures[0])} and {len(pictures[1])} pictures")
    different, most, step, allowed, allowed_pixels = 0, 0, 0, 0, 0
    for picture in sorted(pictures[0] & pictures[1]):
        a, b = (np.asarray(Image.open(folder / "autoplay_shots" / picture).convert("RGBA"), dtype=np.int16)
                for folder in folders)
        same_size = a.shape == b.shape
        changed = int((a != b).any(axis=2).sum()) if same_size else a.shape[0] * a.shape[1]
        by = int(np.abs(a - b).max()) if same_size else 255
        if changed and changed <= options.allow and by <= 1:
            allowed += 1
            allowed_pixels += changed
        elif changed:
            different += 1
            most, step = max(most, changed), max(step, by)
        elif not options.keep:
            (folders[1] / "autoplay_shots" / picture).unlink()
    if different:
        problems.append(f"{different} pictures differ, in at most {most} pixels, by at most {step}")
    summary = (f"exit {codes[0]}, trace {len((traces[0] or '').splitlines())} lines, {len(sounds[0])} sounds, "
               f"{len(pictures[0])} pictures" + (f", {allowed} within the allowance ({allowed_pixels} pixels)" if allowed else ""))
    return name, mission, "FAIL" if problems else "PASS", summary, "; ".join(problems)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("expected", type=lambda p: pathlib.Path(p).resolve())
    parser.add_argument("actual", type=lambda p: pathlib.Path(p).resolve())
    parser.add_argument("scripts", nargs="*", type=lambda p: pathlib.Path(p).resolve())
    parser.add_argument("--level", default="0")
    parser.add_argument("--shots", type=int, default=300)
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--allow", type=int, default=0)
    parser.add_argument("--mission", type=int, default=999)
    parser.add_argument("--out", type=lambda p: pathlib.Path(p).resolve(), default=REPOSITORY / "build-probe/compare")
    parser.add_argument("--keep", action="store_true", help="keep the second copy of pictures that are the same")
    options = parser.parse_args()
    scripts = options.scripts or sorted((REPOSITORY / "tools/autoplay").glob("world[0-9][0-9][0-9].txt"))
    missing = [str(script) for script in scripts if not script.is_file()]
    if missing:
        parser.error("no such script: " + ", ".join(missing))
    options.out.mkdir(parents=True, exist_ok=True)
    subprocess.run(["c++", "-shared", "-fPIC", "-o", options.out / "fixed_random_device.so",
                    REPOSITORY / "tools/fixed_random_device.cpp"], check=True)
    failed = 0
    with (concurrent.futures.ThreadPoolExecutor(options.jobs) as pool,
          open(options.out / f"results-{options.level}.tsv", "w") as results):
        for row in pool.map(lambda script: compare(script, options), scripts):
            line = "\t".join(map(str, row))
            print(line, flush=True)
            print(line, file=results, flush=True)
            failed += row[2] != "PASS"
    print(f"{len(scripts) - failed} of {len(scripts)} the same")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
