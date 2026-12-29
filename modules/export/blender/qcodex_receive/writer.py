"""QCoDex 内嵌 Blender 写入器。实时与独立后台进程共用场景构建。"""
import json
from contextlib import ExitStack
import struct
import sys
from pathlib import Path

import bpy
import numpy as np
from mathutils import Matrix, Quaternion, Vector


def transform(value, scale):
    x, y, z, w = value["rotation"]
    return Matrix.LocRotScale(Vector(value["translation"]) * scale,
                              Quaternion((w, x, y, z)).normalized(), None)


def link(collection, name, data=None):
    obj = bpy.data.objects.new(name, data)
    collection.objects.link(obj)
    return obj


def skeleton(collection, source, scale):
    if not source or not source["bones"]:
        return None, []
    data = bpy.data.armatures.new("QCoDex")
    rig = link(collection, "Armature", data)
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bones = []
    for item in source["bones"]:
        bone = data.edit_bones.new(item.get("name") or item["identifier"])
        bone.tail = (0, max(scale * 0.1, 0.001), 0)
        bone.matrix = transform(item["reference_world"], scale)
        bones.append(bone)
    for bone, item in zip(bones, source["bones"]):
        if item.get("parent") is not None:
            bone.parent = bones[item["parent"]]
    names = [b.name for b in bones]
    bpy.ops.object.mode_set(mode="OBJECT")
    for name, item in zip(names, source["bones"]):
        data.bones[name]["identifier"] = item["identifier"]
    for frame in source.get("attachment_frames", []):
        obj = link(collection, frame["identifier"])
        obj["qcodex_frame"] = frame["identifier"]
        obj.empty_display_type = 'ARROWS'
        obj.parent = rig
        obj.parent_type = 'BONE'
        obj.parent_bone = names[frame["bone"]]
        # Blender 的骨骼父级原点在尾部，来源框架以头部为原点。
        obj.matrix_basis = Matrix.Translation((0, -data.bones[obj.parent_bone].length, 0)) @ transform(frame["local"], scale)
    return rig, names


def materials(doc, directory, images, cache):
    result = []
    for src in doc["materials"]:
        paths = {k: doc["image_paths"][i] if i is not None else None
                 for k, i in src["texture_slots"].items()}
        key = (src["logical_key"], tuple(paths.items()), src.get("base_color"),
               json.dumps(src["native_fields"], sort_keys=True))
        if key in cache:
            result.append(cache[key])
            continue
        mat = bpy.data.materials.new(src.get("name") or src["logical_key"])
        mat["logical_key"] = src["logical_key"]
        mat.use_nodes = True
        tree = mat.node_tree
        shader = next(n for n in tree.nodes if n.type == 'BSDF_PRINCIPLED')
        for row, (slot, relative) in enumerate(paths.items()):
            node = tree.nodes.new("ShaderNodeTexImage")
            node.location = (-650 - 340 * (row // 4), 250 - 340 * (row % 4))
            node.label = "Slot " + slot
            node["source_slot"] = int(slot)
            index = src["texture_slots"][slot]
            if index is not None:
                node["image_key"] = doc["image_keys"][index]
            if relative:
                if relative not in images:
                    image = bpy.data.images.load(str(directory / relative), check_existing=False)
                    image.pack()
                    if not image.packed_file:
                        raise RuntimeError("Cannot pack " + relative)
                    image.filepath = "//" + relative.replace("\\", "/")
                    images[relative] = image
                node.image = images[relative]
                if index == src.get("base_color"):
                    tree.links.new(node.outputs["Color"], shader.inputs["Base Color"])
        result.append(mat)
        cache[key] = mat
    return result


def geometry(stream, name, scale):
    def size():
        return struct.unpack("<Q", stream.read(8))[0]

    start = stream.tell()
    limit = stream.seek(0, 2)
    stream.seek(start)

    def channel(width, dtype="<f4"):
        count = size()
        if count * width * np.dtype(dtype).itemsize > limit - stream.tell():
            raise ValueError("Truncated geometry channel")
        return np.fromfile(stream, dtype=dtype, count=count * width).reshape((count, width))

    positions = channel(3)
    faces = channel(3, "<i4")
    normals = channel(3)
    tangents = channel(4)
    if (not len(positions) or not len(faces) or faces.min() < 0 or faces.max() >= len(positions)
            or len(normals) not in (0, len(positions)) or len(tangents) not in (0, len(positions))
            or not np.isfinite(positions).all()):
        raise ValueError("Invalid mesh indices or vertex channels")
    mesh = bpy.data.meshes.new(name)
    mesh.vertices.add(len(positions))
    mesh.vertices.foreach_set("co", (positions * scale).astype(np.float32).ravel())
    mesh.loops.add(faces.size)
    mesh.loops.foreach_set("vertex_index", faces.ravel())
    mesh.polygons.add(len(faces))
    mesh.polygons.foreach_set("loop_start", np.arange(0, faces.size, 3, dtype=np.int32))
    mesh.update(calc_edges=True)
    if len(normals):
        mesh.polygons.foreach_set("use_smooth", np.ones(len(faces), dtype=bool))
        mesh.normals_split_custom_set_from_vertices(normals)
        mesh.attributes.new("source_normal", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", normals.ravel())
    if len(tangents):
        mesh.attributes.new("source_tangent", "FLOAT_VECTOR", "POINT").data.foreach_set("vector", tangents[:, :3].copy().ravel())
        mesh.attributes.new("source_sign", "FLOAT", "POINT").data.foreach_set("value", tangents[:, 3].copy())
    for layer in range(size()):
        uv = channel(2)
        if len(uv) not in (0, len(positions)):
            raise ValueError("Invalid UV count")
        if len(uv):
            uv[:, 1] = 1 - uv[:, 1]
            target = mesh.uv_layers.new(name="UVMap" if layer == 0 else f"UVMap_{layer}", do_init=False)
            target.uv.foreach_set("vector", uv[faces.ravel()].ravel())
    for layer in range(size()):
        rgba = channel(4, "u1")
        if len(rgba) not in (0, len(positions)):
            raise ValueError("Invalid color count")
        if len(rgba):
            target = mesh.color_attributes.new(name=f"Color_{layer}", type="BYTE_COLOR", domain="POINT")
            target.data.foreach_set("color_srgb", (rgba.astype(np.float32) / 255).ravel())
    return mesh


def bind(obj, skin, mapping, rig, names):
    if not skin:
        return
    groups = {}
    for vertex, (joints, weights) in enumerate(zip(skin["joints"], skin["weights"])):
        combined = {}
        for joint, weight in zip(joints, weights):
            if weight > 0:
                bone = mapping[joint]
                combined[bone] = combined.get(bone, 0.0) + weight
        for bone, weight in combined.items():
            if bone not in groups:
                groups[bone] = obj.vertex_groups.new(name=names[bone])
            groups[bone].add([vertex], weight, 'REPLACE')
    obj.modifiers.new("Armature", 'ARMATURE').object = rig


def populate(path, target, previous=None, retained=None, blocks=None, changed=None, images=None):
    root = bpy.data.collections.new("QCoDex " + path.stem)
    target.children.link(root)

    def metadata(kind):
        file = path.with_suffix("." + kind + ".json")
        root["qcodex_" + kind] = bpy.data.texts.load(str(file), internal=True)
        with file.open(encoding="utf8") as stream:
            return json.load(stream)

    docs = metadata("sources")
    graph = metadata("composition") if path.with_suffix(".composition.json").exists() else None
    scale = docs[0]["scale"]
    root["qcodex_source"] = (graph.get("selection_id") or graph["root"]) if graph else docs[0]["asset_id"]
    source = (graph.get("character_skeleton") or graph.get("weapon_skeleton")) if graph else docs[0].get("skeleton")
    rig, names = skeleton(root, source, scale)
    nodes = {n["id"]: n for n in graph["nodes"]} if graph else {}
    images = {} if images is None else images
    cache, levels, parents = {}, {}, {}
    for node, instance in nodes.items():
        if instance["role"] == "definition":
            continue
        parent = link(root, instance.get("name") or instance["slot"])
        parent["node_id"] = node
        parent["asset_id"] = instance["asset_id"]
        parent["role"] = instance["role"]
        parent["slot"] = instance["slot"]
        parent.rotation_mode = 'QUATERNION'
        parent.matrix_basis = transform(instance["placement"], scale)
        parents[node] = parent
    if not graph:
        parents[0] = link(root, path.stem)
        parents[0]["asset_id"] = docs[0]["asset_id"]
    with ExitStack() as streams:
        if blocks is None:
            stream = streams.enter_context((path.parent / "geometry.bin").open("rb"))
        for number, doc in enumerate(docs):
            lod = doc["lod"]
            if previous and number not in changed:
                mats = materials(doc, path.parent, images, cache)
                for index, item in enumerate(doc["meshes"]):
                    material = doc["model_slots"][item["material_slot"]].get("material")
                    for node in doc["node_ids"] if graph else [0]:
                        retained[lod, node, index] = mats[material] if material is not None else None
                continue
            if blocks is not None:
                streams.close()
                stream = streams.enter_context(blocks[number].open("rb"))
            if lod not in levels:
                collection = bpy.data.collections.new(f"LOD_{lod}")
                collection["lod"] = lod
                collection.hide_viewport = collection.hide_render = bool(levels)
                root.children.link(collection)
                levels[lod] = collection
            instances = doc["node_ids"] if graph else [0]
            if not instances:
                raise ValueError("Missing geometry instance")
            mats = materials(doc, path.parent, images, cache)
            for index, item in enumerate(doc["meshes"]):
                mesh = geometry(stream, f"surface_{item['surface_index']}", scale)
                slot = item["material_slot"]
                material = doc["model_slots"][slot].get("material")
                if material is not None:
                    mesh.materials.append(mats[material])
                mesh["surface_index"] = item["surface_index"]
                mesh["material_slot"] = slot
                for n, node in enumerate(instances):
                    name = f"node_{node}_mesh_{index}_lod{lod}"
                    # 顶点组数据归 Mesh，重复放置的映射可能不同。
                    obj = link(levels[lod], name, mesh.copy() if n + 1 < len(instances) else mesh)
                    obj.parent = parents[node]
                    obj["node_id"] = node
                    obj["mesh_index"] = index
                    obj["lod"] = lod
                    bind(obj, item.get("skin"), nodes[node]["bone_map"] if graph else range(len(names)), rig, names)
            if blocks is not None and stream.read(1):
                raise ValueError("Unexpected trailing geometry")
        if blocks is None and stream.read(1):
            raise ValueError("Unexpected trailing geometry")
    return root


def build(path):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    populate(path, bpy.context.scene.collection)
    bpy.context.preferences.filepaths.save_version = 0
    if 'FINISHED' not in bpy.ops.wm.save_as_mainfile(filepath=str(path), relative_remap=False, compress=True):
        raise RuntimeError("Blender save failed")


if __name__ == "__main__":
    output = Path(sys.argv[sys.argv.index("--") + 1])
    try:
        build(output)
    except Exception as error:
        (output.parent / "blender-error.txt").write_text(str(error), encoding="utf8")
        raise
