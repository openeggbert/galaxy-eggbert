#!/usr/bin/env python3
"""Plays worlds with several builds on the graphics card, as fast as they can, and compares their times.

    measure_builds.py <build> [<build> ...] [--worlds 11,34] [--levels 0,high,ultra] [--rounds 3]

For each build, world and effects level: seconds to the first picture, milliseconds a picture (the middle
one, the slowest of 100 and of 1000) and megabytes of memory, each the middle of the rounds. The builds take
turns, so that a warm machine is warm for all. Leave the computer alone meanwhile. GALAXY_GRAPHICS chooses
the OpenGL. The programs are not changed (tools/frame_times.cpp).
"""

import argparse
import os
import pathlib
import shutil
import statistics
import subprocess
import sys

REPOSITORY = pathlib.Path(__file__).resolve().parent.parent


def play(build, world, level, folder):
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    times = folder / "times.txt"
    environment = dict(os.environ, AUTOPLAY_RUN=str(folder), AUTOPLAY_CARD="1", GALAXY_EFFECTS=level,
                       LD_PRELOAD=str(folder.parent / "frame_times.so"), FRAME_TIMES=str(times))
    subprocess.run([REPOSITORY / "tools/autoplay.sh", build, REPOSITORY / f"tools/autoplay/world{world:03}.txt",
                    str(world)], env=environment, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    lines = times.read_text().split("\n")
    at = [float(line) for line in lines if line and not line.startswith("memory")]
    memory = next(int(line.split()[1]) for line in lines if line.startswith("memory")) / 1024
    each = sorted((b - a) * 1000 for a, b in zip(at[10:], at[11:]))  # without the first, when things are made
    return (at[0], statistics.median(each), each[int(len(each) * 0.99)], each[int(len(each) * 0.999)], memory,
            len(at))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("builds", nargs="+", type=lambda p: pathlib.Path(p).resolve())
    parser.add_argument("--worlds", default="11,34")
    parser.add_argument("--levels", default="0,high,ultra")
    parser.add_argument("--rounds", type=int, default=3)
    options = parser.parse_args()
    out = REPOSITORY / "build-probe/measure"
    out.mkdir(parents=True, exist_ok=True)
    subprocess.run(["c++", "-std=c++23", "-O2", "-shared", "-fPIC", "-o", out / "frame_times.so",
                    REPOSITORY / "tools/frame_times.cpp"], check=True)
    print("world\tlevel\tbuild\tstart s\tmiddle ms\t99 % ms\t99.9 % ms\tMB\tpictures")
    for world in map(int, options.worlds.split(",")):
        for level in options.levels.split(","):
            rounds = [[play(build, world, level, out / f"run{i}") for i, build in enumerate(options.builds)]
                      for _ in range(options.rounds)]
            for i, build in enumerate(options.builds):
                middle = [statistics.median(r[i][n] for r in rounds) for n in range(6)]
                print(f"{world}\t{level}\t{build.name}\t{middle[0]:.2f}\t{middle[1]:.3f}\t{middle[2]:.3f}\t"
                      f"{middle[3]:.3f}\t{middle[4]:.0f}\t{middle[5]:.0f}", flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
