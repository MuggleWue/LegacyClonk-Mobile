#!/usr/bin/env python3
"""Render the mobile app icon: the classic Clonk with his shovel.

The portraits in the game are only 150 pixels wide, so the Clonk is modelled
here from scratch after planet/Graphics.c4g/Portrait*.png. Needs Blender as a
Python module, numpy and Pillow:

  uv venv --python 3.11 /tmp/icon-venv
  uv pip install --python /tmp/icon-venv/bin/python "bpy==4.5.*" numpy pillow
  /tmp/icon-venv/bin/python tools/icon/render_app_icon.py

Writes the Android launcher icon into android/app/src/main/res, the iOS/iPadOS
icon into ios/Assets.xcassets, the SailfishOS icons into packaging/icons and the
icon of the support pages into docs/website.
With --preview FILE it only writes the icon as one picture.

The scene fills an Android adaptive icon canvas (108 dp). Everything that must
stay visible is within the middle 72 dp, which is also what the other systems
get.
"""
import argparse
import json
import math
import pathlib
import tempfile

import bpy
import numpy as np
from mathutils import Matrix, Vector
from PIL import Image, ImageDraw, ImageFilter

REPO = pathlib.Path(__file__).resolve().parents[2]
DENSITIES = {"mdpi": 1, "hdpi": 1.5, "xhdpi": 2, "xxhdpi": 3, "xxxhdpi": 4}
SAILFISH_SIZES = (86, 108, 128, 172)

# Linear colours
SKIN = np.array((0.80, 0.42, 0.24))
LIPS = np.array((0.60, 0.13, 0.09))
HAIR = (0.105, 0.040, 0.014)
SHIRT = (0.004, 0.026, 0.30)  # player colour

EYES = ((-0.33, 0.20), (0.33, 0.20))  # x, z
EYE_RADIUS = 0.25


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


# The face looks along -Y. A point on the head is given by its azimuth (0 is
# the middle of the face) and its elevation.

def head_point(azimuth, elevation, features=True):
    c, z = np.cos(elevation), np.sin(elevation)
    r = np.clip(c, 0, 1) ** 0.82 * (0.84 + 0.17 * z)
    x, y = r * np.sin(azimuth), -r * np.cos(azimuth)
    if features:
        front = np.cos(azimuth) > 0
        dz = z + 0.22
        nose = 0.27 * np.exp(-(x / 0.165) ** 2 - (dz / np.where(dz > 0, 0.27, 0.13)) ** 2)
        cheeks = 0.05 * np.exp(-((np.abs(x) - 0.42) / 0.2) ** 2 - ((z + 0.36) / 0.2) ** 2)
        brow = 0.035 * np.exp(-((np.abs(x) - 0.33) / 0.24) ** 2 - ((z - 0.44) / 0.10) ** 2)
        chin = 0.05 * np.exp(-(x / 0.22) ** 2 - ((z + 0.86) / 0.13) ** 2)
        line = z - mouth_line(x)
        within = smoothstep(0.36, 0.27, np.abs(x))
        lips = within * (0.020 * np.exp(-((np.abs(line) - 0.030) / 0.026) ** 2)
                         - 0.030 * np.exp(-(line / 0.012) ** 2))
        y = y - np.where(front, nose + cheeks + brow + chin + lips, 0)
    return np.stack((x, y, z), -1)


def mouth_line(x):
    return -0.60 + 0.95 * x ** 2


def head_normal(azimuth, elevation):
    e = 1e-3
    a = head_point(azimuth + e, elevation, False) - head_point(azimuth - e, elevation, False)
    b = head_point(azimuth, elevation + e, False) - head_point(azimuth, elevation - e, False)
    n = np.cross(a, b)
    return n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-9)


def principled(name, colour=None, roughness=0.5, metallic=0.0, subsurface=0.0, coat=0.0):
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    tree = material.node_tree
    bsdf = tree.nodes["Principled BSDF"]
    bsdf.inputs["Roughness"].default_value = roughness
    bsdf.inputs["Metallic"].default_value = metallic
    bsdf.inputs["Coat Weight"].default_value = coat
    bsdf.inputs["Coat Roughness"].default_value = 0.05
    bsdf.inputs["Subsurface Weight"].default_value = subsurface
    bsdf.inputs["Subsurface Radius"].default_value = (1.0, 0.35, 0.2)
    bsdf.inputs["Subsurface Scale"].default_value = 0.06
    if colour is None:
        attribute = tree.nodes.new("ShaderNodeAttribute")
        attribute.attribute_name = "paint"
        tree.links.new(attribute.outputs["Color"], bsdf.inputs["Base Color"])
    else:
        bsdf.inputs["Base Color"].default_value = (*colour, 1)
    return material


def link(name, data, material):
    obj = bpy.data.objects.new(name, data)
    data.materials.append(material)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def grid(name, points, material, paint=None, wrap=True):
    """A smooth surface from an array of points (rows, columns, 3)."""
    rows, columns = points.shape[:2]
    index = np.arange(rows * columns).reshape(rows, columns)
    right = np.roll(index, -1, 1) if wrap else index[:, 1:]
    left = index if wrap else index[:, :-1]
    faces = np.stack((left[:-1], right[:-1], right[1:], left[1:]), -1).reshape(-1, 4)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(points.reshape(-1, 3).tolist(), [], faces.tolist())
    mesh.polygons.foreach_set("use_smooth", np.ones(len(faces), bool))
    if paint is not None:
        rgba = np.concatenate((paint, np.ones((*paint.shape[:2], 1))), -1).astype("float32")
        mesh.color_attributes.new("paint", "FLOAT_COLOR", "POINT").data.foreach_set("color", rgba.ravel())
    return link(name, mesh, material)


def sphere(rows, columns):
    elevation, azimuth = np.meshgrid(np.linspace(-math.pi / 2, math.pi / 2, rows),
                                     np.linspace(-math.pi, math.pi, columns, endpoint=False), indexing="ij")
    return azimuth, elevation


def directions(azimuth, elevation):
    return np.stack((np.cos(elevation) * np.sin(azimuth), -np.cos(elevation) * np.cos(azimuth),
                     np.sin(elevation)), -1)


def strands(name, points, radius, material):
    """Hair from an array of points (strands, points per strand, 3)."""
    count, steps = points.shape[:2]
    curves = bpy.data.hair_curves.new(name)
    curves.add_curves([steps] * count)
    curves.attributes["position"].data.foreach_set("vector", points.astype("float32").ravel())
    taper = np.linspace(1, 0.25, steps) * radius
    width = curves.attributes.get("radius") or curves.attributes.new("radius", "FLOAT", "POINT")
    width.data.foreach_set("value", np.tile(taper, count).astype("float32"))
    return link(name, curves, material)


def hairline(azimuth):
    """Lowest elevation (as z) at which hair grows."""
    a = np.abs(azimuth)
    front = 0.73 + 0.03 * np.sin(a * 9)
    side = front + (0.02 - front) * smoothstep(0.95, 1.18, a)
    return side + (-0.62 - side) * smoothstep(1.65, 2.0, a)


def build_hair(rng):
    material = principled("hair", HAIR, 0.42)
    material.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = 0.35
    tree = material.node_tree
    info, ramp = tree.nodes.new("ShaderNodeHairInfo"), tree.nodes.new("ShaderNodeMix")
    ramp.data_type = "RGBA"
    ramp.inputs["A"].default_value = (*(c * 0.55 for c in HAIR), 1)
    ramp.inputs["B"].default_value = (*(c * 1.9 for c in HAIR), 1)
    tree.links.new(info.outputs["Random"], ramp.inputs["Factor"])
    tree.links.new(ramp.outputs["Result"], tree.nodes["Principled BSDF"].inputs["Base Color"])

    def grow(azimuth, elevation, length, lift):
        """Combed down from the crown; stands off the head and bends back."""
        root, normal = head_point(azimuth, elevation, False), head_normal(azimuth, elevation)
        down = head_point(azimuth, elevation - 0.02, False) - root
        down /= np.maximum(np.linalg.norm(down, axis=-1, keepdims=True), 1e-9)
        t = np.linspace(0, 1, 7)[None, :, None]
        rise = (lift[:, None, None] * t * (1.5 - 0.75 * t))
        return root[:, None] + length[:, None, None] * (down[:, None] * t ** 1.15 + normal[:, None] * rise)

    def scalp(count, margin=0.0):
        azimuth = rng.uniform(-math.pi, math.pi, count * 3)
        z = rng.uniform(-0.65, 1, count * 3)
        keep = z > hairline(azimuth) + margin
        return azimuth[keep][:count], np.arcsin(z[keep][:count])

    # Tufts: every strand leans towards the tip of the nearest of these.
    ta, te = scalp(420)
    tuft_root = head_point(ta, te, False)
    tufts = grow(ta + rng.normal(0, 0.10, len(ta)), te, rng.uniform(0.21, 0.31, len(ta)),
                 rng.uniform(0.45, 0.80, len(ta)))
    a, e = scalp(42000)
    root = head_point(a, e, False)
    nearest = np.concatenate([np.argmin(((part[:, None] - tuft_root[None]) ** 2).sum(-1), 1)
                              for part in np.array_split(root, 40)])
    own = grow(a, e, rng.uniform(0.17, 0.26, len(a)), rng.uniform(0.35, 0.75, len(a)))
    t = np.linspace(0, 1, 7)[None, :, None]
    points = own + (tufts[nearest] - own) * 0.72 * t ** 1.4
    points += rng.normal(0, 0.012, (len(a), 1, 3)) * t
    strands("hair", points, 0.0062, material)

    # Skin under the hair
    azimuth, elevation = sphere(200, 400)
    skin = head_point(azimuth, elevation, False)
    normal = head_normal(azimuth, elevation)
    inside = smoothstep(0.0, 0.07, np.sin(elevation) - hairline(azimuth))
    grid("scalp", skin + normal * (inside[..., None] * 0.045 - 0.02), principled("scalp", tuple(c * 0.4 for c in HAIR), 0.9))

    # Eyebrows
    for x0, _ in EYES:
        n = 1500
        s = rng.uniform(-1, 1, n)
        x = x0 + math.copysign(1, x0) * 0.03 + s * 0.215
        z = 0.535 - 0.075 * s ** 2 + 0.02 * s * math.copysign(1, x0) + rng.uniform(-1, 1, n) * 0.033 * (1 - 0.6 * s ** 2)
        elevation = np.arcsin(z)
        width = np.cos(elevation) ** 0.82 * (0.84 + 0.17 * z)
        azimuth = np.arcsin(np.clip(x / width, -1, 1))
        root, normal = head_point(azimuth, elevation), head_normal(azimuth, elevation)
        out = np.stack((np.full(n, math.copysign(1, x0)), np.zeros(n), 0.35 - 0.8 * s * math.copysign(1, x0)), -1)
        out -= normal * (out * normal).sum(-1, keepdims=True)
        t = np.linspace(0, 1, 5)[None, :, None]
        brow = root[:, None] + 0.085 * (out[:, None] * t + normal[:, None] * 0.55 * t * (1.3 - t))
        strands("brow", brow, 0.0055, material)


def build_head():
    azimuth, elevation = sphere(700, 1200)
    points = head_point(azimuth, elevation)
    x, z = points[..., 0], points[..., 2]
    front = np.cos(azimuth) > 0
    line = z - mouth_line(x)
    lips = front * smoothstep(0.34, 0.28, np.abs(x)) * smoothstep(0.066, 0.046, np.abs(line))
    gap = front * smoothstep(0.34, 0.28, np.abs(x)) * smoothstep(0.016, 0.004, np.abs(line))
    blush = front * (0.30 * np.exp(-((np.abs(x) - 0.45) / 0.17) ** 2 - ((z + 0.30) / 0.16) ** 2)
                     + 0.25 * np.exp(-(x / 0.15) ** 2 - ((z + 0.26) / 0.12) ** 2))
    paint = SKIN + (np.array((0.82, 0.27, 0.16)) - SKIN) * blush[..., None]
    paint = paint + (LIPS - paint) * 0.55 * lips[..., None]
    paint = paint + (LIPS * 0.25 - paint) * gap[..., None]
    skin = principled("skin", None, 0.48, subsurface=0.35)
    grid("head", points, skin, paint)

    # Eyes, looking at the viewer whatever the head does
    white = principled("eye", None, 0.25, coat=1.0)
    lid = principled("lid", tuple(SKIN * 0.92), 0.5, subsurface=0.3)
    gaze = Vector((-0.34, -1, 0.02)).normalized()
    azimuth, elevation = sphere(300, 600)
    unit = directions(azimuth, elevation)
    angle = np.arccos(np.clip(unit @ np.array(gaze), -1, 1))
    iris = smoothstep(0.60, 0.56, angle)
    rim = np.exp(-((angle - 0.55) / 0.05) ** 2)
    pupil = smoothstep(0.31, 0.27, angle)
    streaks = 0.5 + 0.5 * np.sin(np.arctan2(unit[..., 2], unit[..., 0]) * 34)
    tint = np.array((0.070, 0.105, 0.165)) * (0.8 + 0.5 * smoothstep(0.3, 0.55, angle) + 0.25 * streaks)[..., None]
    tint = tint * (1 - 0.75 * rim[..., None])
    paint = np.array((0.90, 0.90, 0.92)) * (1 - iris[..., None]) + tint * iris[..., None]
    paint = paint * (1 - pupil[..., None]) + 0.004 * pupil[..., None]
    for x0, z0 in EYES:
        width = math.cos(math.asin(z0)) ** 0.82 * (0.84 + 0.17 * z0)
        centre = np.array((x0, -math.sqrt(width ** 2 - x0 ** 2) + 0.10, z0))
        grid("eye", centre + unit * EYE_RADIUS, white, paint)
        # Upper lid: the part of a slightly larger ball above a tilted plane
        a, e = np.meshgrid(np.linspace(-math.pi, math.pi, 200, endpoint=False), np.linspace(0, 0.80, 60))
        cap = np.stack((np.sin(e) * np.cos(a), np.sin(e) * np.sin(a), np.cos(e)), -1)
        turn = np.array(Matrix.Rotation(math.radians(-4), 3, "X") @ Matrix.Rotation(math.radians(6 * np.sign(x0)), 3, "Y"))
        grid("lid", centre + cap @ turn.T * EYE_RADIUS * 1.07, lid)

    # Ears
    ear = principled("ear", tuple(SKIN * 0.97), 0.5, subsurface=0.35)
    azimuth, elevation = sphere(120, 240)
    unit = directions(azimuth, elevation)
    for side in (-1, 1):
        flat = unit * np.array((0.075, 0.17, 0.25))
        hollow = np.exp(-((unit[..., 1] + 0.15) / 0.5) ** 2 - ((unit[..., 2] - 0.1) / 0.5) ** 2) * (unit[..., 0] > 0)
        flat[..., 0] -= hollow * 0.09
        turn = np.array(Matrix.Rotation(math.radians(-28), 3, "Z"))
        shape = flat @ turn.T
        shape[..., 0] *= side
        grid("ear", shape + np.array((side * 0.87, 0.10, -0.06)), ear)

    # Neck
    a, h = np.meshgrid(np.linspace(-math.pi, math.pi, 100, endpoint=False), np.linspace(-1.6, -0.6, 40))
    r = 0.36 + 0.10 * np.clip((-1.05 - h) / 0.4, 0, 1) ** 2
    grid("neck", np.stack((r * np.sin(a), 0.08 - r * np.cos(a), h), -1), ear)


def build_shirt():
    shirt = principled("shirt", SHIRT, 0.62)
    shirt.node_tree.nodes["Principled BSDF"].inputs["Sheen Weight"].default_value = 0.08
    a, s = np.meshgrid(np.linspace(-math.pi, math.pi, 300, endpoint=False), np.linspace(0, 1, 200))
    # Radius and height from the collar over the shoulders down the chest
    drop = np.array((0, 0.03, 0.08, 0.16, 0.30, 0.50, 0.72, 1.0))
    wide = np.interp(s, drop, (0.40, 0.45, 0.47, 0.62, 0.92, 1.06, 1.08, 1.10))
    deep = np.interp(s, drop, (0.40, 0.45, 0.47, 0.54, 0.62, 0.70, 0.76, 0.80))
    high = np.interp(s, drop, (-1.12, -1.07, -1.12, -1.20, -1.42, -1.95, -2.60, -3.60))

    def soften(v):
        padded = np.pad(v, ((8, 8), (0, 0)), "edge")
        return sum(padded[i:i + len(v)] for i in range(17)) / 17

    collar = smoothstep(0.10, 0.16, s)
    wide, deep, high = (v + (soften(v) - v) * collar for v in (wide, deep, high))
    grid("shirt", np.stack((wide * np.sin(a), 0.08 - deep * np.cos(a), high), -1), shirt)

    # Upper arms
    azimuth, elevation = sphere(100, 200)
    unit = directions(azimuth, elevation)
    for side in (-1, 1):
        turn = np.array(Matrix.Rotation(math.radians(-14 * side), 3, "Y"))
        grid("arm", unit * np.array((0.36, 0.38, 1.10)) @ turn.T + np.array((side * 0.98, 0.10, -2.42)), shirt)


def build_shovel():
    steel = principled("steel", (0.62, 0.66, 0.70), 0.30, 0.85)
    wood = principled("wood", None, 0.55, coat=0.2)
    # Blade: rounded at the shaft, slightly pointed at the tip, curved across
    v, u = np.meshgrid(np.linspace(0, 1, 160), np.linspace(-1, 1, 121), indexing="ij")
    half = 0.44 * np.clip(v / 0.10, 0, 1) ** 0.45 * np.sqrt(np.clip(1 - np.clip((v - 0.62) / 0.38, 0, 1) ** 2.4, 0, 1))
    x = u * half
    y = 0.42 * x ** 2 + 0.10 * (v - 0.4) ** 2 - 0.05 * np.exp(-(x / 0.07) ** 2) * smoothstep(0.75, 0.1, v)
    blade = grid("blade", np.stack((x, y, v * 1.15), -1), steel, wrap=False)
    solid = blade.modifiers.new("thick", "SOLIDIFY")
    solid.thickness = 0.035
    parts = [blade]

    def tube(name, radius, low, high, material, paint=False):
        h, a = np.meshgrid(np.linspace(low, high, 400), np.linspace(-math.pi, math.pi, 80, endpoint=False), indexing="ij")
        colour = None
        if paint:
            grain = 0.5 + 0.5 * np.sin(a * 7 + 1.5 * np.sin(h * 3) + 0.6 * np.sin(h * 11))
            colour = np.array((0.34, 0.135, 0.040)) * (0.62 + 0.55 * grain)[..., None]
        shape = np.stack((radius * np.cos(a), radius * np.sin(a), h), -1)
        parts.append(grid(name, shape, material, colour))

    tube("socket", 0.088, -0.42, 0.16, steel)
    tube("shaft", 0.070, -4.2, -0.30, wood, True)
    return parts


def render_figure(work, size, samples):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    rng = np.random.default_rng(7)
    build_head()
    build_hair(rng)
    head = Matrix.Rotation(math.radians(4), 4, "Y") @ Matrix.Rotation(math.radians(20), 4, "Z")
    for obj in scene.collection.objects:
        if obj.name.split(".")[0] != "neck":
            obj.matrix_world = head
    before = set(scene.collection.objects)
    build_shirt()
    for obj in set(scene.collection.objects) - before:
        obj.matrix_world = Matrix.Rotation(math.radians(10), 4, "Z")
    shovel = Matrix.Translation((1.32, 0.95, 0.10)) @ Matrix.Rotation(math.radians(24), 4, "Y") \
        @ Matrix.Rotation(math.radians(-14), 4, "Z") @ Matrix.Scale(0.84, 4)
    for part in build_shovel():
        part.matrix_world = shovel

    def light(location, energy, colour, extent):
        data = bpy.data.lights.new("light", "AREA")
        data.energy, data.color, data.size = energy, colour, extent
        obj = bpy.data.objects.new("light", data)
        scene.collection.objects.link(obj)
        obj.location = location
        obj.rotation_euler = (Vector((0, 0, -0.2)) - Vector(location)).to_track_quat("-Z", "Y").to_euler()

    light((-3.5, -6, 4.5), 520, (1, 0.95, 0.87), 2.6)   # sun
    light((5, -5, 0.5), 110, (0.80, 0.88, 1), 4)        # fill
    light((4.5, 4, 3.5), 520, (1, 0.72, 0.42), 1.8)     # warm rims
    light((-4.5, 3.5, 3), 480, (1, 0.80, 0.52), 1.8)
    scene.world = bpy.data.worlds.new("sky")
    scene.world.use_nodes = True
    sky = scene.world.node_tree.nodes["Background"]
    sky.inputs[0].default_value = (0.95, 0.90, 0.88, 1)
    sky.inputs[1].default_value = 0.42

    camera = bpy.data.objects.new("camera", bpy.data.cameras.new("camera"))
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera.data.lens = 100
    width = 4.75  # edge length of the canvas at the head
    camera.location = (0.31, -width * 100 / 36, -0.16)
    camera.rotation_euler = (math.radians(90), 0, 0)

    scene.render.engine = "CYCLES"
    scene.cycles.samples = samples
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 5
    scene.render.resolution_x = scene.render.resolution_y = size
    scene.render.film_transparent = True
    scene.view_settings.view_transform = "Standard"
    scene.render.filepath = str(work / "figure.png")
    bpy.ops.render.render(write_still=True)
    with Image.open(work / "figure.png") as image:
        return image.convert("RGBA")


def draw_background(size, colours=((196, 62, 22), (246, 146, 36), (255, 214, 110)), glow_strength=0.75):
    y, x = np.mgrid[0:size, 0:size].astype("float32") / size

    def mix(a, b, t):
        return a + (b - a) * t[..., None]

    top, middle, bottom = (np.array(c, "float32") for c in colours)
    t = np.clip((y - 0.14) / 0.72, 0, 1) * 2
    image = np.where((t < 1)[..., None], mix(top, middle, t), mix(middle, bottom, np.clip(t - 1, 0, 1)))
    glow = np.exp(-((x - 0.5) ** 2 + (y - 0.46) ** 2) / 0.045)
    image = mix(image, np.array((255, 240, 180), "float32"), glow * glow_strength)
    return Image.fromarray(image.clip(0, 255).astype("uint8")).convert("RGBA")


def add_shadow(figure):
    size = figure.width
    alpha = figure.getchannel("A").resize((size // 4, size // 4))
    alpha = alpha.filter(ImageFilter.GaussianBlur(size * 0.004)).resize((size, size), Image.Resampling.BILINEAR)
    shadow = Image.new("RGBA", figure.size, (70, 22, 4, 0))
    shadow.putalpha(alpha.point(lambda v: v // 2))
    result = Image.new("RGBA", figure.size)
    result.alpha_composite(shadow, (0, round(size * 0.008)))
    result.alpha_composite(figure)
    return result


def crop_visible(image):
    margin = image.width * 18 // 108
    return image.crop((margin, margin, image.width - margin, image.height - margin))


def compose(figure, background):
    full = background.copy()
    full.alpha_composite(figure)
    return crop_visible(full)


def export(figure, background):
    def save(image, path, size):
        path.parent.mkdir(parents=True, exist_ok=True)
        image.resize((size, size), Image.Resampling.LANCZOS).save(path, optimize=True)

    def rounded(image, radius):
        mask = Image.new("L", (image.width * 2,) * 2)
        ImageDraw.Draw(mask).rounded_rectangle((0, 0, mask.width - 1, mask.height - 1), mask.width * radius, fill=255)
        image = image.copy()
        image.putalpha(mask.resize(image.size, Image.Resampling.LANCZOS))
        return image

    visible = compose(figure, background)
    res = REPO / "android/app/src/main/res"
    for density, factor in DENSITIES.items():
        folder = res / f"mipmap-{density}"
        save(figure, folder / "ic_launcher_foreground.png", round(108 * factor))
        save(background.convert("RGB"), folder / "ic_launcher_background.png", round(108 * factor))
        save(rounded(visible, 0.22), folder / "ic_launcher.png", round(48 * factor))
        save(rounded(visible, 0.5), folder / "ic_launcher_round.png", round(48 * factor))

    # iOS 18 and later: the system puts its own dark background behind the
    # dark icon and colours the tinted one, which has to be greyscale.
    appiconset = REPO / "ios/Assets.xcassets/AppIcon.appiconset"
    cut = crop_visible(figure)
    black = Image.new("RGBA", cut.size, (0, 0, 0, 255))
    black.alpha_composite(cut)
    save(visible.convert("RGB"), appiconset / "AppIcon.png", 1024)
    save(cut, appiconset / "AppIcon-Dark.png", 1024)
    save(black.convert("L"), appiconset / "AppIcon-Tinted.png", 1024)

    def entry(filename, luminosity=None):
        image = {"filename": filename, "idiom": "universal", "platform": "ios", "size": "1024x1024"}
        if luminosity:
            image["appearances"] = [{"appearance": "luminosity", "value": luminosity}]
        return image

    info = {"author": "xcode", "version": 1}
    (appiconset / "Contents.json").write_text(json.dumps({
        "images": [entry("AppIcon.png"), entry("AppIcon-Dark.png", "dark"), entry("AppIcon-Tinted.png", "tinted")],
        "info": info,
    }, indent=2) + "\n")
    (appiconset.parent / "Contents.json").write_text(json.dumps({"info": info}, indent=2) + "\n")
    for size in SAILFISH_SIZES:
        save(rounded(visible, 0.22), REPO / f"packaging/icons/sailfishos/{size}x{size}/legacyclonk.png", size)
    save(rounded(visible, 0.22), REPO / "docs/website/icon.png", 192)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--size", type=int, default=1536, help="edge length of the rendered 108 dp canvas")
    parser.add_argument("--samples", type=int, default=64)
    parser.add_argument("--preview", type=pathlib.Path, help="only write the icon to this file")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        figure = render_figure(pathlib.Path(work), args.size, args.samples)
    figure, background = add_shadow(figure), draw_background(args.size)
    if args.preview:
        compose(figure, background).save(args.preview)
    else:
        export(figure, background)


if __name__ == "__main__":
    main()
