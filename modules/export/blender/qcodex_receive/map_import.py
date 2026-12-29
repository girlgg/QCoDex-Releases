"""从一份离线地图交付建立共享 Mesh 和按来源分区的静态放置。"""
from contextlib import ExitStack
import hashlib
import json
import math
from pathlib import Path
import struct
from tempfile import TemporaryDirectory

import bpy
from bpy_extras.io_utils import ImportHelper
from mathutils import Matrix

from .writer import geometry


def attachment(path, entry, role, extension, stack):
    matches = [f for f in entry["files"] if f["role"] == role]
    if len(matches) != 1:
        raise ValueError(f"Expected one {role} attachment")
    info = matches[0]
    local = path.with_suffix(extension)
    if info["path"] != local.name or local.is_symlink() or local.resolve().parent != path.resolve().parent:
        raise ValueError(f"Invalid {role} path")
    stream = stack.enter_context(local.open("rb"))
    if stream.seek(0, 2) != info["bytes"]:
        raise ValueError(f"Incorrect {role} size")
    stream.seek(0)
    digest = hashlib.sha256()
    for block in iter(lambda: stream.read(1024 * 1024), b""):
        digest.update(block)
    if digest.hexdigest() != info["sha256"]:
        raise ValueError(f"Changed {role} attachment")
    stream.seek(0)
    return stream


def read_layout(stream, entry, scale):
    magic, stride, count = struct.unpack("<4sIQ", stream.read(16))
    if (magic != b"QCI1" or stride != 80 or count != entry["placements"]
            or count != entry["direct"] + entry["models"] or not count):
        raise ValueError("Invalid QCI1 header")
    for number in range(count):
        index, proto, binding, part, layer, flags, source, stable, *m = struct.unpack("<8I12f", stream.read(80))
        if (index != number or proto >= len(entry["prototypes"]) or part >= len(entry["partitions"])
                or layer != int(number >= entry["direct"]) or flags or not all(map(math.isfinite, m))
                or binding != 0xffffffff or source != 0xffffffff or stable != 0xffffffff):
            raise ValueError(f"Invalid placement {number}")
        matrix = Matrix((m[:4], m[4:8], m[8:], (0, 0, 0, 1)))
        matrix.translation *= scale
        if not matrix.determinant():
            raise ValueError(f"Singular placement {number}")
        yield index, proto, part, matrix
    if stream.read(1):
        raise ValueError("Unexpected layout data")


def map_materials(stream, data, created):
    """校验连续图像范围，按颜色空间共享内嵌图像。"""
    if stream.read(4) != b"QCT1":
        raise ValueError("Invalid QCT1 header")
    records = data["images"]
    end = stream.seek(0, 2)
    cursor = 4
    for row in records:
        size = row["bytes"]
        if size < 0 or row["offset"] != (cursor if size else 0) or cursor + size > end:
            raise ValueError("Invalid map texture range")
        cursor += size
    if cursor != end:
        raise ValueError("Unexpected texture data")
    materials, cache = [], {}
    with TemporaryDirectory() as folder:
        def image(index, color):
            if index == -1:
                return None
            if not 0 <= index < len(records):
                raise ValueError("Invalid texture reference")
            row = records[index]
            if not row["bytes"]:
                return None
            key = index, color
            if key not in cache:
                stream.seek(row["offset"])
                path = Path(folder, f"{index}.png")
                path.write_bytes(stream.read(row["bytes"]))
                value = bpy.data.images.load(str(path), check_existing=False)
                created.append(value)
                value.name = row["name"] or f"Texture_{index}"
                value.colorspace_settings.name = "sRGB" if color else "Non-Color"
                value.alpha_mode = 'CHANNEL_PACKED'
                value.pack()
                value.buffers_free()
                value.filepath_raw = f"//{index}.png"
                value["qc_source"] = row["asset_id"]
                cache[key] = value
            return cache[key]

        for record in data["materials"]:
            mat = bpy.data.materials.new(record["key"])
            materials.append(mat)
            created.append(mat)
            mat.use_nodes = True
            mat["qc_native"] = json.dumps(record["native_fields"], ensure_ascii=False)
            mat["qc_slots"] = json.dumps(record["textures"])
            nodes = mat.node_tree.nodes
            link = mat.node_tree.links.new
            shader = nodes.get("Principled BSDF")
            shader.location = (200, 350)
            nodes.get("Material Output").location = (600, 350)
            linked = set()
            def sample(index, role):
                tex = image(index, role == "base_color")
                if not tex:
                    return None
                node = nodes.new("ShaderNodeTexImage")
                node.label = role
                node.image = tex
                node.location = (-750 - 350 * (len(linked) // 5), 600 - 310 * (len(linked) % 5))
                linked.add(index)
                return node.outputs["Color"]

            for role, socket in (("base_color", "Base Color"), ("normal", "Normal"),
                                 ("roughness", "Roughness"), ("mask", "Alpha")):
                value = sample(record[role], role)
                if value is None:
                    continue
                if role == "normal":
                    normal = nodes.new("ShaderNodeNormalMap")
                    normal.location = (-200, 180)
                    link(value, normal.inputs["Color"])
                    value = normal.outputs["Normal"]
                elif role == "mask":
                    red = nodes.new("ShaderNodeSeparateColor")
                    red.location = (-350, -330)
                    link(value, red.inputs[0])
                    clip = nodes.new("ShaderNodeMath")
                    clip.operation = 'GREATER_THAN'
                    clip.location = (-120, -330)
                    clip.inputs[1].default_value = 0.5
                    link(red.outputs[0], clip.inputs[0])
                    value = clip.outputs[0]
                elif role == "base_color" and record["occlusion"] != -1:
                    ao = sample(record["occlusion"], "occlusion")
                    if ao is not None:
                        mix = nodes.new("ShaderNodeMixRGB")
                        mix.blend_type = 'MULTIPLY'
                        mix.location = (-200, 500)
                        mix.inputs[0].default_value = 1
                        link(value, mix.inputs[1])
                        link(ao, mix.inputs[2])
                        value = mix.outputs[0]
                link(value, shader.inputs[socket])
            for slot in record["textures"]:
                if slot["image"] not in linked:
                    sample(slot["image"], f"Slot {slot['slot']}")
    if any(i < -1 or i >= len(materials) for i in data["slots"]):
        raise ValueError("Invalid map material")
    return [None if i == -1 else materials[i] for i in data["slots"]]


def import_map(path, target, unit_scale):
    """候选集合校验并装配完成后才链接到用户选择的父集合。"""
    path = Path(path)
    entry = json.loads(path.read_text(encoding="utf8"))
    v2 = entry["schema"] == "qcodex.map/2"
    if (not v2 and entry["schema"] != "qcodex.map/1") or len(entry["files"]) != 2 + v2:
        raise ValueError("Unsupported map package")
    if any(child.get("qc_map") == entry["asset_id"] for child in target.children):
        raise ValueError("Map already imported here. Choose another collection.")
    scale = 1 / (entry["units_per_meter"] * unit_scale)
    if not math.isfinite(scale) or scale <= 0:
        raise ValueError("Invalid map units")
    with ExitStack() as stack:
        stream = attachment(path, entry, "geometry", ".qcgeo", stack)
        layout = attachment(path, entry, "layout", ".qci", stack)
        before = set(bpy.data.meshes)
        created = []
        try:
            root = bpy.data.collections.new("QCoDex " + path.stem)
            created.append(root)
            root["qc_map"] = entry["asset_id"]
            root["qc_placements"] = entry["placements"]
            root["qc_diagnostics"] = json.dumps(entry["diagnostics"])
            groups = []
            for index, label in enumerate(entry["partitions"]):
                group = bpy.data.collections.new(f"{index:04d} {label}")
                created.append(group)
                root.children.link(group)
                groups.append(group)
            slots = []
            cover = set()
            if v2:
                textures = attachment(path, entry, "textures", ".qctex", stack)
                slots = map_materials(textures, entry["surfaces"], created)
                cover = set(entry["ground_cover"])
                if any(not 0 <= i < entry["models"] for i in cover):
                    raise ValueError("Invalid ground cover placement")
            meshes = []
            for item in entry["meshes"]:
                mesh = geometry(stream, f"Mesh_{item['source_index']}", scale)
                if len(mesh.vertices) != item["vertices"] or len(mesh.polygons) != item["triangles"]:
                    raise ValueError("Geometry count mismatch")
                mesh["qc_slot"] = item["slot"]
                if v2:
                    if not 0 <= item["slot"] < len(slots):
                        raise ValueError("Invalid map slot")
                    material = slots[item["slot"]]
                    if material:
                        mesh.materials.append(material)
                meshes.append(mesh)
            if stream.read(1):
                raise ValueError("Unexpected geometry data")
            for index, proto, part, matrix in read_layout(layout, entry, scale):
                definition = entry["prototypes"][proto]
                if not definition["meshes"]:
                    raise ValueError(f"Empty prototype {proto}")
                for sub, mesh_index in enumerate(definition["meshes"]):
                    if not 0 <= mesh_index < len(meshes):
                        raise ValueError("Invalid mesh reference")
                    obj = bpy.data.objects.new(f"P{proto}_{index}_{sub}", meshes[mesh_index])
                    created.append(obj)
                    if index - entry["direct"] in cover:
                        obj["qc_ground_cover"] = True
                    obj["qc_placement"] = index
                    obj["qc_prototype"] = proto
                    obj["qc_lod"] = definition["lod"]
                    obj.rotation_mode = "QUATERNION"
                    obj.matrix_basis = matrix
                    actual = obj.matrix_basis
                    if any(abs(actual[i][j] - matrix[i][j]) > 1e-4 * max(1, abs(matrix[i][j]))
                           for i in range(3) for j in range(4)):
                        raise ValueError(f"Unrepresentable transform at placement {index}")
                    groups[part].objects.link(obj)
            if len(meshes) != len({obj.data for obj in created if isinstance(obj, bpy.types.Object)}):
                raise ValueError("Map library contains unplaced meshes")
            target.children.link(root)
            return root
        except Exception:
            bpy.data.batch_remove(created + list(set(bpy.data.meshes) - before))
            raise


class QCODEX_OT_map(bpy.types.Operator, ImportHelper):
    """Rebuild a trusted QCoDex static map in the active collection"""
    bl_idname = "import_scene.qcodex_map"
    bl_label = "QCoDex Map"
    bl_options = {'UNDO'}
    filename_ext = ".qcmap"
    filter_glob: bpy.props.StringProperty(default="*.qcmap", options={'HIDDEN'})

    def execute(self, context):
        try:
            root = import_map(self.filepath, context.collection, context.scene.unit_settings.scale_length)
        except Exception as error:
            self.report({'ERROR'}, str(error))
            return {'CANCELLED'}
        issues = len(json.loads(root["qc_diagnostics"]))
        self.report({'WARNING'} if issues else {'INFO'},
                    f"{root.name}: {root['qc_placements']} placements, {issues} source diagnostics. Save to keep changes.")
        return {'FINISHED'}
