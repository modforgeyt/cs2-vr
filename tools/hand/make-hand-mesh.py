#!/usr/bin/env python3
"""Turns the hand of the WebXR input profiles into src/AfxHookSource2/MirvVrHandMesh.h.

    make-hand-mesh.py <right.glb> > MirvVrHandMesh.h

right.glb is dist/profiles/generic-hand/right.glb of the npm package @webxr-input-profiles/assets
1.0.20 (MIT, Copyright (c) 2019 Amazon). Only its shape, its joints and what each joint moves are
taken; gloves, skin, colours and the way it closes round things are the mod's own."""
import json, struct, sys

data = open(sys.argv[1], 'rb').read()
n = struct.unpack('<I', data[12:16])[0]
j, raw = json.loads(data[20:20 + n]), data[28 + n:]

def read(i):
    a = j['accessors'][i]; v = j['bufferViews'][a['bufferView']]
    kind = {5121: 'B', 5123: 'H', 5125: 'I', 5126: 'f'}[a['componentType']]; many = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}[a['type']]
    form = '<%d%s' % (many, kind); step = v.get('byteStride') or struct.calcsize(form); at = v.get('byteOffset', 0) + a.get('byteOffset', 0)
    return [struct.unpack_from(form, raw, at + k * step) for k in range(a['count'])]

p = j['meshes'][0]['primitives'][0]; a = p['attributes']
at, joint, share = read(a['POSITION']), read(a['JOINTS_0']), read(a['WEIGHTS_0'])
index = [i[0] for i in read(p['indices'])]
# One point for each place: the file has more, for its pictures.
first, same, points = {}, [], []
for i, q in enumerate(at):
    k = tuple(round(x * 1e5) for x in q)
    if k not in first:
        first[k] = len(points)
        points.append((k, [(joint[i][m], round(share[i][m] * 255)) for m in range(4)]))
    same.append(first[k])
tris = [tuple(same[i] for i in index[k:k + 3]) for k in range(0, len(index), 3)]
tris = [t for t in tris if len(set(t)) == 3]

def turned(q, v):
    x, y, z, w = q
    t = [2 * (y * v[2] - z * v[1]), 2 * (z * v[0] - x * v[2]), 2 * (x * v[1] - y * v[0])]
    return [v[0] + w * t[0] + y * t[2] - z * t[1], v[1] + w * t[1] + z * t[0] - x * t[2], v[2] + w * t[2] + x * t[1] - y * t[0]]

def rows(items, each=16):
    return ',\n'.join('    ' + ', '.join(items[k:k + each]) for k in range(0, len(items), each))

print('''#pragma once

// The shape of a right hand, made by tools/hand/make-hand-mesh.py from the "generic-hand" of
// @webxr-input-profiles/assets 1.0.20: MIT License, Copyright (c) 2019 Amazon. See THIRD-PARTY.md.
// Points are hundredths of a millimetre.

#include <stdint.h>

namespace MirvVrHandMesh {

const int kPoints = %d, kTriangles = %d, kJoints = 25;

// Where each joint is, and which way the back of the hand looks there: the wrist, then for the
// thumb and each finger its bone in the palm, its joints and its tip.
const float kJoint[kJoints][3] = {''' % (len(points), len(tris)))
nodes = j['nodes']; order = j['skins'][0]['joints']
print(rows(['{ %.5ff, %.5ff, %.5ff }' % tuple(nodes[i]['translation']) for i in order], 4))
print('};\nconst float kBack[kJoints][3] = {')
print(rows(['{ %.4ff, %.4ff, %.4ff }' % tuple(turned(nodes[i]['rotation'], [0, 1, 0])) for i in order], 4))
print('};\nconst int16_t kAt[kPoints][3] = {')
print(rows(['{%d,%d,%d}' % q for q, _ in points]))
print('};\n// Up to four joints that move it, and how much of 255 each does.\nconst uint8_t kMoved[kPoints][8] = {')
print(rows(['{%s}' % ','.join('%d,%d' % m for m in w) for _, w in points], 8))
print('};\nconst uint16_t kTriangle[kTriangles][3] = {')
print(rows(['{%d,%d,%d}' % t for t in tris]))
print('};\n\n} // namespace MirvVrHandMesh')
