"""Run with Blender --background --factory-startup --python this_file.

Dimensions below are in SolarEngine centimeters. Assimp imports FBX in meters
then multiplies by 100. FBX is Y-up; Assimp converts it to left-handed space.
The generated +X axis and YZ rotation ring match TransformGizmoBase picking.
"""

import math
from pathlib import Path

import bmesh
import bpy


def box(vertices, faces, minimum, maximum):
    start = len(vertices)
    vertices.extend(
        (maximum[0] if i & 1 else minimum[0],
         maximum[1] if i & 2 else minimum[1],
         maximum[2] if i & 4 else minimum[2])
        for i in range(8)
    )
    faces.extend(tuple(start + i for i in face) for face in (
        (0, 2, 3, 1), (4, 5, 7, 6), (0, 1, 5, 4),
        (2, 6, 7, 3), (0, 4, 6, 2), (1, 3, 7, 5),
    ))


def shaft(vertices, faces, begin, end, radius_begin, radius_end, segments=24):
    start = len(vertices)
    for x, radius in ((begin, radius_begin), (end, radius_end)):
        for i in range(segments):
            angle = 2.0 * math.pi * i / segments
            vertices.append((x, radius * math.cos(angle), radius * math.sin(angle)))
    for i in range(segments):
        j = (i + 1) % segments
        faces.append((start + i, start + j, start + segments + j, start + segments + i))
    faces.append(tuple(start + i for i in reversed(range(segments))))
    faces.append(tuple(start + segments + i for i in range(segments)))


def export(name, vertices, faces):
    # Blender Z-up -> FBX Y-up -> Assimp left-handed Y-up.
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([(x * 0.01, z * 0.01, y * 0.01) for x, y, z in vertices], [], faces)
    mesh.update()
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=0.0000001)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bmesh.ops.triangulate(bm, faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    uv = mesh.uv_layers.new(name="UVMap")
    for polygon in mesh.polygons:
        for index in polygon.loop_indices:
            point = mesh.vertices[mesh.loops[index].vertex_index].co
            uv.data[index].uv = (point.x * 100.0 + 0.5, point.y * 100.0 + 0.5)
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    output = Path(__file__).resolve().parent / (name + ".fbx")
    bpy.ops.export_scene.fbx(
        filepath=str(output), use_selection=True, object_types={"MESH"},
        axis_forward="-Z", axis_up="Y", apply_unit_scale=True,
        apply_scale_options="FBX_SCALE_UNITS", bake_space_transform=True,
        use_mesh_modifiers=True, mesh_smooth_type="FACE", bake_anim=False,
        add_leaf_bones=False, use_custom_props=False,
    )
    print(f"{name}: {len(mesh.vertices)} vertices, {len(mesh.polygons)} triangles -> {output}")
    bpy.data.objects.remove(obj, do_unlink=True)
    bpy.data.meshes.remove(mesh)


def main():
    # This script is intended for a fresh background process, not an open scene.
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 1.0
    vertices, faces = [], []
    shaft(vertices, faces, 0.15, 0.78, 0.018, 0.018)
    shaft(vertices, faces, 0.78, 1.0, 0.07, 0.0)
    export("GizmoTranslationAxis", vertices, faces)
    vertices, faces = [], []
    shaft(vertices, faces, 0.15, 0.88, 0.018, 0.018)
    box(vertices, faces, (0.83, -0.06, -0.06), (0.95, 0.06, 0.06))
    export("GizmoScaleAxis", vertices, faces)
    vertices, faces = [], []
    segments, sides = 96, 8
    for i in range(segments):
        angle = 2.0 * math.pi * i / segments
        for j in range(sides):
            section = 2.0 * math.pi * j / sides
            radius = 0.85 + 0.018 * math.cos(section)
            vertices.append((0.018 * math.sin(section), radius * math.cos(angle), radius * math.sin(angle)))
    for i in range(segments):
        for j in range(sides):
            faces.append((i * sides + j, ((i + 1) % segments) * sides + j,
                          ((i + 1) % segments) * sides + (j + 1) % sides, i * sides + (j + 1) % sides))
    export("GizmoRotationRing", vertices, faces)
    vertices, faces = [], []
    box(vertices, faces, (0.20, 0.20, -0.008), (0.42, 0.42, 0.008))
    export("GizmoPlane", vertices, faces)
    vertices, faces = [], []
    box(vertices, faces, (-0.07, -0.07, -0.07), (0.07, 0.07, 0.07))
    export("GizmoCenter", vertices, faces)


if __name__ == "__main__":
    main()
