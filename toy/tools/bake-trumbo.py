#!/usr/bin/env python3
"""Bakes Trumbo's 3D Builds model into toy/backends/shared/trumbo_mesh.hpp.

The Partdown sources are in toy/assets/trumbo/. Export every body listed by
--list as an STL in its own axes (NAME.stl, mm), then:

  pip install numpy scipy trimesh fast-simplification embreex
  python3 toy/tools/bake-trumbo.py STL_DIR

Bones follow the joints of main.asm; meshes are thinned to a triangle budget.
"""
import pathlib
import re
import sys

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "toy/assets/trumbo"
OUT = ROOT / "toy/backends/shared/trumbo_mesh.hpp"

# Not drawn: the neck post. The simulator draws haunches, feet and toes itself,
# because he can stand up; leave those lines out of body.part before exporting
# it. Left copies share the right part's mesh.
SKIP = {"neck", "toes_r", "toes_l"}
TWIN = {"toes_l": "toes_r", "fingers_l": "fingers_r", "eye_l": "eye_r", "iris_l": "iris_r", "pupil_l": "pupil_r",
        "glint_l": "glint_r", "lid_l": "lid_r", "ear_root_l": "ear_root_r", "arm_l": "arm_r", "arm2_l": "arm2_r",
        "paw_l": "paw_r", "bracelet_l": "bracelet_r"}
BUDGET = {"body": 1500, "belly": 220, "head": 1900, "jaw": 420, "tongue": 120, "collar": 480, "medal": 130,
          "gimbal": 90, "ear_r": 460, "ear_l": 460, "ear_pad_r": 150, "ear_pad_l": 150, "eye_r": 320, "iris_r": 200,
          "pupil_r": 130, "glint_r": 40, "lid_r": 170, "brow_r": 90, "brow_l": 90, "paw_r": 330, "fingers_r": 200,
          "bracelet_r": 130, "rim": 330, "tip": 330, "tail_tip": 220}
# These bend in the simulator, so their flat areas need short edges too.
SOFT = {"ear", "ear_pad"}
COLOUR = {"belly": 1, "fingers": 1, "rim": 2, "bracelet": 2, "medal": 2, "collar": 3, "tongue": 4, "ear_pad": 4,
          "eye": 5, "iris": 6, "pupil": 7, "glint": 5, "lid": 8, "brow": 9, "tail_tip": 9}


def colour(name):
    return COLOUR.get(name, COLOUR.get(re.sub(r"_[rl]$", "", name), 0))


def parse():
    text = (SRC / "main.asm.txt").read_text()
    uses = {m[1]: (m[2], dict((k, float(v)) for k, v in re.findall(r"(\w+): (-?[\d.]+)", m[3])))
            for m in re.finditer(r'use (\w+) = part\("(\w+)\.part"(.*)\)', text)}
    joints, limits = [], []
    for m in re.finditer(r"joint (\w+) = (fixed|revolute)\((\w+)\.(\w+), (\w+)\.(\w+),(.*)\)", text):
        follows = re.search(r"follows: (\w+)", m[7])
        reach = re.search(r"limit: (-?[\d.]+)\.\.(-?[\d.]+) deg, at: (-?[\d.]+)", m[7])
        if reach and not follows:
            limits.append(tuple(map(float, reach.groups())))
        joints.append((m[1], m[2], m[3], m[4], m[5], m[6], follows[1] if follows else None))
    return uses, joints, limits


def frame(uses, body, name):
    part, args = uses[body]
    text = (SRC / f"{part}.part.txt").read_text()
    params = {m[1]: float(m[2]) for m in re.finditer(r"param (\w+): \w+ = (-?[\d.]+)", text)} | args
    m = re.search(rf"frame {name} = place\(origin: \[(.*?)\], z: \[(.*?)\], x: \[(.*?)\]\)", text)
    row = lambda s: np.array([float(eval(e, {}, params)) for e in s.split(",")])  # own files only
    o, z, x = (row(g) for g in m.groups())
    z = z / np.linalg.norm(z)
    x = x - z * x.dot(z)
    x /= np.linalg.norm(x)
    return o, np.stack([x, np.cross(z, x), z], 1)


def thin(path, budget, drop=None, size=0):
    import fast_simplification
    import trimesh
    mesh = trimesh.load_mesh(path)
    mesh.merge_vertices()
    if drop is not None:
        mesh.update_faces(~drop(mesh.triangles_center))
        mesh.remove_unreferenced_vertices()
    v, f = np.asarray(mesh.vertices), np.asarray(mesh.faces)
    if len(f) > budget:
        v, f = fast_simplification.simplify(v.astype(np.float32), f, target_count=budget)
    if size:
        v, f = trimesh.remesh.subdivide_to_size(v, f, size)
        flat = trimesh.Trimesh(v, f)
        v, f = np.asarray(flat.vertices), np.asarray(flat.faces)
    n = np.cross(v[f[:, 1]] - v[f[:, 0]], v[f[:, 2]] - v[f[:, 0]])
    area = np.linalg.norm(n, axis=1)
    keep = area > 1e-4
    f, n, area = f[keep], n[keep], area[keep]
    unit = n / area[:, None]
    around = [[] for _ in v]
    for i, tri in enumerate(f):
        for a in tri:
            around[a].append(i)
    points, index = {}, []
    for i, tri in enumerate(f):
        for a in tri:  # smooth across soft edges, split at creases over 50 degrees
            near = [j for j in around[a] if unit[j].dot(unit[i]) > 0.64]
            s = n[near].sum(0)
            s /= np.linalg.norm(s)
            key = tuple(np.round(v[a] * 100).astype(int)) + tuple(np.round(s * 100).astype(int))
            index.append(points.setdefault(key, len(points)))
    return list(points), index


def shade(bones, meshes, verts, tris):
    """How open the sky is above every vertex, 0..100, in the rest pose.

    Ears, arms and tail move too far to cast a lasting shadow on the rest.
    """
    import trimesh
    points, normals = verts[:, :3] / 100, verts[:, 3:] / 100
    scene, seen, roam = [], {}, re.compile(r"^(ear|arm|paw|fingers|bracelet|tail)")
    world = []
    for parent, joint, mesh, _, at, rest, axis, name, angle in bones:
        c, k = np.cos(np.radians(angle)), axis / np.linalg.norm(axis)
        cross = np.array([[0, -k[2], k[1]], [k[2], 0, -k[0]], [-k[1], k[0], 0]])
        turn = c * np.eye(3) + (1 - c) * np.outer(k, k) + np.sin(np.radians(angle)) * cross
        r, t = turn @ rest, at
        if parent >= 0:
            r, t = world[parent][0] @ r, world[parent][0] @ t + world[parent][1]
        world.append((r, t))
        if mesh < 0:
            continue
        _, first, tri, count = list(meshes.values())[mesh]
        index = tris[tri * 3:(tri + count) * 3].reshape(-1, 3)
        used = index.max() + 1
        solid = trimesh.Trimesh(points[first:first + used] @ r.T + t, index, process=False)
        scene.append((bool(roam.match(name)), solid))
        seen.setdefault(mesh, (first, used, solid, normals[first:first + used] @ r.T))
    k = np.arange(96) + 0.5
    phi, z = np.arccos(1 - 2 * k / 96), k * 2.399963
    sphere = np.stack([np.cos(z) * np.sin(phi), np.sin(z) * np.sin(phi), np.cos(phi)], 1)
    out = np.full(len(verts), 100)
    still = [m for moves, m in scene if not moves]
    for first, used, solid, n in seen.values():
        blockers = trimesh.util.concatenate(still + ([] if any(solid is m for m in still) else [solid]))
        weight = np.clip(n @ sphere.T, 0, None)
        v, d = np.nonzero(weight > 0.05)
        start = np.asarray(solid.vertices)[v] + n[v] * 0.9
        spot, ray, _ = blockers.ray.intersects_location(start, sphere[d], multiple_hits=False)
        near = np.clip(1 - np.linalg.norm(spot - start[ray], axis=1) / 45, 0, 1)
        dark = np.zeros(weight.shape)
        dark[v[ray], d[ray]] = near ** 0.5
        out[first:first + used] = np.round(100 * (1 - (dark * weight).sum(1) / weight.sum(1)))
    return out


def main():
    uses, joints, limits = parse()
    if sys.argv[1] == "--list":
        print(*[b for b in uses if b not in SKIP and b not in TWIN])
        return
    stl = pathlib.Path(sys.argv[1])
    order, driven = ["body"], []
    for name, kind, *_, follows in joints:
        if kind == "revolute" and not follows:
            driven.append(name)
    meshes, bones, verts, tris = {}, [], [], []

    def mesh_of(body):
        if body in SKIP:
            return -1
        body = TWIN.get(body, body)
        if body not in meshes:
            part, args = uses[body]
            drop = None
            if part == "link":  # the cup is always filled by the next ball
                drop = lambda c: np.linalg.norm(c + [0, args["len"], 0], axis=1) < args["rn"] + 0.7
            points, index = thin(stl / f"{body}.stl", BUDGET.get(body, 230), drop, 11 if part in SOFT else 0)
            meshes[body] = (len(meshes), len(verts), len(tris) // 3, len(index) // 3)
            verts.extend(points)
            tris.extend(index)
        return meshes[body][0]

    bones.append((-1, -1, mesh_of("body"), 0, np.zeros(3), np.eye(3), np.array([0, 0, 1.0]), "body", 0.0))
    for name, kind, a, fa, b, fb, follows in joints:
        oa, ra = frame(uses, a, fa)
        ob, rb = frame(uses, b, fb)
        assert not ob.any(), b
        order.append(b)
        joint = -1 if kind == "fixed" else driven.index(follows or name)
        bones.append((order.index(a), joint, mesh_of(b), colour(b), oa, ra @ rb.T, ra[:, 2], b,
                      0.0 if joint < 0 else limits[joint][2]))
    num = lambda xs: ",".join(f"{x:.5g}f" if "." in f"{x:.5g}" or "e" in f"{x:.5g}" else f"{x:.5g}.f" for x in xs)
    out = ["#pragma once", "// Generated by toy/tools/bake-trumbo.py from toy/assets/trumbo. Do not edit.",
           "#include <cstdint>", "namespace companion3d::trumbo_rig {",
           "enum Joint{" + ",".join(driven) + ",jointCount};",
           "enum BoneId{" + ",".join("b_" + b[7] for b in bones) + ",boneCount};",
           "// Model axes: millimetres, z up, facing -y. Rows of r are the bone's rest rotation in its parent.",
           "struct Bone{int8_t parent,joint,mesh,colour;float at[3],r[9],axis[3];};",
           "inline constexpr Bone bones[]={"]
    for p, j, m, c, o, r, ax, name, _ in bones:
        out.append(f"{{{p},{j},{m},{c},{{{num(o)}}},{{{num(r.ravel())}}},{{{num(ax)}}}}},")
    out += ["};", "// Degrees: lowest, highest, at rest.", "inline constexpr float limits[jointCount][3]={"]
    out.append(",".join("{" + num(l) + "}" for l in limits) + "};")
    out += ["struct Part{uint16_t vertex,triangle,count;};", "inline constexpr Part parts[]={"]
    out.append(",".join(f"{{{v},{t},{c}}}" for _, v, t, c in meshes.values()) + "};")
    light = shade(bones, meshes, np.array(verts), np.array(tris))
    out.append("// Position in 1/100 mm, normal in 1/100, light that reaches it in 1/100.")
    out.append("inline constexpr int16_t vertices[][7]={")
    rows = ["{" + ",".join(map(str, (*p, a))) + "}" for p, a in zip(verts, light)]
    out += [",".join(rows[i:i + 8]) + "," for i in range(0, len(rows), 8)]
    out += ["};", "// Corners, counted from the part's first vertex.", "inline constexpr uint16_t corners[]={"]
    out += [",".join(map(str, tris[i:i + 40])) + "," for i in range(0, len(tris), 40)]
    out += ["};", "}", ""]
    OUT.write_text("\n".join(out))
    total = sum(meshes[TWIN.get(b[7], b[7])][3] for b in bones if b[2] >= 0)
    print(f"{len(bones)} bones, {len(meshes)} meshes, {len(verts)} vertices, {total} triangles drawn, {OUT.stat().st_size // 1024} KB")


main()
