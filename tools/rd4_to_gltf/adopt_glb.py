#!/usr/bin/env python3
"""Object models from the scenes as rd4-to-gltf converts them (the separate C++ project beside this
repository), in place of the geometry of this folder's own converter.

rd4-to-gltf reads more of a Ray Dream scene than ``rd4_to_gltf.py``: painted regions and labels,
procedural patterns, bump, reflections, texts, open sections and envelopes. What it does not know is
the game: which icon shows which frame, the sprite's space, the tone. The model folder's ``icons.txt``
(build_object_library.py's matching) says that, and the model is placed and timed exactly as
``build_object_library.build_model`` does it.

    python3 tools/rd4_to_gltf/adopt_glb.py --converter ../rd4-to-gltf/build/rd4-to-gltf \\
        --originals ../speedyblupi-data/originals --sheets Content/icons \\
        --objects tools/rd4_to_gltf/objects.txt --work build-probe/adopt --out avatars3d/objects \\
        --try fan,bird

``--try`` makes the models of the named objects of objects.txt (``all``: every one) into ``--work``
alone, fits their tone and prints what would keep them out. With ``--adopted
tools/rd4_to_gltf/adopted.txt`` in its place it makes the objects of that list (each with its tone;
``--only a,b`` some of them) and puts them into ``--out``. Run it after ``export_objects.py``, which
writes every model anew.

An object is a line of objects.txt with all its scenes: they are the frames of one moving thing (the
tentacle's seventeen), so they are taken together and share one tone. Each model is drawn beside its
sprite and the folder's present model with the same light (``<work>/<model>/compare.png``: sprite,
before, after); its silhouette and colour error are printed. An object is not put into ``--out`` when
one of its models

* covers its sprite worse than the present one (``WORSE``; the angel: rd4-to-gltf reads that its
  scene turns, icons.txt turns it as well);
* has files made from the present geometry: a sign's decals, the saw's upper half.

What Blupi can walk through does not depend on the models: ``solid.txt`` in ``--out`` says it.

The offset of a sprite from its render (objects.txt's ``shift=``) made up for the present geometry
too, and is measured again.

What the game's models cannot hold is put into their colours, because the game draws opaque parts
with one texture each and no normal maps:

* a mirror's ``reflection`` mixes the scene's surroundings into the colour, as Ray Dream does;
* ``glow`` is added to it;
* bump is drawn into the texture as light and shade from above, in front;
* every texture region a part uses is cut out (repeated or mirrored as often as the part does),
  brought to ``DENSITIES`` texels a block and packed into one picture a model, so that a model of
  sixty materials is one textured part and one part a plain colour.
"""

from __future__ import annotations

import argparse
import io
import json
import math
import re
import shutil
import subprocess
import sys
from dataclasses import dataclass, replace
from pathlib import Path

import numpy as np
from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))

import build_object_library as bol  # noqa: E402
import calibrate_tone  # noqa: E402
import export_model  # noqa: E402
import gltf  # noqa: E402
import lower_spheres  # noqa: E402
import rd4  # noqa: E402
import rd4_to_gltf  # noqa: E402
import render_model  # noqa: E402
import scene as sc  # noqa: E402
import shading  # noqa: E402
import survey  # noqa: E402
import top_texture  # noqa: E402
import verify_sprites as vs  # noqa: E402

# rd4-to-gltf's level of detail: as this folder's own primitives and free forms (primitives.py,
# freeform_mesh.py). Coarser ones show close to: the skateboard's edges, its wheels.
DETAIL = ["--segments", "32", "--path-steps", "16", "--section-steps", "8", "--tolerance", "0.0002",
          "--texture-size", "1024", "--no-lights", "--quiet"]
TEXTURE_SIZE = int(DETAIL[DETAIL.index("--texture-size") + 1])
DENSITIES = (512, 384, 256, 160)  # texels a block of a computed pattern: the first that fits MOST_TEXELS
MOST_TEXELS = 8 << 20   # of a model's picture: as many as the house had in version 0.6.0
MOST_REGION = 4096 - 8  # texels: with its padding as wide as the widest picture
SPRITE_DENSITY = 64     # pixels a block in the original's sprites
MOST_ATLAS = 4096
PADDING = 4             # texels around a region, its edge repeated: smaller versions do not bleed
BUMP_LIGHT = np.array([-0.35, 0.55, 0.76])  # right, up, toward the viewer: as the sprites are lit
REPEAT, MIRRORED = 10497, 33648
WORSE = 0.01            # of the silhouette's IoU
TONE_GAIN = 3.0         # a tone that makes the colour error smaller by less is not worth having
FROM_GEOMETRY = ("decals.txt", "upper-half.json")


# --- Reading a scene's .glb -----------------------------------------------------------------------

@dataclass
class Surface:
    """A material as the game can show it."""
    colour: np.ndarray                 # sRGB 0..1
    image: int | None = None           # the base picture, and how it goes on past its edge
    wrap: tuple[int, int] = (REPEAT, REPEAT)
    bump: int | None = None
    bump_wrap: tuple[int, int] = (REPEAT, REPEAT)
    alpha: float = 1.0
    glow: np.ndarray | None = None
    highlight: float = 0.5
    shininess: float = 0.5
    reflection: float = 0.0
    two_sided: bool = False


def quaternion_matrix(q) -> np.ndarray:
    return render_model._quat_matrix(q)[:3, :3].T  # noqa: SLF001 -- that one is for row vectors


class Glb:
    """A .glb of rd4-to-gltf: its nodes' places at any time, in Ray Dream's own axes."""

    def __init__(self, path: Path):
        self.doc, self.blob = gltf.read_glb(path)
        self.nodes = self.doc["nodes"]
        self.parent = {c: i for i, n in enumerate(self.nodes) for c in n.get("children", [])}
        self.root = self.doc["scenes"][0]["nodes"][0]
        self.universe = self.nodes[self.root]["children"][0]
        self.scene = self.doc["scenes"][0].get("extras", {}).get("rayDream", {})
        self._pictures: dict[int, np.ndarray] = {}
        self.channels = []
        for animation in self.doc.get("animations", []):
            for channel in animation["channels"]:
                path_name = channel["target"]["path"]
                if path_name not in ("translation", "rotation", "scale"):
                    continue  # a colour's or a form's own movement: the first picture stands
                sampler = animation["samplers"][channel["sampler"]]
                self.channels.append((channel["target"]["node"], path_name,
                                      self.accessor(sampler["input"]).ravel().astype(float),
                                      self.accessor(sampler["output"]).astype(float),
                                      sampler.get("interpolation", "LINEAR")))

    def accessor(self, index: int) -> np.ndarray:
        return gltf.read_accessor(self.doc, self.blob, index)

    def picture(self, index: int) -> np.ndarray:
        if index not in self._pictures:
            view = self.doc["bufferViews"][self.doc["images"][index]["bufferView"]]
            at = view.get("byteOffset", 0)
            self._pictures[index] = np.asarray(
                Image.open(io.BytesIO(self.blob[at:at + view["byteLength"]])).convert("RGBA")).astype(float) / 255.0
        return self._pictures[index]

    def world(self, seconds: float) -> list[np.ndarray]:
        """Each node's matrix (column vectors) to Ray Dream's world: without the root's turn to Y up."""
        local = [{"translation": np.array(n.get("translation", (0, 0, 0)), float),
                  "rotation": np.array(n.get("rotation", (0, 0, 0, 1)), float),
                  "scale": np.array(n.get("scale", (1, 1, 1)), float)} for n in self.nodes]
        for node, name, times, values, kind in self.channels:
            i = int(np.clip(np.searchsorted(times, seconds + 1e-6, "right") - 1, 0, len(times) - 1))
            value = values[i]
            if kind != "STEP" and i + 1 < len(times) and seconds > times[i]:
                f = min(1.0, (seconds - times[i]) / (times[i + 1] - times[i]))
                value = (np.array(render_model._slerp(value, values[i + 1], f)) if name == "rotation"  # noqa: SLF001
                         else value * (1 - f) + values[i + 1] * f)
            local[node][name] = value
        done: dict[int, np.ndarray] = {self.root: np.eye(4)}

        def place(i: int) -> np.ndarray:
            if i not in done:
                m = np.eye(4)
                m[:3, :3] = quaternion_matrix(local[i]["rotation"]) * local[i]["scale"]
                m[:3, 3] = local[i]["translation"]
                done[i] = place(self.parent[i]) @ m if i in self.parent else m
            return done[i]
        return [place(i) for i in range(len(self.nodes))]

    def under(self, node: int) -> int:
        """The top-level object of the scene that ``node`` belongs to."""
        while self.parent.get(node) not in (self.universe, None):
            node = self.parent[node]
        return node

    def surface(self, index: int) -> Surface:
        material = self.doc["materials"][index]
        pbr = material.get("pbrMetallicRoughness", {})
        own = material.get("extras", {}).get("rayDream", {})
        factor = pbr.get("baseColorFactor", [1, 1, 1, 1])
        out = Surface(np.array([export_model._linear_to_srgb(c) for c in factor[:3]]), alpha=factor[3])  # noqa: SLF001

        def texture(ref):
            tex = self.doc["textures"][ref["index"]]
            sampler = self.doc["samplers"][tex["sampler"]]
            return tex["source"], (sampler.get("wrapS", REPEAT), sampler.get("wrapT", REPEAT))
        base, bump = pbr.get("baseColorTexture"), material.get("normalTexture")
        if base:
            out.image, out.wrap = texture(base)
        # A part has one set of texture coordinates: a bump laid out otherwise than the picture is left out.
        if bump and (not base or base.get("texCoord", 0) == bump.get("texCoord", 0)):
            out.bump, out.bump_wrap = texture(bump)
        if "emissiveFactor" in material:
            out.glow = np.array([export_model._linear_to_srgb(c) for c in material["emissiveFactor"]])  # noqa: SLF001
        out.highlight = own.get("highlight", 0.5)
        out.shininess = own.get("shininess", 0.5)
        out.reflection = own.get("reflection", 0.0)
        out.two_sided = material.get("doubleSided", False)
        return out

    def texcoord_set(self, index: int) -> int:
        material = self.doc["materials"][index]
        ref = material.get("pbrMetallicRoughness", {}).get("baseColorTexture") or material.get("normalTexture") or {}
        return ref.get("texCoord", 0)


# --- Textures -------------------------------------------------------------------------------------

def wrapped(index: np.ndarray, size: int, mode: int) -> np.ndarray:
    if mode == REPEAT:
        return index % size
    if mode == MIRRORED:
        index = index % (2 * size)
        return np.where(index < size, index, 2 * size - 1 - index)
    return np.clip(index, 0, size - 1)


def cut(picture: np.ndarray, wrap, low: np.ndarray, high: np.ndarray, width: int, height: int) -> np.ndarray:
    """The part of a picture between two texture coordinates, repeated as ``wrap`` says, in a new
    size: the mean of what falls into each texel."""
    h, w = picture.shape[:2]
    fine_x = max(1, math.ceil((high[0] - low[0]) * w / width))
    fine_y = max(1, math.ceil((high[1] - low[1]) * h / height))
    u = low[0] + (np.arange(width * fine_x) + 0.5) / (width * fine_x) * (high[0] - low[0])
    v = low[1] + (np.arange(height * fine_y) + 0.5) / (height * fine_y) * (high[1] - low[1])
    x = wrapped(np.floor(u * w).astype(int), w, wrap[0])
    y = wrapped(np.floor(v * h).astype(int), h, wrap[1])
    rows = picture[y][:, x].reshape(height, fine_y, width, fine_x, picture.shape[2])
    return rows.mean((1, 3))


def bump_light(normals: np.ndarray, right: np.ndarray, down: np.ndarray) -> np.ndarray:
    """How much lighter or darker than flat a normal map's texels are. ``right`` and ``down``: the
    texture's directions on the part, in the model's space; a part that goes all the way round has none
    that holds everywhere, and takes the picture's own."""
    if np.linalg.norm(right) < 0.5 or np.linalg.norm(down) < 0.5:
        right, down = np.array([1.0, 0.0, 0.0]), np.array([0.0, -1.0, 0.0])
    right, down = right / np.linalg.norm(right), down / np.linalg.norm(down)
    light = np.array([right @ BUMP_LIGHT, -down @ BUMP_LIGHT, 0.76])
    n = normals[..., :3] * 2.0 - 1.0
    n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-6)
    return np.clip(np.maximum(n @ light, 0.0) / light[2], 0.35, 1.6)


def finished(colour: np.ndarray, surface: Surface, surroundings: np.ndarray) -> np.ndarray:
    """A colour (sRGB, last axis RGB) with what the surface mirrors and its glow in it."""
    out = colour * (1.0 - surface.reflection) + surroundings * surface.reflection
    if surface.glow is not None:
        out = out + surface.glow
    return np.clip(out, 0.0, 1.0)


@dataclass
class Region:
    low: np.ndarray
    high: np.ndarray
    picture: np.ndarray  # height x width x 3
    x: int = 0
    y: int = 0


def pack(regions: list[Region]) -> tuple[int, int]:
    """Places the regions on shelves, the tallest first; returns the picture's size: the smallest of
    those tried."""
    order = sorted(regions, key=lambda r: (-r.picture.shape[0], -r.picture.shape[1]))
    widest = max(r.picture.shape[1] for r in regions) + 2 * PADDING
    best = None
    for width in sorted({w for w in (64, 128, 256, 512, 1024, 2048, MOST_ATLAS) if w >= widest} | {widest}):
        places, x, y, shelf = [], 0, 0, 0
        for r in order:
            h, w = r.picture.shape[0] + 2 * PADDING, r.picture.shape[1] + 2 * PADDING
            if x + w > width:
                x, y, shelf = 0, y + shelf, 0
            places.append((x + PADDING, y + PADDING))
            x, shelf = x + w, max(shelf, h)
        height = y + shelf
        # Not a ribbon: its shorter side would be gone from the smaller versions.
        cost = width * height * (1.0 + 0.1 * abs(math.log2(width / height)))
        if best is None or cost < best[0]:
            best = (cost, width, height, places)
    _cost, width, height, places = best
    for r, (x, y) in zip(order, places):
        r.x, r.y = x, y
    return width, height


def atlas(regions: list[Region]) -> np.ndarray:
    width, height = pack(regions)
    if max(width, height) > MOST_ATLAS:
        raise ValueError(f"textures of {width} x {height}")
    out = np.zeros((height, width, 3))
    out[:] = np.mean([r.picture.mean((0, 1)) for r in regions], axis=0)
    for r in regions:
        framed = np.pad(r.picture, ((PADDING, PADDING), (PADDING, PADDING), (0, 0)), "edge")
        out[r.y - PADDING:r.y - PADDING + framed.shape[0], r.x - PADDING:r.x - PADDING + framed.shape[1]] = framed
    return out


# --- The model ------------------------------------------------------------------------------------

@dataclass
class Piece:
    """One primitive of one node in the model's space, as it stands in its joint's bind pose."""
    positions: np.ndarray
    normals: np.ndarray
    triangles: np.ndarray
    joint: int
    surface: Surface
    uv: np.ndarray | None
    source: tuple  # what the texture region belongs to: pieces of one form share it


def dropped_nodes(glb: Glb, scene: sc.Scene, drop: frozenset[int]) -> set[int]:
    """The .glb's top-level nodes for objects.txt's ``drop=`` numbers. The converter leaves hidden
    objects out, so the two lists are walked along by name."""
    names = [c.name or c.master or c.kind for c in scene.universe.children]
    out, k = set(), 0
    for node in glb.nodes[glb.universe].get("children", []):
        while k < len(names) and names[k] != glb.nodes[node].get("name"):
            k += 1
        if k == len(names):
            raise ValueError("the scene's objects are not in the .glb's order")
        if k in drop:
            out.add(node)
        k += 1
    return out


def bind_pose(frame: np.ndarray) -> np.ndarray:
    """A joint where the object is, turned with it but not scaled."""
    m = np.eye(4)
    m[:3, 3] = frame[:3, 3]
    q, _r = np.linalg.qr(frame[:3, :3])
    q = q * np.where(np.sum(q * frame[:3, :3], axis=0) < 0, -1.0, 1.0)
    if np.linalg.det(q) < 0:
        q[:, 0] = -q[:, 0]
    m[:3, :3] = q
    return m


def read_pieces(glb: Glb, setup: bol.SceneSetup, scale: float, dropped: set[int]):
    """(pieces, joints' bind poses, joints' matrices by frame) of what the sprite's camera sees."""
    def to_model(tick: float) -> np.ndarray:  # as build_object_library.build_model
        right, up, back = setup.basis(tick).T
        lin = np.stack([-right, back, up])
        m = np.eye(4)
        m[:3, :3] = rd4_to_gltf.RD_TO_GLTF * scale
        return m @ sc.affine(lin, -lin @ setup.origin(tick))

    worlds = [glb.world((t - setup.scene.begin) / sc.TICKS_PER_SECOND) for t in setup.ticks]
    model = [to_model(t) for t in setup.ticks]
    cameras = [setup.camera_frame(t) for t in setup.ticks]
    pieces, binds, tracks, motions = [], [], [], []
    for node, item in enumerate(glb.nodes):
        if "mesh" not in item or glb.under(node) in dropped:
            continue
        frames = [m @ w[node] for m, w in zip(model, worlds)]
        sizes = [abs(np.linalg.det(f[:3, :3])) for f in frames]
        if max(sizes) <= 1e-15:
            continue  # never shown
        rest = next(k for k, s in enumerate(sizes) if s > 1e-3 * max(sizes))
        primitives = glb.doc["meshes"][item["mesh"]]["primitives"]
        points = np.concatenate([glb.accessor(p["attributes"]["POSITION"]) for p in primitives]).astype(float)
        if not any(in_view(points @ w[node][:3, :3].T + w[node][:3, 3], camera) for w, camera in zip(worlds, cameras)):
            continue
        # Objects that move together hang on one joint: the shader takes few.
        motion = np.stack([f @ np.linalg.inv(frames[rest]) for f in frames])
        joint = next((k for k, m in enumerate(motions) if np.abs(m - motion).max() < 1e-4), None)
        if joint is None:
            joint = len(motions)
            motions.append(motion)
            binds.append(bind_pose(frames[rest]))
            tracks.append([m @ binds[-1] for m in motion])
        frame = frames[rest]
        turned = np.linalg.det(frame[:3, :3]) < 0
        for number, p in enumerate(primitives):
            attributes = p["attributes"]
            positions = glb.accessor(attributes["POSITION"]).astype(float) @ frame[:3, :3].T + frame[:3, 3]
            normals = glb.accessor(attributes["NORMAL"]).astype(float) @ np.linalg.inv(frame[:3, :3])
            normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-12)
            triangles = glb.accessor(p["indices"]).reshape(-1, 3).astype(np.int64)
            if turned:
                triangles = triangles[:, ::-1]
            surface = glb.surface(p["material"])
            coordinates = attributes.get(f"TEXCOORD_{glb.texcoord_set(p['material'])}")
            uv = glb.accessor(coordinates).astype(float) if coordinates is not None else None
            if surface.image is None and surface.bump is None:
                uv = None
            if surface.two_sided and not closed(positions, triangles):  # the game draws front faces only
                triangles = np.concatenate([triangles, triangles[:, ::-1] + len(positions)])
                positions, normals = np.concatenate([positions] * 2), np.concatenate([normals, -normals])
                uv = np.concatenate([uv, uv]) if uv is not None else None
            pieces.append(Piece(positions, normals, triangles, joint, surface, uv, (item["mesh"], number)))
    if not pieces:
        raise ValueError("the camera sees nothing")
    return pieces, binds, tracks


def closed(positions: np.ndarray, triangles: np.ndarray) -> bool:
    """Whether a form has no edge, so that its inside is never seen."""
    _places, at = np.unique(np.round(positions, 5), axis=0, return_inverse=True)
    t = at.ravel()[triangles]
    t = t[(t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 2] != t[:, 0])]
    edges = np.concatenate([t[:, [0, 1]], t[:, [1, 2]], t[:, [2, 0]]])
    forth, times = np.unique(edges, axis=0, return_counts=True)
    back, times_back = np.unique(edges[:, ::-1], axis=0, return_counts=True)
    return len(t) > 0 and np.array_equal(forth, back) and np.array_equal(times, times_back)


def in_view(points: np.ndarray, camera) -> bool:
    """Whether a part is inside the camera's picture and a tenth around it (build_object_library.setup_scene)."""
    centre, right, up, _back, zoom, height = camera
    half = height / zoom / 2 * 1.1
    x, y = (points - centre) @ right, (points - centre) @ up
    return bool(x.max() > -half and x.min() < half and y.max() > -half and y.min() < half)


def texture_axes(piece: Piece):
    """(blocks a unit of u, of v; the mean directions of u and v on the piece)."""
    p, t = piece.positions[piece.triangles], piece.uv[piece.triangles]
    e1, e2 = p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]
    d1, d2 = t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]
    det = d1[:, 0] * d2[:, 1] - d2[:, 0] * d1[:, 1]
    good = np.abs(det) > 1e-12
    if not good.any():
        return 0.0, 0.0, np.zeros(3), np.zeros(3)
    area = np.linalg.norm(np.cross(e1, e2), axis=1)[good]
    along_u = (e1[good] * d2[good, 1:2] - e2[good] * d1[good, 1:2]) / det[good, None]
    along_v = (e2[good] * d1[good, 0:1] - e1[good] * d2[good, 0:1]) / det[good, None]
    length_u, length_v = np.linalg.norm(along_u, axis=1), np.linalg.norm(along_v, axis=1)
    total = max(area.sum(), 1e-12)
    mean = lambda way, length: ((way / np.maximum(length, 1e-12)[:, None]) * area[:, None]).sum(0) / total  # noqa: E731
    return (float((length_u * area).sum() / total), float((length_v * area).sum() / total),
            mean(along_u, length_u), mean(along_v, length_v))


def glints(normals: np.ndarray, highlight: float, shininess: float) -> np.ndarray:
    """How much brighter or darker than flat the light's reflection makes a normal map's texels, seen
    from the front. Ray Dream's is cos^n, n = 256 * shininess (rd4-to-gltf's Bake.cpp)."""
    half = BUMP_LIGHT / np.linalg.norm(BUMP_LIGHT) + [0.0, 0.0, 1.0]
    half /= np.linalg.norm(half)
    n = normals[..., :3] * 2.0 - 1.0
    n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-6)
    power = max(256.0 * shininess, 2.0)
    return highlight * (np.maximum(n @ half, 0.0) ** power - half[2] ** power)


def grain(normals: np.ndarray, wrap, low, high, width: int, height: int, size, ways, surface: Surface):
    """(light, glints) of a bump in a region of ``width`` x ``height`` texels. A bump far finer than a
    texel would be gone in their mean. Ray Dream took one point of it a pixel, which gave the sprites
    a grain; so does this, as coarse as theirs."""
    fine = max((high[0] - low[0]) * normals.shape[1] / width, (high[1] - low[1]) * normals.shape[0] / height)
    if fine <= 4.0:
        light = bump_light(normals, *ways)
        shine = glints(normals, surface.highlight, surface.shininess)
        return tuple(cut(a[..., None], wrap, low, high, width, height)[..., 0] for a in (light, shine))
    columns = int(np.clip(math.ceil(SPRITE_DENSITY * size[0] * (high[0] - low[0])), 1, width))
    rows = int(np.clip(math.ceil(SPRITE_DENSITY * size[1] * (high[1] - low[1])), 1, height))
    u = low[0] + (np.arange(columns) + 0.5) / columns * (high[0] - low[0])
    v = low[1] + (np.arange(rows) + 0.5) / rows * (high[1] - low[1])
    x = wrapped(np.floor(u * normals.shape[1]).astype(int), normals.shape[1], wrap[0])
    y = wrapped(np.floor(v * normals.shape[0]).astype(int), normals.shape[0], wrap[1])
    points = normals[y][:, x]
    return tuple(np.asarray(Image.fromarray(a.astype(np.float32)).resize((width, height), Image.BILINEAR), dtype=float)
                 for a in (bump_light(points, *ways), glints(points, surface.highlight, surface.shininess)))


def fitted_regions(glb: Glb, pieces: list[Piece], surroundings: np.ndarray, recolour) -> dict[tuple, Region]:
    """``make_regions`` as fine as one picture holds."""
    for density in DENSITIES:
        regions = make_regions(glb, pieces, surroundings, recolour, density=density)
        if not regions:
            break
        width, height = pack(list(regions.values()))
        if max(width, height) <= MOST_ATLAS and width * height <= MOST_TEXELS:
            break
    return regions


def laid_once(picture: np.ndarray, low: np.ndarray, high: np.ndarray) -> bool:
    """A picture that came with the scene and that the form shows once or twice, not a small one repeated
    all over it, nor a pattern that rd4-to-gltf computed: those have ``TEXTURE_SIZE`` texels on their
    longer side."""
    return max(picture.shape[:2]) != TEXTURE_SIZE and (high - low).max() <= 2.0


def make_regions(glb: Glb, pieces: list[Piece], surroundings: np.ndarray, recolour,
                 with_grain: bool = False, density: int = DENSITIES[0]) -> dict[tuple, Region]:
    """One texture region a form; pieces of the same form in several sizes take the largest's. An
    original's picture that is laid once or twice keeps all its texels; all else gets ``density`` a block.
    ``with_grain``: a bump also shines and keeps its grain (the vehicles'; on their black tracks and
    tyres light and shade alone show nothing)."""
    regions: dict[tuple, Region] = {}
    wanted: dict[tuple, tuple] = {}
    for piece in pieces:
        if piece.uv is None:
            continue
        size_u, size_v, way_u, way_v = texture_axes(piece)
        before = wanted.get(piece.source)
        if before is None or size_u * size_v > before[0] * before[1]:
            wanted[piece.source] = (size_u, size_v, way_u, way_v, piece)
    for key, (size_u, size_v, way_u, way_v, piece) in wanted.items():
        s = piece.surface
        low, high = piece.uv.min(0), piece.uv.max(0)
        high = np.maximum(high, low + 1e-4)
        shapes = [(glb.picture(i).shape, w) for i, w in ((s.image, s.wrap), (s.bump, s.bump_wrap)) if i is not None]
        native = [max(shape[1] for shape, _w in shapes) * (high[0] - low[0]),
                  max(shape[0] for shape, _w in shapes) * (high[1] - low[1])]
        wanted_size = [density * size_u * (high[0] - low[0]), density * size_v * (high[1] - low[1])]
        if s.image is not None and laid_once(glb.picture(s.image), low, high):
            shape = glb.picture(s.image).shape
            wanted_size = [max(wanted_size[0], shape[1] * (high[0] - low[0])),
                           max(wanted_size[1], shape[0] * (high[1] - low[1]))]
        width, height = (int(np.clip(math.ceil(min(n, w)), 2, MOST_REGION)) for n, w in zip(native, wanted_size))
        if s.image is not None:
            texels = cut(glb.picture(s.image), s.wrap, low, high, width, height)
            alpha = texels[..., 3:]
            colour = texels[..., :3] * s.colour
            if alpha.min() < 0.5:  # holes, which the game's parts cannot have: dark
                colour = colour * (0.35 + 0.65 * alpha)
        else:
            colour = np.broadcast_to(s.colour, (height, width, 3)).copy()
        colour = recolour(finished(colour, s, surroundings), True)
        if s.bump is not None and with_grain:
            shade, shine = grain(glb.picture(s.bump), s.bump_wrap, low, high, width, height,
                                 (size_u, size_v), (way_u, way_v), s)
            colour = np.clip(colour * shade[..., None] + shine[..., None], 0.0, 1.0)
        elif s.bump is not None:
            shade = cut_light(glb.picture(s.bump), s.bump_wrap, low, high, width, height, way_u, way_v)
            colour = np.clip(colour * shade[..., None], 0.0, 1.0)
        regions[key] = Region(low, high, colour)
    return regions


def cut_light(normals: np.ndarray, wrap, low, high, width: int, height: int, way_u, way_v) -> np.ndarray:
    light = bump_light(normals, way_u, way_v)
    return cut(light[..., None], wrap, low, high, width, height)[..., 0]


def write_glb(path: Path, name: str, pieces: list[Piece], binds, tracks, regions, tone, flat_colour) -> list[dict]:
    """The model as export_model.py reads it. Returns the parts' surfaces for materials.txt."""
    b = gltf.GltfBuilder("galaxy-eggbert tools/rd4_to_gltf/adopt_glb.py")
    root = b.add("nodes", {"name": name})
    joints = []
    for k, bind in enumerate(binds):
        joints.append(b.add("nodes", rd4_to_gltf.trs_node(f"j{k:02d}", bind, scale=True)))
    b.doc["nodes"][root]["children"] = list(joints)
    skin = b.add("skins", {"name": name, "joints": [root] + joints, "skeleton": root})

    groups: dict[str, list[Piece]] = {}
    colours: dict[str, np.ndarray] = {}
    for piece in pieces:
        if piece.uv is not None:
            groups.setdefault("rd_tex_atlas", []).append(piece)
            continue
        colour = flat_colour(piece.surface)
        key = "rd_" + "".join(f"{round(c * 255):02x}" for c in colour)
        colours[key] = colour
        groups.setdefault(key, []).append(piece)

    mesh_nodes, surfaces = [], []
    for key, members in groups.items():
        if key in colours:
            material = shading.material_json(tuple(colours[key]))
            material["name"] = key
        else:
            picture = atlas(list(regions.values()))
            height, width = picture.shape[:2]
            data = io.BytesIO()
            Image.fromarray((tone(picture) * 255).round().astype(np.uint8), "RGB").save(data, "PNG", optimize=True)
            image = b.add("images", {"bufferView": b.add_blob(data.getvalue()), "mimeType": "image/png"})
            texture = b.add("textures", {"source": image})
            material = {"name": key, "pbrMetallicRoughness": {"baseColorTexture": {"index": texture}}}
        index = b.add("materials", material)
        chunks, count = [[]], 0
        for piece in members:
            if count + len(piece.positions) > 65535:
                chunks.append([])
                count = 0
            chunks[-1].append(piece)
            count += len(piece.positions)
        for number, chunk in enumerate(chunks):
            uv, triangles, base = [], [], 0
            for piece in chunk:
                if piece.uv is not None:
                    r = regions[piece.source]
                    size = np.array([r.picture.shape[1], r.picture.shape[0]])
                    # Half a texel inside the region, so that its edge does not mix with the next.
                    inside = np.clip((piece.uv - r.low) / (r.high - r.low) * size, 0.5, np.maximum(size - 0.5, 0.5))
                    uv.append((inside + [r.x, r.y]) / [width, height])
                triangles.append(piece.triangles + base)
                base += len(piece.positions)
            owner = np.zeros((base, 4), dtype=np.uint8)
            owner[:, 0] = np.concatenate([np.full(len(p.positions), p.joint + 1) for p in chunk])
            weights = np.zeros((base, 4), dtype=np.float32)
            weights[:, 0] = 1.0
            attributes = {
                "POSITION": b.accessor(np.concatenate([p.positions for p in chunk]), gltf.FLOAT, minmax=True),
                "NORMAL": b.accessor(np.concatenate([p.normals for p in chunk]), gltf.FLOAT),
                "JOINTS_0": b.accessor(owner, gltf.UBYTE), "WEIGHTS_0": b.accessor(weights, gltf.FLOAT)}
            if uv:
                attributes["TEXCOORD_0"] = b.accessor(np.concatenate(uv), gltf.FLOAT)
            part = f"{name}_{key}" + (f"_{number}" if number else "")
            mesh = b.add("meshes", {"name": part, "primitives": [{
                "attributes": attributes, "material": index,
                "indices": b.accessor(np.concatenate(triangles).astype(np.uint32).ravel(), gltf.UINT)}]})
            mesh_nodes.append(b.add("nodes", {"name": part, "mesh": mesh, "skin": skin}))
            surfaces.append({"part": key + (f"_{number}" if number else ""), "pieces": chunk})

    inverse = np.array([np.eye(4)] + [np.linalg.inv(m).T for m in binds], dtype=np.float32)
    b.doc["skins"][skin]["inverseBindMatrices"] = b.accessor(inverse.reshape(-1, 16), gltf.FLOAT)
    times = b.accessor(np.arange(len(tracks[0])) / bol.FPS, gltf.FLOAT, minmax=True)
    samplers, channels = [], []
    for node, bind, track in zip(joints, binds, tracks):
        moves = []
        for m in track:
            if abs(np.linalg.det(m[:3, :3])) < 1e-12:  # not there in this frame
                m = bind @ np.diag([rd4_to_gltf.HIDDEN_SCALE] * 3 + [1.0])
            t, q, s = rd4_to_gltf.decompose(m)
            moves.append((t, -q if moves and q @ moves[-1][1] < 0 else q, s))
        for k, what in enumerate(("translation", "rotation", "scale")):
            samplers.append({"input": times, "interpolation": "LINEAR",
                             "output": b.accessor(np.array([m[k] for m in moves]), gltf.FLOAT)})
            channels.append({"sampler": len(samplers) - 1, "target": {"node": node, "path": what}})
    b.add("animations", {"name": "Frames", "samplers": samplers, "channels": channels})
    b.doc["scenes"] = [{"name": name, "nodes": [root, *mesh_nodes]}]
    b.doc["scene"] = 0
    b.write(path)
    return surfaces


def materials_text(title: str, surfaces: list[dict]) -> str:
    """materials.txt (ProceduralMaterial.hpp): each part's surface for the Ultra level. Its patterns
    and bump are in the texture already."""
    lines = [f"# {title}; generated by adopt_glb.py"]
    for entry in surfaces:
        areas, values = [], []
        for piece in entry["pieces"]:
            p, s = piece.positions[piece.triangles], piece.surface
            areas.append(np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1).sum())
            values.append([s.highlight, s.shininess, s.reflection, *(s.glow if s.glow is not None else (0, 0, 0))])
        mean = np.average(np.array(values, dtype=float), axis=0, weights=np.maximum(areas, 1e-9))
        lines += [f"material {entry['part']}", "surface " + " ".join(f"{v:.4f}" for v in mean)]
    return "\n".join(lines) + "\n"


# --- Comparing ------------------------------------------------------------------------------------

@dataclass
class Icon:
    sheet: str
    number: int
    seconds: float
    mirror: int
    yaw: float
    pixels: int
    dx: int
    dy: int


def write_icons(path: Path, icons: list[Icon], ious: list[float]) -> None:
    """The matches as they are now: the present file with this model's IoU and offsets."""
    lines, k = [], 0
    for line in path.read_text().splitlines():
        if line.startswith("icon "):
            f = line.split()
            f[6], f[8], f[9] = f"{ious[k]:.3f}", str(icons[k].dx), str(icons[k].dy)
            line, k = " ".join(f), k + 1
        elif "generated by build_object_library.py" in line and "adopt_glb.py" not in line:
            line += ", its model by adopt_glb.py"
        lines.append(line)
    path.write_text("\n".join(lines) + "\n")


def read_icons(path: Path) -> tuple[str, list[Icon]]:
    """(camera, icons) of a model folder's icons.txt."""
    text = path.read_text()
    icons = []
    for line in text.splitlines():
        if line.startswith("icon "):
            f = line.split()
            icons.append(Icon(f[1], int(f[2]), float(f[3]), int(f[4]), float(f[5]), int(f[7]), int(f[8]), int(f[9])))
    return re.search(r"camera '(.*?)'", text).group(1), icons


def draw(folder: Path, setup: bol.SceneSetup, icon: Icon):
    """A model folder as the game draws it for an icon, under one light for every model."""
    parents, bind, ibm, parts, manifest = render_model.load(folder)
    bones = render_model.pose(folder, parents, bind, ibm, manifest, "Frames", icon.seconds)
    turn, flip = bol.yaw_matrix(icon.yaw), bol.mirror_matrix(icon.mirror)
    right, up, back = setup.model_camera(setup.ticks[round(icon.seconds * bol.FPS)])
    meshes = []
    for part in parts:
        p, n = render_model.skin(part, bones)
        triangles = part["tri"][:, [0, 2, 1]]
        p, n = p @ turn.T, n @ turn.T
        if icon.mirror:
            p, n = p @ flip[:3, :3].T + flip[:3, 3], n @ flip[:3, :3].T
            triangles = triangles[:, ::-1]
        a, b, c = p[triangles[:, 0]], p[triangles[:, 1]], p[triangles[:, 2]]
        triangles = triangles[np.cross(b - a, c - a) @ back > 0]  # the game draws front faces only
        p = p + np.array([icon.dx, -icon.dy, 0.0]) / bol.BLOCK_PX
        meshes.append((p, n, triangles, np.ones(3), part["uv"], part["tex"]))
    light = vs.Lighting(np.array([0.4, 0.6, 0.7]) / np.linalg.norm([0.4, 0.6, 0.7]))
    colour, cover = vs.render(meshes, back * 50.0, right, up, back, bol.BLOCK_PX * 3, icon.pixels * 3, light, 3)
    return vs.downsample(colour, cover, 3)


@dataclass
class Fit:
    """How a model folder's icons match their sprites."""
    pictures: list           # an icon's (sprite, its mask, model, its mask)
    ious: list[float]
    error: float             # of the colour, pixel by pixel
    spread: float            # of the colours' distributions (calibrate_tone.error)

    @property
    def iou(self) -> float:
        return float(np.mean(self.ious))

    def pixels(self) -> tuple[np.ndarray, np.ndarray]:
        """(sprite, model) where both are."""
        return tuple(np.concatenate([np.clip(p[k][p[1] & p[3]], 0, 1) for p in self.pictures]) * 255 for k in (0, 2))


def sprite_of(sheets: dict, icon: Icon) -> tuple[np.ndarray, np.ndarray]:
    return tuple(a[icon.number][:icon.pixels, :icon.pixels] for a in sheets[icon.sheet])


def compare(folder: Path, setup: bol.SceneSetup, icons: list[Icon], sheets: dict) -> Fit:
    pictures, ious, errors = [], [], []
    for icon in icons:
        sprite, inside = sprite_of(sheets, icon)
        colour, cover = draw(folder, setup, icon)
        both = inside & (cover > 0.5)
        ious.append(float(vs.iou(cover > 0.5, inside)))
        errors.append(np.abs(sprite[both] - colour[both]).mean() * 255 if both.any() else 255.0)
        pictures.append((sprite, inside, colour, cover > 0.5))
    fit = Fit(pictures, ious, float(np.mean(errors)), 255.0)
    sprite, model = fit.pixels()
    if len(sprite):
        fit.spread = calibrate_tone.error(sprite, model)
    return fit


def measured_offset(folder: Path, setup: bol.SceneSetup, icon: Icon, most: int, sheets: dict) -> Icon:
    """The icon with the offset, at most ``most`` pixels each way, at which the model covers it best."""
    _sprite, inside = sprite_of(sheets, icon)
    _colour, cover = draw(folder, setup, replace(icon, dx=0, dy=0))
    steps = sorted(((dx, dy) for dx in range(-most, most + 1) for dy in range(-most, most + 1)),
                   key=lambda s: abs(s[0]) + abs(s[1]))
    dx, dy = max(steps, key=lambda s: round(float(vs.iou(bol.shift_image(cover, *s) > 0.5, inside)), 3))
    return replace(icon, dx=dx, dy=dy)


def sheet_of(rows: list[list]) -> Image.Image:
    """Sprite, model before, model after, one column an icon."""
    back = np.array([40, 90, 140]) / 255
    over = lambda c, m: c * m[..., None] + back * (1 - m[..., None])  # noqa: E731
    columns = []
    for k, (sprite, inside, _c, _m) in enumerate(rows[0]):
        columns.append(np.concatenate([over(sprite, inside)] + [over(row[k][2], row[k][3]) for row in rows], axis=0))
    picture = Image.fromarray((np.concatenate(columns, axis=1).clip(0, 1) * 255).astype(np.uint8))
    factor = max(1, 192 // rows[0][0][0].shape[0])
    return picture.resize((picture.width * factor, picture.height * factor), Image.NEAREST)


# --- One object -----------------------------------------------------------------------------------

@dataclass
class Adopted:
    tone: tuple[float, float] | None = None
    top: str | None = None  # a picture of --originals laid over the model from above (top_texture.py)


def read_adopted(path: Path) -> dict[str, Adopted]:
    """{object: its options}; the file's head describes it."""
    objects = {}
    for line in path.read_text().splitlines():
        fields = line.split("#", 1)[0].split()
        if fields:
            options = dict(f.split("=", 1) for f in fields[1:])
            tone = tuple(float(v) for v in options["tone"].split(",")) if "tone" in options else None
            objects[fields[0]] = Adopted(tone, options.get("top"))
    return objects


def build(name: str, spec: bol.ObjectSpec, scene_name: str, args, tone, icons_path: Path, folder: Path):
    """Writes the model folder ``folder``; returns (the scene's setup, icons)."""
    glb_path = args.work / "scenes" / Path(scene_name).with_suffix(".glb")
    if not glb_path.exists():
        glb_path.parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([str(args.converter), *DETAIL, str(args.originals / scene_name), str(glb_path)], check=True)
    glb = Glb(glb_path)
    scene = sc.read_scene(rd4.parse_file(args.originals / scene_name))
    dropped = dropped_nodes(glb, scene, spec.drop) if spec.drop else set()
    scene.universe.children = [c for k, c in enumerate(scene.universe.children) if k not in spec.drop]
    camera, icons = read_icons(icons_path)
    setup = bol.setup_scene(scene, camera)
    _pos, _r, _u, _b, zoom, height = setup.camera_frame(setup.ticks[0])
    scale = zoom * icons[0].pixels / (height * bol.BLOCK_PX)

    shading.TONE = tone
    shading.TEXTURE_RECOLOUR = dict(spec.texrecolour)
    surroundings = np.array(glb.scene.get("environment", (1, 1, 1)), dtype=float)

    def recolour(colour: np.ndarray, texels: bool) -> np.ndarray:
        if texels:
            return shading._recolour_texels(colour) if spec.texrecolour else colour  # noqa: SLF001
        return np.array(spec.recolour.get(tuple(round(float(c), 3) for c in colour), colour), dtype=float)

    def flat_colour(surface: Surface) -> np.ndarray:
        return shading.apply_tone(finished(recolour(surface.colour, False), surface, surroundings))

    pieces, binds, tracks = read_pieces(glb, setup, scale, dropped)
    if len(binds) + 1 > bol.MAX_BONES:
        raise ValueError(f"{len(binds) + 1} joints, the skinning shader takes {bol.MAX_BONES}")
    regions = fitted_regions(glb, pieces, surroundings, recolour)
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    model = folder.parent / "model.glb"
    surfaces = write_glb(model, spec.name, pieces, binds, tracks, regions, shading.apply_tone, flat_colour)
    export_model.export(model, folder)
    lower_spheres.lower_spheres(folder)
    shutil.copyfile(icons_path, folder / "icons.txt")
    (folder / "materials.txt").write_text(materials_text(f"{spec.name}: the surfaces of {scene_name}", surfaces))
    return setup, icons


def triangles_of(folder: Path) -> int:
    return sum(p.stat().st_size for p in folder.glob("*.idx.bin")) // 6


def install(made: Path, out: Path) -> None:
    """Puts a made model in the place of the present one, whose other files (a sign's decals, the
    sparks) stay."""
    old = json.loads((out / "avatar.skinnedmodel.json").read_text())
    for part in old["parts"]:
        for key in ("vertices", "indices", "texture"):
            (out / part[key]).unlink(missing_ok=True)
    shutil.copytree(made, out, dirs_exist_ok=True)


@dataclass
class Made:
    """A model as made, beside the present one."""
    name: str
    folder: Path
    present: Path
    setup: bol.SceneSetup
    icons: list[Icon]
    before: Fit
    after: Fit

    def objections(self) -> list[str]:
        """Why it must not take the present one's place."""
        out = []
        if self.after.iou < self.before.iou - WORSE:
            out.append(f"covers its sprite worse ({self.before.iou:.3f} -> {self.after.iou:.3f})")
        return out + [f"{name} was made from the present geometry" for name in FROM_GEOMETRY
                      if (self.present / name).exists()]

    def report(self) -> str:
        before, after = self.before, self.after
        return (f"{self.name:30s} IoU {before.iou:.3f} -> {after.iou:.3f}  colour {before.error:5.1f} -> {after.error:5.1f}"
                f"  spread {before.spread:5.1f} -> {after.spread:5.1f}"
                f"  triangles {triangles_of(self.present)} -> {triangles_of(self.folder)}"
                f"  parts {len(list(self.present.glob('*.idx.bin')))} -> {len(list(self.folder.glob('*.idx.bin')))}")

    def picture(self) -> Image.Image:
        shown = sorted({round(k) for k in np.linspace(0, len(self.icons) - 1, 6)})
        return sheet_of([[fit.pictures[k] for k in shown] for fit in (self.before, self.after)])


def make(spec: bol.ObjectSpec, tone, args, sheets: dict, top: str | None = None) -> list[Made]:
    """The models of an object's scenes in ``--work``; scenes that no icon shows have none."""
    out = []
    for scene_name in spec.scenes:
        name = f"{spec.name}_{Path(scene_name).stem}"
        present, folder = args.out / name, args.work / name / "model"
        if not present.exists():
            continue
        setup, icons = build(name, spec, scene_name, args, tone, present / "icons.txt", folder)
        if top:
            top_texture.main(["--model", str(folder), "--texture", str(args.originals / top)])
        before = compare(present, setup, icons, sheets)
        if spec.shift:
            icons = [measured_offset(folder, setup, icon, spec.shift, sheets) for icon in icons]
        after = compare(folder, setup, icons, sheets)
        write_icons(folder / "icons.txt", icons, after.ious)
        out.append(Made(name, folder, present, setup, icons, before, after))
    return out


def fitted_tone(models: list[Made]) -> tuple[float, float] | None:
    """One tone for all of an object's models, or None when it gains little."""
    sprite, model = (np.concatenate(side) for side in zip(*(m.after.pixels() for m in models)))
    gain, lift = calibrate_tone.fit(sprite, model)
    better = calibrate_tone.error(sprite, model) - calibrate_tone.error(sprite, np.clip(gain * model + lift, 0, 255))
    return (round(gain, 2), round(lift)) if better >= TONE_GAIN else None


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--converter", required=True, type=Path, help="the program rd4-to-gltf")
    ap.add_argument("--originals", required=True, type=Path)
    ap.add_argument("--sheets", required=True, type=Path, help="directory of the sprite sheets")
    ap.add_argument("--objects", required=True, type=Path)
    ap.add_argument("--work", required=True, type=Path, help="scratch directory: scenes, models, comparisons")
    ap.add_argument("--out", required=True, type=Path, help="avatars3d/objects")
    what = ap.add_mutually_exclusive_group(required=True)
    what.add_argument("--try", dest="trial", help="comma-separated objects, or all: made in --work only")
    what.add_argument("--adopted", type=Path, help="the list of objects to put into --out")
    ap.add_argument("--only", help="comma-separated objects of the list")
    args = ap.parse_args(argv)

    specs = {spec.name: spec for spec in bol.read_specs(args.objects)}
    adopted = {} if args.trial else read_adopted(args.adopted)
    names = list(specs) if args.trial == "all" else (args.trial or args.only or ",".join(adopted)).split(",")
    if unknown := [n for n in names if n not in (specs if args.trial else adopted) or n not in specs]:
        ap.error("not an object of the list: " + ", ".join(unknown))
    refused = 0
    for name in names:
        spec = specs[name]
        sheets = {spec.sheet: survey.load_sheet(args.sheets / f"{spec.sheet}.png", survey.GRIDS[spec.sheet], spec.alpha)}
        chosen = adopted.get(name, Adopted())
        tone = chosen.tone
        models = make(spec, tone, args, sheets, chosen.top)
        if args.trial and (tone := fitted_tone(models)):
            models = make(spec, tone, args, sheets)
        against = []
        for m in models:
            m.picture().save(args.work / m.name / "compare.png")
            print(m.report(), flush=True)
            against += [f"{m.name}: {why}" for why in m.objections()]
        print(f"= {name}" + (f" tone={tone[0]:g},{tone[1]:g}" if tone else "")
              + "".join(f"\n  not to be taken: {why}" for why in against), flush=True)
        refused += bool(against)
        if not args.trial and not against:
            for m in models:
                install(m.folder, m.present)
    return 1 if refused and not args.trial else 0


if __name__ == "__main__":
    raise SystemExit(main())
