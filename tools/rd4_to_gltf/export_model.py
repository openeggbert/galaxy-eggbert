#!/usr/bin/env python3
"""Turn a .glb from rd4_to_gltf.py into one of the game's model directories.

    python3 export_model.py --glb blupi.glb --out avatars3d/blupi

The game reads (src/GalaxyEggbert/Assets/SkinnedModel.cpp):

* ``avatar.skinnedmodel.json``: the parts and the clips by name.
* ``skeleton.bin``: the bones, a parent always before its children. int32 count; an int32 parent of
  each (-1: none); each one's place in the rest pose against its parent; each one's inverse in the
  model's space. The last two are 4 x 4 matrices of float32 for row vectors.
* ``<part>.verts.bin``: 52 bytes a vertex: position, normal (float32 x 3 each), texture coordinates
  (float32 x 2), the weights of four bones (float32 x 4) and which bones (uint8 x 4).
* ``<part>.idx.bin``: three uint16 a triangle, clockwise seen from the front. (A .glb's triangles are
  counter-clockwise.)
* ``<part>.png``: the part's texture, or a small picture of its one colour.
* ``clips/<clip>.clip.bin``: float64 length in seconds; int32 count of moving bones; for each its
  int32 number, int32 count of keys, and the keys: float64 time, float32 x 10: place (3), turn (a
  quaternion x y z w), size (3).

A ``clips.txt`` beside the .glb (build_clip_library.py) is copied along with the face PNGs it lists.
"""

from __future__ import annotations

import argparse
import io
import json
import shutil
import struct
import sys
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))

import gltf  # noqa: E402

FLAT_TEXTURE_SIZE = 4
VERTEX = np.dtype([("position", "<f4", 3), ("normal", "<f4", 3), ("uv", "<f4", 2), ("weights", "<f4", 4),
                   ("bones", "u1", 4)])
assert VERTEX.itemsize == 52


# --- The skeleton ---------------------------------------------------------------------------------

def bone_order(doc: dict) -> tuple[list[int], list[int]]:
    """(nodes, parents): the skin's joints as node numbers, level by level from the roots, and for
    each the position of its parent in that order (-1: none)."""
    joints = doc["skins"][0]["joints"]
    parent_of = {child: node for node, item in enumerate(doc["nodes"]) for child in item.get("children", [])}
    order = [joint for joint in joints if parent_of.get(joint) not in joints]
    for node in order:  # grows while it is read
        order += [child for child in doc["nodes"][node].get("children", []) if child in joints]
    place = {node: number for number, node in enumerate(order)}
    return order, [place.get(parent_of.get(node), -1) for node in order]


def inverted(matrix: np.ndarray) -> np.ndarray:
    """The inverse of a 4 x 4 matrix (Gauss-Jordan elimination): zeros stay exactly zero, which
    numpy.linalg.inv does not promise."""
    work = np.hstack([matrix.astype(np.float64), np.eye(4)])
    for column in range(4):
        pivot = column + int(np.argmax(np.abs(work[column:, column])))
        if abs(work[pivot, column]) < 1e-9:
            raise ValueError("a bone's matrix cannot be inverted")
        work[[column, pivot]] = work[[pivot, column]]
        work[column] = work[column] / work[column, column]
        for row in range(4):
            if row != column:
                work[row] = work[row] - work[row, column] * work[column]
    return work[:, 4:]


def write_skeleton(doc: dict, blob: bytes, order: list[int], parents: list[int], path: Path) -> None:
    skin = doc["skins"][0]
    # The .glb's matrices are stored by columns for column vectors: the same numbers, read by rows,
    # are the matrices for row vectors.
    stored = gltf.read_accessor(doc, blob, skin["inverseBindMatrices"]).reshape(-1, 4, 4)
    inverse = [stored[skin["joints"].index(node)] for node in order]
    in_model = [inverted(m) for m in inverse]
    local = []
    for number, parent in enumerate(parents):
        if parent < 0:
            local.append(in_model[number])
        else:
            to_parent = inverted(in_model[parent])
            # Summed one after another, not by a matrix product, whose order of adding is its own.
            product = sum(in_model[number][:, k, None] * to_parent[None, k, :] for k in range(4))
            local.append(product)
    with open(path, "wb") as out:
        out.write(struct.pack("<i", len(order)))
        out.write(np.array(parents, dtype="<i4").tobytes())
        out.write(np.array(local, dtype="<f4").tobytes())
        out.write(np.array(inverse, dtype="<f4").tobytes())


# --- The parts ------------------------------------------------------------------------------------

def _linear_to_srgb(c: float) -> float:
    return c * 12.92 if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055


def part_image(doc: dict, blob: bytes, material: dict) -> Image.Image:
    pbr = material["pbrMetallicRoughness"]
    if "baseColorTexture" in pbr:
        image = doc["images"][doc["textures"][pbr["baseColorTexture"]["index"]]["source"]]
        view = doc["bufferViews"][image["bufferView"]]
        start = view.get("byteOffset", 0)
        return Image.open(io.BytesIO(blob[start:start + view["byteLength"]])).convert("RGBA")
    rgb = [round(_linear_to_srgb(c) * 255) for c in pbr.get("baseColorFactor", [1, 1, 1, 1])[:3]]
    return Image.new("RGBA", (FLAT_TEXTURE_SIZE, FLAT_TEXTURE_SIZE), (*rgb, 255))


def write_part(doc: dict, blob: bytes, mesh: dict, order: list[int], out: Path) -> dict:
    """Writes the files of one part; returns its entry of the .json."""
    name = mesh["name"]
    if len(mesh["primitives"]) != 1:
        raise SystemExit(f"part {name!r}: one material a mesh expected")
    primitive = mesh["primitives"][0]
    material = doc["materials"][primitive["material"]]
    attributes = primitive["attributes"]

    def column(key: str, width: int, default: float = 0.0) -> np.ndarray:
        if key in attributes:
            return gltf.read_accessor(doc, blob, attributes[key])
        return np.full((len(position), width), default)

    position = gltf.read_accessor(doc, blob, attributes["POSITION"])
    joints = doc["skins"][0]["joints"]
    bone_of_joint = np.array([order.index(node) for node in joints], dtype=np.uint8)
    vertices = np.zeros(len(position), dtype=VERTEX)
    vertices["position"] = position
    vertices["normal"] = column("NORMAL", 3)
    vertices["uv"] = column("TEXCOORD_0", 2)
    vertices["weights"] = column("WEIGHTS_0", 4)
    vertices["bones"] = bone_of_joint[gltf.read_accessor(doc, blob, attributes["JOINTS_0"]).astype(int)]
    (out / f"{name}.verts.bin").write_bytes(vertices.tobytes())

    triangles = gltf.read_accessor(doc, blob, primitive["indices"]).reshape(-1, 3)
    if len(position) > 65536:
        raise SystemExit(f"part {name!r}: {len(position)} vertices, 65536 at most")
    (out / f"{name}.idx.bin").write_bytes(triangles[:, [0, 2, 1]].astype("<u2").tobytes())

    image = part_image(doc, blob, material)
    image.save(out / f"{name}.png")
    print(f"{name}: {len(position)} vertices, {len(triangles)} triangles, texture {image.width}x{image.height}")
    colour = material["pbrMetallicRoughness"].get("baseColorFactor", [1.0, 1.0, 1.0, 1.0])
    return {"name": name, "vertices": f"{name}.verts.bin", "indices": f"{name}.idx.bin",
            "vertexStride": VERTEX.itemsize, "texture": f"{name}.png", "diffuseColor": [float(c) for c in colour]}


# --- The clips ------------------------------------------------------------------------------------

REST = {"translation": (0, 0, 0), "rotation": (0, 0, 0, 1), "scale": (1, 1, 1)}


def write_clip(doc: dict, blob: bytes, animation: dict, order: list[int], out: Path) -> dict:
    """Writes one clip; returns its entry of the .json."""
    name = animation["name"]
    moving: dict[int, dict[str, np.ndarray]] = {}  # by node, in the order the .glb names them
    length = 0.0
    for channel in animation["channels"]:
        node, path = channel["target"]["node"], channel["target"]["path"]
        if node not in order:
            continue
        sampler = animation["samplers"][channel["sampler"]]
        times = gltf.read_accessor(doc, blob, sampler["input"])
        track = moving.setdefault(node, {"times": times})
        if not np.array_equal(track["times"], times):
            raise SystemExit(f"clip {name!r}: a bone's place, turn and size have keys at different times")
        track[path] = gltf.read_accessor(doc, blob, sampler["output"])
        length = max(length, float(times.max()))
    with open(out / "clips" / f"{name}.clip.bin", "wb") as file:
        file.write(struct.pack("<di", length, len(moving)))
        for node, track in moving.items():
            count = len(track["times"])
            keys = np.zeros(count, dtype=[("time", "<f8"), ("pose", "<f4", 10)])
            keys["time"] = track["times"]
            keys["pose"] = np.hstack([track.get(path, np.tile(rest, (count, 1))) for path, rest in REST.items()])
            file.write(struct.pack("<ii", order.index(node), count))
            file.write(keys.tobytes())
    return {"name": name, "clip": f"clips/{name}.clip.bin"}


def export(glb: Path, out: Path) -> None:
    """Writes the model directory ``out`` from ``glb``."""
    doc, blob = gltf.read_glb(glb)
    names = [mesh["name"] for mesh in doc["meshes"]]
    if len(set(names)) != len(names):
        raise SystemExit(f"{glb}: two parts have the same name")
    order, parents = bone_order(doc)
    (out / "clips").mkdir(parents=True, exist_ok=True)
    write_skeleton(doc, blob, order, parents, out / "skeleton.bin")
    manifest = {"skeleton": "skeleton.bin",
                "parts": [write_part(doc, blob, mesh, order, out) for mesh in doc["meshes"]],
                "animations": [write_clip(doc, blob, animation, order, out)
                               for animation in doc.get("animations", [])]}
    (out / "avatar.skinnedmodel.json").write_text(json.dumps(manifest, indent=2))
    print(f"{out}: {len(order)} bones, {len(names)} parts, {len(manifest['animations'])} clips")


def tone_parts(directory: Path, gain: float, lift: float) -> None:
    """Every part texture of an exported model directory toned: texel c (0..1) -> gain * c + lift / 255
    (a vehicle's tone against Blupi's sprites, calibrate_vehicle_tone.py)."""
    manifest = json.loads((directory / "avatar.skinnedmodel.json").read_text())
    for part in manifest["parts"]:
        path = directory / part["texture"]
        image = Image.open(path)
        rgb = np.asarray(image.convert("RGB")).astype(np.float64)
        toned = np.clip(gain * rgb + lift, 0, 255).round().astype(np.uint8)
        out = Image.fromarray(toned, "RGB")
        if image.mode == "RGBA":
            out.putalpha(image.getchannel("A"))
        out.save(path)


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--glb", required=True, type=Path)
    ap.add_argument("--out", required=True, type=Path, help="model directory to write")
    ap.add_argument("--tone", help="A,B: every part texel c becomes A * c + B / 255 (a vehicle's tone, "
                                   "calibrate_vehicle_tone.py)")
    args = ap.parse_args(argv)

    export(args.glb, args.out)
    if args.tone:
        gain, lift = (float(v) for v in args.tone.split(","))
        tone_parts(args.out, gain, lift)
        print(f"parts toned {gain:g}, {lift:g}")
    clips = args.glb.parent / "clips.txt"
    if clips.exists():
        shutil.copyfile(clips, args.out / "clips.txt")
        for line in clips.read_text().splitlines():
            if line.startswith("face "):
                shutil.copyfile(args.glb.parent / line.split()[1], args.out / line.split()[1])
        print("clips.txt and its faces copied")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
