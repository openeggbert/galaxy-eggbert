#!/usr/bin/env python3
"""Compares pictures of two builds, pixel by pixel.

    compare_pictures.py <expected folder or PNG> <actual folder or PNG> [--out FOLDER] [--allow N]

For each pair of PNGs of the same name: the mean and root mean square error (0 to 255), the
structural similarity (1: the same), how many pixels differ and by how much at most. With --out, a
picture of the differences for each pair that has some (black: none, brighter: more), and
index.html with all of them. Returns 1 when any picture differs in more than N pixels (0), is
missing or has another size. Needs Python's numpy and Pillow.
"""

import argparse
import html
import pathlib
import sys

import numpy as np
from PIL import Image


def load(path):
    return np.asarray(Image.open(path).convert("RGBA"), dtype=np.float64)


def similarity(a, b):
    """SSIM of the brightness, in windows of 8 x 8."""
    weights = np.array([0.299, 0.587, 0.114])
    a, b = a[..., :3] @ weights, b[..., :3] @ weights

    def mean(values):
        total = np.pad(values.cumsum(0).cumsum(1), ((1, 0), (1, 0)))
        return (total[8:, 8:] - total[:-8, 8:] - total[8:, :-8] + total[:-8, :-8]) / 64.0

    ma, mb = mean(a), mean(b)
    va, vb, both = mean(a * a) - ma * ma, mean(b * b) - mb * mb, mean(a * b) - ma * mb
    c1, c2 = (0.01 * 255) ** 2, (0.03 * 255) ** 2
    return float((((2 * ma * mb + c1) * (2 * both + c2)) / ((ma**2 + mb**2 + c1) * (va + vb + c2))).mean())


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("expected", type=pathlib.Path)
    parser.add_argument("actual", type=pathlib.Path)
    parser.add_argument("--out", type=pathlib.Path)
    parser.add_argument("--allow", type=int, default=0, help="pixels that may differ in a picture")
    options = parser.parse_args()

    if options.expected.is_dir():
        pairs = [(p, options.actual / p.name) for p in sorted(options.expected.glob("*.png"))]
    else:
        pairs = [(options.expected, options.actual)]
    if not pairs:
        print(f"no PNG files in {options.expected}")
        return 1

    bad, rows = 0, []
    if options.out:
        options.out.mkdir(parents=True, exist_ok=True)
    for expected, actual in pairs:
        if not actual.exists():
            print(f"FAIL {expected.name}: missing")
            bad += 1
            continue
        a, b = load(expected), load(actual)
        if a.shape != b.shape:
            print(f"FAIL {expected.name}: {b.shape[1]}x{b.shape[0]} instead of {a.shape[1]}x{a.shape[0]}")
            bad += 1
            continue
        difference = np.abs(a - b)
        worst = difference.max(axis=2)
        changed = int((worst > 0).sum())
        good = changed <= options.allow
        bad += not good
        text = (f"mean {difference.mean():.4f}  rms {np.sqrt((difference ** 2).mean()):.4f}  "
                f"ssim {similarity(a, b):.6f}  pixels {changed} ({100 * changed / worst.size:.3f} %)  "
                f"over 8: {int((worst > 8).sum())}  most {int(worst.max())}")
        print(f"{'PASS' if good else 'FAIL'} {expected.name}: {text}")
        if options.out:
            heat = ""
            if changed:
                heat = f"difference-{expected.stem}.png"
                bright = np.where(worst > 0, 55 + np.minimum(worst * 8, 200), 0).astype(np.uint8)
                Image.fromarray(bright).save(options.out / heat)
            rows.append((expected, actual, heat, "PASS" if good else "FAIL", text))
    if options.out:
        cell = lambda path: f'<td><img src="{html.escape(str(path))}" width="400"></td>' if path else "<td>no difference</td>"
        (options.out / "index.html").write_text(
            "<!DOCTYPE html><meta charset=utf-8><title>Picture comparison</title><table>"
            "<tr><th>expected<th>actual<th>difference<th>result"
            + "".join(f"<tr>{cell(e.resolve())}{cell(a.resolve())}{cell(h)}<td>{r}: {html.escape(e.name)}<br>{t}"
                      for e, a, h, r, t in rows) + "</table>", encoding="utf-8")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
