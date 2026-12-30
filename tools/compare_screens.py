#!/usr/bin/env python3
"""Goes through the same screens in two builds of the game and compares the pictures.

    compare_screens.py <expected build> <actual build> [steps ...] [options]

For what tools/compare_builds.py does not reach: the menus, the HUD, the pause, the editor, other window
sizes. The steps (tools/screens/ when none are named) are keys, clicks and "shot <name>", as for
tools/qa_live.sh; a line "# game: --mission 11" gives the game's own arguments. Both games run in a
virtual screen, silent, in a folder of their own, with the same random numbers and a clock that goes on
by one picture's time a picture (tools/scripted_player.cpp), so that they show the same moment. The
pictures are what the window holds, black stripes included.

    --level NAME    the 3D effects: 0, low, medium, high or ultra (as the steps and the settings say)
    --size WxH      the window's size (800x480)
    --settings F    a savedata.txt to start with
    --out FOLDER    build-probe/screens
    --jobs N        at a time (4)
    --allow N       pixels a picture may differ in, each by at most 1 of 255 (0)

A line "# ignore: x,y,w,h" in the steps names a part of the pictures not compared, in the 800x480 picture's
places: the time a build was made, in the main menu. A line "# desktop: 1280x720" gives the steps a screen
of that size with a window manager (tools/small_window_manager.cpp), which going to the whole screen needs.

Returns 1 when anything differs. GALAXY_GRAPHICS=gl33 or gles3 chooses the OpenGL; both builds must use
the same kind.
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


def play(build, steps, folder, options):
    shutil.rmtree(folder, ignore_errors=True)
    folder.mkdir(parents=True)
    os.link(build / "GalaxyEggbert", folder / "GalaxyEggbert")
    for name in ("Content", "avatars3d", "textures3d", "worlds3d"):
        (folder / name).symlink_to(REPOSITORY / name)
    if options.settings:
        shutil.copy(options.settings, folder / "savedata.txt")
    script = steps.read_text()
    if options.size != (800, 480):
        script = "resize %d %d\n" % options.size + script
    (folder / "steps.txt").write_text(script)
    arguments = " ".join(re.findall(r"^#\s*game:\s*(.*)$", script, re.MULTILINE)).split()
    environment = dict(os.environ, GALAXY_USER_DIR=str(folder), SDL_AUDIODRIVER="dummy", SDL_VIDEODRIVER="x11",
                       SCRIPT_STEPS=str(folder / "steps.txt"), SCRIPT_SHOTS=str(folder),
                       LC_ALL="C.UTF-8", LANG="C.UTF-8", LANGUAGE="")
    environment.pop("WAYLAND_DISPLAY", None)
    if options.level is not None:
        environment["GALAXY_EFFECTS"] = options.level
    preload = f"{options.out}/fixed_random_device.so {options.out}/scripted_player.so"
    screen, manager = "2600x1500", ""
    if desktop := re.search(r"^#\s*desktop:\s*(\d+x\d+)", script, re.MULTILINE):
        screen, manager = desktop[1], f'"{options.out}/small_window_manager" > window_manager.log 2>&1 & sleep 0.5; '
    # The window manager ends with the screen.
    start = manager + 'LD_PRELOAD="$0" exec ./GalaxyEggbert "$@"'
    with open(folder / "game.log", "w") as log:
        try:
            code = subprocess.run(["xvfb-run", "-a", "-s", f"-screen 0 {screen}x24", "bash", "-c", start, preload,
                                   *arguments], cwd=folder, env=environment, stdout=log,
                                  stderr=subprocess.STDOUT, timeout=options.timeout).returncode
        except subprocess.TimeoutExpired:
            code = "timeout"
    for name in ("Content", "avatars3d", "textures3d", "worlds3d", "GalaxyEggbert"):
        (folder / name).unlink(missing_ok=True)
    return code


def compared(shape, steps):
    """Which pixels are compared: all but the ignored parts, moved to where the window shows them."""
    height, width = shape[:2]
    scale = min(width / 800, height / 480)
    left, top = (width - 800 * scale) / 2, (height - 480 * scale) / 2
    mask = np.ones((height, width), dtype=bool)
    for part in re.findall(r"^#\s*ignore:\s*(.*)$", steps, re.MULTILINE):
        x, y, w, h = map(int, part.split(","))
        mask[int(top + y * scale):int(np.ceil(top + (y + h) * scale)),
             int(left + x * scale):int(np.ceil(left + (x + w) * scale))] = False
    return mask


def compare(steps, options):
    folders = [options.out / options.name / steps.stem / side for side in ("expected", "actual")]
    codes = [play(build, steps, folder, options)
             for build, folder in zip((options.expected, options.actual), folders)]
    problems = [] if codes == [0, 0] else [f"exit codes {codes[0]} and {codes[1]}"]
    names = [{p.name for p in folder.glob("*.ppm")} for folder in folders]
    wanted = set(re.findall(r"^shot\s+(\S+)", steps.read_text(), re.MULTILINE))
    if names[0] != names[1] or {n[:-4] for n in names[0]} != wanted:
        problems.append(f"{len(names[0])} and {len(names[1])} of {len(wanted)} pictures")
    allowed = 0
    for name in sorted(names[0] & names[1]):
        a, b = (np.asarray(Image.open(folder / name), dtype=np.int16) for folder in folders)
        if a.shape != b.shape:
            problems.append(f"{name[:-4]}: {a.shape[1]}x{a.shape[0]} and {b.shape[1]}x{b.shape[0]}")
        else:
            changed = (a != b).any(axis=2) & compared(a.shape, steps.read_text())
            count, by = int(changed.sum()), int(np.abs(a - b).max(axis=2)[changed].max(initial=0))
            if count and count <= options.allow and by <= 1:
                allowed += 1
            elif count:
                ys, xs = np.nonzero(changed)
                problems.append(f"{name[:-4]}: {count} pixels by at most {by}, in "
                                f"{xs.min()},{ys.min()} to {xs.max()},{ys.max()}")
        for folder in folders: # smaller files
            Image.open(folder / name).save((folder / name).with_suffix(".png"))
            (folder / name).unlink()
    summary = f"{len(names[0])} pictures" + (f", {allowed} within the allowance" if allowed else "")
    return steps.stem, "FAIL" if problems else "PASS", summary, "; ".join(problems)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("expected", type=lambda p: pathlib.Path(p).resolve())
    parser.add_argument("actual", type=lambda p: pathlib.Path(p).resolve())
    parser.add_argument("steps", nargs="*", type=lambda p: pathlib.Path(p).resolve())
    parser.add_argument("--level")
    parser.add_argument("--size", type=lambda s: tuple(map(int, s.split("x"))), default=(800, 480))
    parser.add_argument("--settings", type=pathlib.Path)
    parser.add_argument("--out", type=lambda p: pathlib.Path(p).resolve(), default=REPOSITORY / "build-probe/screens")
    parser.add_argument("--jobs", type=int, default=4)
    parser.add_argument("--allow", type=int, default=0)
    parser.add_argument("--timeout", type=int, default=1200)
    options = parser.parse_intermixed_args()
    options.name = "%s-%dx%d" % (options.level or "default", *options.size)
    options.out.mkdir(parents=True, exist_ok=True)
    for source, more in (("fixed_random_device", []), ("scripted_player", ["-lX11", "-lXtst"])):
        subprocess.run(["c++", "-std=c++23", "-shared", "-fPIC", "-o", options.out / f"{source}.so",
                        REPOSITORY / f"tools/{source}.cpp", *more], check=True)
    subprocess.run(["c++", "-std=c++23", "-o", options.out / "small_window_manager",
                    REPOSITORY / "tools/small_window_manager.cpp", "-lX11"], check=True)
    steps = options.steps or sorted((REPOSITORY / "tools/screens").glob("*.txt"))
    failed = 0
    with concurrent.futures.ThreadPoolExecutor(options.jobs) as pool:
        for row in pool.map(lambda s: compare(s, options), steps):
            print("\t".join(row), flush=True)
            failed += row[1] != "PASS"
    print(f"{len(steps) - failed} of {len(steps)} the same")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
