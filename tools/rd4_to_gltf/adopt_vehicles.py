#!/usr/bin/env python3
"""The vehicles Blupi rides, with their forms and textures as rd4-to-gltf converts them.

``build_clip_library.py`` makes a vehicle's bones and clips and gives each part one plain colour.
This script changes the parts alone: ``skeleton.bin`` and the clips stay byte for byte, so nothing
moves otherwise than before. It is ``adopt_glb.py`` for ``avatars3d/blupi/vehicles``; how textures,
bump, reflection and tone get into a model is described there.

    python3 tools/rd4_to_gltf/adopt_vehicles.py --converter ../rd4-to-gltf/build/rd4-to-gltf \\
        --originals ../speedyblupi-data/originals/Blupi --sheet Content/icons/blupi.png \\
        --list tools/rd4_to_gltf/adopted_vehicles.txt --work build-probe/vehicles \\
        --blupi avatars3d/blupi --install

A bone of a vehicle is one object of its scenes, in the order in which the scenes of the list name
them (``scene_parts``). In the pose the model is stored in, the bone's matrix takes the object's own
space to the model's. The same object of rd4-to-gltf's file is therefore put into the object's own
space first and then through the bone.

Without ``--install`` the models are made in ``--work`` only and a tone is fitted to each; the last
line printed for a vehicle is what belongs into the list. ``<work>/<vehicle>/compare.png`` shows
some of Blupi's sprites with the vehicle, below them the present model and the new one. A vehicle is
not installed when it covers its sprites worse than the present one.
"""

from __future__ import annotations

import argparse
import json
import shutil
import subprocess
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))

import adopt_glb as ag  # noqa: E402
import build_clip_library as bcl  # noqa: E402
import calibrate_tone  # noqa: E402
import export_model  # noqa: E402
import lower_spheres  # noqa: E402
import rd4  # noqa: E402
import rd4_to_gltf as conv  # noqa: E402
import render_model  # noqa: E402
import scene as sc  # noqa: E402
import shading  # noqa: E402
import verify_sprites as vs  # noqa: E402

BASE_SCENE = "marche-profil.rd4"  # as build_clip_library.py: its game camera drew the sprites
SCALE = 0.05
ICON = 60                         # pixels, and ten icons a row
BOX_TOLERANCE = 0.03              # metres that a part's box may differ from the present one's


@dataclass
class Vehicle:
    name: str
    scenes: list[str]
    tone: tuple[float, float] | None


def read_list(path: Path) -> list[Vehicle]:
    """The file's head describes it."""
    vehicles = []
    for line in path.read_text().splitlines():
        fields = line.split("#", 1)[0].split()
        if fields:
            options = dict(f.split("=", 1) for f in fields[1:])
            tone = tuple(float(v) for v in options["tone"].split(",")) if "tone" in options else None
            vehicles.append(Vehicle(fields[0], options["scenes"].split(","), tone))
    return vehicles


def read_base(originals: Path) -> conv.Converter:
    return conv.Converter(sc.read_scene(rd4.parse_file(originals / BASE_SCENE)), "BLUPI", SCALE, [])


# --- The parts ------------------------------------------------------------------------------------

def scene_parts(scene: sc.Scene, base: conv.Converter) -> dict[str, np.ndarray]:
    """{path name: the object's own space to the scene's} of every object that is not Blupi's body."""
    c = conv.Converter(scene, bcl.body_parent(scene).name, SCALE, [])
    c.names[0] = base.names[0]
    bcl.match_names(base, c)
    frames = bcl.vehicle_frames(c, set(base.names), bcl.object_names(scene), scene.begin, None)
    return {name: frame for name, (frame, _object) in frames.items()}


def node_names(glb: ag.Glb) -> dict[str, int]:
    """{path name as build_clip_library.object_names gives it: the node with the mesh}. An object
    with children has its mesh in a child of its own, named after it with " mesh"."""
    names: dict[str, int] = {}

    def walk(node: int, prefix: str) -> None:
        seen: dict[str, int] = {}
        for child in glb.nodes[node].get("children", []):
            own = glb.nodes[child].get("name", "object")
            if own == glb.nodes[node].get("name", "") + " mesh":
                names[prefix.rstrip("/")] = child
                continue
            path = prefix + own
            count = seen.get(path, 0)
            seen[path] = count + 1
            path += f".{count:03d}" if count else ""
            if "mesh" in glb.nodes[child]:
                names[path] = child
            walk(child, path + "/")
    walk(glb.universe, "")
    return names


def converted(args, scene: str) -> ag.Glb:
    path = (args.work / "scenes" / scene).with_suffix(".glb")
    if not path.exists():
        path.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(args.converter), *ag.DETAIL, str(args.originals / scene), str(path)], check=True)
    return ag.Glb(path)


def pieces_of(glb: ag.Glb, node: int, frame: np.ndarray, bone: int) -> list[ag.Piece]:
    """A node's primitives in the model's space, ``frame`` taking the node's own space there."""
    out = []
    mesh = glb.nodes[node]["mesh"]
    for number, primitive in enumerate(glb.doc["meshes"][mesh]["primitives"]):
        attributes = primitive["attributes"]
        positions = glb.accessor(attributes["POSITION"]).astype(float) @ frame[:3, :3].T + frame[:3, 3]
        normals = glb.accessor(attributes["NORMAL"]).astype(float) @ np.linalg.inv(frame[:3, :3])
        normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-12)
        triangles = glb.accessor(primitive["indices"]).reshape(-1, 3).astype(np.int64)
        if np.linalg.det(frame[:3, :3]) < 0:
            triangles = triangles[:, ::-1]
        surface = glb.surface(primitive["material"])
        coordinates = attributes.get(f"TEXCOORD_{glb.texcoord_set(primitive['material'])}")
        plain = surface.image is None and surface.bump is None
        uv = None if coordinates is None or plain else glb.accessor(coordinates).astype(float)
        if surface.two_sided and not ag.closed(positions, triangles):  # the game draws front faces only
            triangles = np.concatenate([triangles, triangles[:, ::-1] + len(positions)])
            positions, normals = np.concatenate([positions] * 2), np.concatenate([normals, -normals])
            uv = np.concatenate([uv, uv]) if uv is not None else None
        out.append(ag.Piece(positions, normals, triangles, bone, surface, uv, (id(glb), mesh, number)))
    return out


def present_boxes(folder: Path) -> tuple[list[np.ndarray], dict[int, tuple[np.ndarray, np.ndarray]]]:
    """(each bone's matrix in the stored pose, {bone: its present vertices' least and greatest corner})."""
    _parents, _rest, inverse, parts, _manifest = render_model.load(folder)
    owner = np.concatenate([p["j"][:, 0] for p in parts])
    points = np.concatenate([p["pos"] for p in parts])
    boxes = {int(b): (points[owner == b].min(0), points[owner == b].max(0)) for b in np.unique(owner)}
    return [np.linalg.inv(m).T for m in inverse], boxes


def read_pieces(vehicle: Vehicle, args, base: conv.Converter):
    """(pieces, the .glb files they are from, notes): every bone's object as rd4-to-gltf reads it."""
    bones, boxes = present_boxes(args.blupi / "vehicles" / vehicle.name)
    sources: dict[str, tuple[ag.Glb, int, np.ndarray]] = {}
    glbs = []
    for name in vehicle.scenes:
        scene = sc.read_scene(rd4.parse_file(args.originals / name))
        glb = converted(args, name)
        glbs.append(glb)
        nodes, places = node_names(glb), glb.world(0.0)
        for part, own in scene_parts(scene, base).items():
            if part not in sources:
                node = nodes.get(part)
                to_own = None if node is None else np.linalg.inv(own) @ places[node]
                # The stored pose is a proper turn: a mirrored object is mirrored inside its bone.
                if node is not None and np.linalg.det(conv.RD_TO_GLTF @ own[:3, :3]) < 0:
                    to_own = np.diag([-1.0, 1.0, 1.0, 1.0]) @ to_own
                sources[part] = (glb, node, to_own)
    if len(sources) != len(bones) - 1:
        raise ValueError(f"{vehicle.name}: {len(sources)} objects in its scenes, {len(bones) - 1} bones")
    pieces, notes = [], []
    for bone, (part, (glb, node, to_own)) in enumerate(sources.items(), 1):
        if node is None:
            if bone in boxes:
                raise ValueError(f"{vehicle.name}: {part} is not in rd4-to-gltf's file")
            continue
        made = pieces_of(glb, node, bones[bone] @ to_own, bone - 1)
        points = np.concatenate([p.positions for p in made])
        if bone not in boxes:
            notes.append(f"{part}: new, the present model shows nothing of it")
        elif (off := max(np.abs(points.min(0) - boxes[bone][0]).max(),
                         np.abs(points.max(0) - boxes[bone][1]).max())) > BOX_TOLERANCE:
            notes.append(f"{part}: its box differs by {off:.3f} m from the present one")
        pieces += made
    return pieces, glbs, notes


def build(vehicle: Vehicle, args, base: conv.Converter, tone) -> tuple[Path, list[str]]:
    """Makes the vehicle's folder in ``--work``."""
    present, folder = args.blupi / "vehicles" / vehicle.name, args.work / vehicle.name / "model"
    pieces, glbs, notes = read_pieces(vehicle, args, base)
    surroundings = np.array(glbs[0].scene.get("environment", (1, 1, 1)), dtype=float)
    shading.TONE = tone
    shading.TEXTURE_RECOLOUR = {}
    regions = {}
    for glb in glbs:
        regions |= ag.make_regions(glb, [p for p in pieces if p.source[0] == id(glb)], surroundings,
                                   lambda c, _t: c, with_grain=True)
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    # The bones and the clip written here only number the bones; the present ones take their place.
    still = [np.eye(4) for _ in range(max(p.joint for p in pieces) + 1)]
    ag.write_glb(folder.parent / "model.glb", vehicle.name, pieces, still, [[m] for m in still], regions,
                 shading.apply_tone, lambda s: shading.apply_tone(ag.finished(s.colour, s, surroundings)))
    export_model.export(folder.parent / "model.glb", folder)
    shutil.rmtree(folder / "clips")
    shutil.copytree(present / "clips", folder / "clips")
    shutil.copyfile(present / "skeleton.bin", folder / "skeleton.bin")
    manifest = json.loads((folder / "avatar.skinnedmodel.json").read_text())
    manifest["animations"] = json.loads((present / "avatar.skinnedmodel.json").read_text())["animations"]
    (folder / "avatar.skinnedmodel.json").write_text(json.dumps(manifest, indent=2))
    lower_spheres.lower_spheres(folder)
    return folder, notes


# --- Comparing with Blupi's sprites ---------------------------------------------------------------

class Model:
    """A model folder, posed."""

    def __init__(self, folder: Path):
        self.folder = folder
        self.parents, self.rest, self.inverse, self.parts, self.manifest = render_model.load(folder)

    def meshes(self, clip: str, seconds: float, back: np.ndarray) -> list:
        """What the game draws of it, seen against ``back``: front faces only."""
        bones = render_model.pose(self.folder, self.parents, self.rest, self.inverse, self.manifest, clip, seconds)
        out = []
        for part in self.parts:
            p, n = render_model.skin(part, bones)
            t = part["tri"][:, [0, 2, 1]]
            t = t[np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]]) @ back > 0]
            if len(t):
                out.append((p, n, t, np.ones(3), part["uv"], part["tex"]))
        return out


class Sprites:
    """Blupi's sheet and the camera that drew it."""

    def __init__(self, args, base: conv.Converter):
        self.sheet = np.asarray(Image.open(args.sheet).convert("RGBA")).astype(float)
        self.clips = bcl.controller_clips(args.controller)
        self.blupi = Model(args.blupi)
        # Blupi's lowest point stands at height 0 (rd4_to_gltf.Converter.write), which the present
        # model's first bone tells: where the scene puts it, and where it is.
        camera = vs.Camera(base.scene, "Jeu", {"rd_to_gltf": conv.RD_TO_GLTF, "scale": SCALE, "offset": np.zeros(3)})
        begin = base.scene.begin
        root = base.rd_frames(begin)[0][0]
        body = np.linalg.inv(self.blupi.inverse[0]).T[:3, 3]
        self.pos, self.right, self.up, self.back = camera.frame(begin)
        offset = body - conv.RD_TO_GLTF @ (root[:3, 3] * SCALE)
        self.pos = self.pos + offset
        self.light = camera.light(begin)
        self.light.light = self.light.light + (offset if self.light.point else 0)
        self.scale = camera.zoom * ICON / camera.frame_height / SCALE

    def draw(self, meshes: list):
        colour, cover = vs.render(meshes, self.pos, self.right, self.up, self.back, self.scale * 3, ICON * 3,
                                  self.light, 3)
        return vs.downsample(colour, cover, 3)

    def frames(self, vehicle: str) -> list[tuple[str, int, int]]:
        """(clip, its frame, icon), each icon once."""
        seen: dict[int, tuple[str, int, int]] = {}
        for clip in bcl.VEHICLES[vehicle]:
            for k, icon in enumerate(self.clips[clip]):
                if icon >= 0:
                    seen.setdefault(icon, (clip, k, icon))
        return list(seen.values())

    def icon(self, number: int) -> tuple[np.ndarray, np.ndarray]:
        row, column = divmod(number, 10)
        cell = self.sheet[row * ICON:(row + 1) * ICON, column * ICON:(column + 1) * ICON]
        return cell[..., :3] / 255.0, cell[..., 3] > 127


@dataclass
class RideFit(ag.Fit):
    """How a vehicle with Blupi on it matches the sprites; the colours are compared where only the
    vehicle is."""
    seen: tuple[np.ndarray, np.ndarray]  # (sprite, model)

    def pixels(self) -> tuple[np.ndarray, np.ndarray]:
        return self.seen


def compare(vehicle: str, folder: Path, sprites: Sprites) -> RideFit:
    model = Model(folder)
    pictures, seen, ious = [], [], []
    for clip, k, icon in sprites.frames(vehicle):
        sprite, inside = sprites.icon(icon)
        body = sprites.blupi.meshes(clip, k / 20.0, sprites.back)
        ride = model.meshes(clip, k / 20.0, sprites.back)
        colour, cover = sprites.draw(body + ride)
        both = cover > 0.5
        ious.append(float(vs.iou(both, inside)))
        pictures.append((sprite, inside, colour, both))
        rc, rm = sprites.draw(ride)
        only = (rm > 0.9) & (sprites.draw(body)[1] < 0.1) & inside
        seen.append((sprite[only], rc[only]))
    a, b = (np.clip(np.concatenate(side), 0, 1) * 255 for side in zip(*seen))
    return RideFit(pictures, ious, float(np.abs(a - b).mean()), calibrate_tone.error(a, b), (a, b))


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--converter", required=True, type=Path, help="the program rd4-to-gltf")
    ap.add_argument("--originals", required=True, type=Path, help="directory of Blupi's scenes")
    ap.add_argument("--sheet", required=True, type=Path, help="blupi.png")
    ap.add_argument("--controller", type=Path, default=Path("src/GalaxyEggbert/Game/BlupiController.cpp"))
    ap.add_argument("--list", required=True, type=Path)
    ap.add_argument("--work", required=True, type=Path, help="scratch directory: scenes, models, comparisons")
    ap.add_argument("--blupi", required=True, type=Path, help="avatars3d/blupi")
    ap.add_argument("--only", help="comma-separated vehicles of the list")
    ap.add_argument("--install", action="store_true", help="put the models into --blupi, toned as the list says")
    args = ap.parse_args(argv)

    base = read_base(args.originals)
    sprites = Sprites(args, base)
    refused = 0
    for vehicle in read_list(args.list):
        if args.only and vehicle.name not in args.only.split(","):
            continue
        present = args.blupi / "vehicles" / vehicle.name
        before = compare(vehicle.name, present, sprites)
        tone = vehicle.tone if args.install else None
        folder, notes = build(vehicle, args, base, tone)
        after = compare(vehicle.name, folder, sprites)
        if not args.install:
            sprite, model = after.pixels()
            gain, lift = calibrate_tone.fit(sprite, model)
            if after.spread - calibrate_tone.error(sprite, np.clip(gain * model + lift, 0, 255)) >= ag.TONE_GAIN:
                tone = (round(gain, 2), round(lift))
                folder, notes = build(vehicle, args, base, tone)
                after = compare(vehicle.name, folder, sprites)
        shown = sorted({round(k) for k in np.linspace(0, len(before.pictures) - 1, 8)})
        ag.sheet_of([[fit.pictures[k] for k in shown] for fit in (before, after)]).save(
            args.work / vehicle.name / "compare.png")
        print(f"{vehicle.name:8s} IoU {before.iou:.3f} -> {after.iou:.3f}"
              f"  colour {before.error:.1f} -> {after.error:.1f}"
              f"  spread {before.spread:.1f} -> {after.spread:.1f}"
              f"  triangles {ag.triangles_of(present)} -> {ag.triangles_of(folder)}")
        for note in notes:
            print(f"  {note}")
        print(f"{vehicle.name} scenes={','.join(vehicle.scenes)}"
              + (f" tone={tone[0]:g},{tone[1]:g}" if tone else ""), flush=True)
        if after.iou < before.iou - ag.WORSE:
            print("  not to be taken: covers its sprites worse")
            refused += 1
        elif args.install:
            ag.install(folder, present)
    return 1 if refused and args.install else 0


if __name__ == "__main__":
    raise SystemExit(main())
