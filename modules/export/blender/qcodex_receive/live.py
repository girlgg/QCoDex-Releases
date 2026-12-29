"""用户选定的本机目录绑定一个工程，所有 bpy 修改在主线程完成。"""
import ctypes as ct
import hashlib
import json
from pathlib import Path
import re
import time

import bpy
import numpy as np
import struct
from .writer import populate


class Conflict(Exception):
    pass


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def validate(path, manifest):
    files = {}
    images = set()
    for entry in manifest["files"]:
        file = (path.parent / entry["path"]).resolve(strict=True)
        if (not file.is_relative_to(path.parent) or file.stat().st_size != entry["bytes"]
                or file in files or digest(file) != entry["sha256"]):
            raise ValueError("Invalid attachment " + file.name)
        files[file] = entry
        if entry["role"] == "dependency":
            images.add(file)
    relation = path.with_suffix(".composition.json")
    if relation.exists() != manifest["assembly"] or (manifest["assembly"] and relation not in files):
        raise ValueError("Incomplete composition")
    graph = json.loads(relation.read_bytes()) if manifest["assembly"] else {}
    mappings = {n["id"]: n.get("bone_map") for n in graph.get("nodes", [])}
    blocks, signatures = [], {}
    # 仅在接收端拼回供原写入器和内嵌 Text 使用的来源记录。几何直接按部件读取。
    with path.with_suffix(".sources.json").open("xb") as output:
        output.write(b"[")
        for i in range(manifest["lod_count"] * manifest["parts"]):
            geometry, source, skin = (path.parent / f"{i}.{ext}" for ext in ("qcgeo", "source", "bindings"))
            if any(f not in files for f in (geometry, source, skin)):
                raise ValueError("Incomplete document")
            blocks.append(geometry)
            data = source.read_bytes()
            doc = json.loads(data)
            for name in doc["image_paths"]:
                if name and (path.parent / name).resolve(strict=True) not in images:
                    raise ValueError("Unverified texture")
            if not data.endswith(b'"meshes":[]}'):
                raise ValueError("Invalid source layout")
            output.write((b"," if i else b"") + data[:-3])
            output.write(skin.read_bytes())
            output.write(b"}")
            nodes = doc["node_ids"]
            signatures[str(i)] = hashlib.sha256(json.dumps([
                doc["asset_id"], doc["lod"], doc["scale"], files[geometry]["sha256"], files[skin]["sha256"],
                [(n, mappings[n]) for n in nodes], doc.get("skeleton") if not graph else None
            ], sort_keys=True).encode()).hexdigest()
        output.write(b"]")
    return blocks, signatures, {entry["path"]: entry["sha256"] for entry in files.values()
                                if entry["role"] == "dependency"}


def mesh_digest(obj):
    """工程侧比较可编辑的点、拓扑、属性和顶点组，保留对象变换与材质编辑。"""
    mesh = obj.data
    result = hashlib.sha256()
    for attr in sorted(mesh.attributes, key=lambda a: a.name):
        if attr.name.startswith((".select", ".hide")) or not len(attr.data):
            continue
        result.update(str((attr.name, attr.domain, attr.data_type, len(attr.data))).encode())
        prop = next((p for p in ("vector", "color", "value") if hasattr(attr.data[0], p)), None)
        if not prop:
            continue
        sample = getattr(attr.data[0], prop)
        width = len(sample) if hasattr(sample, "__len__") else 1
        dtype = np.bool_ if isinstance(sample, bool) else np.int32 if isinstance(sample, int) else np.float32
        values = np.empty(len(attr.data) * width, dtype=dtype)
        attr.data.foreach_get(prop, values)
        result.update(values)
    result.update(str([(g.name, g.lock_weight) for g in obj.vertex_groups]).encode())
    for vertex in mesh.vertices:
        for weight in vertex.groups:
            result.update(struct.pack("<IIf", vertex.index, weight.group, weight.weight))
    return result.hexdigest()


def unique(items, key):
    result = {}
    for item in items:
        identity = key(item)
        if identity in result:
            raise Conflict("Ambiguous managed data: " + str(identity))
        result[identity] = item
    return result


def parents(root):
    return unique((o for o in root.objects if "asset_id" in o), lambda o: o.get("node_id", 0))


def matrix(obj):
    return [v for row in obj.matrix_basis for v in row]


def pose(rig):
    return {b.name: [b.length] + [v for row in b.matrix_local for v in row] for b in rig.data.bones}


def merge(root, fresh, retained):
    # 所有覆盖检查先于工程写入。新建层和变更部件共用原有节点与骨架。
    old, new = parents(root), parents(fresh)
    rig = root.get("qcodex_rig")
    incoming = fresh.get("qcodex_rig")
    if (old.keys() != new.keys() or any(old[k]["asset_id"] != new[k]["asset_id"] for k in new)
            or bool(rig) != bool(incoming)
            or rig and [(b.name, b.get("identifier"), b.parent and b.parent.name) for b in rig.data.bones]
            != [(b.name, b.get("identifier"), b.parent and b.parent.name) for b in incoming.data.bones]):
        raise Conflict("Node or bone identity changed")
    modified = []
    if rig:
        baseline = json.loads(root.get("qcodex_pose", fresh["qcodex_pose"]))
        local, proposed = pose(rig), pose(incoming)
        for name, value in proposed.items():
            if name not in baseline:
                raise Conflict("Missing rig baseline")
            if not np.allclose(baseline[name], value, atol=1e-6):
                if not np.allclose(baseline[name], local[name], atol=1e-6):
                    raise Conflict("Locally edited rest pose: " + name)
                modified.append(name)
    frames = unique((o for o in root.objects if "qcodex_frame" in o), lambda o: o["qcodex_frame"])
    new_frames = unique((o for o in fresh.objects if "qcodex_frame" in o), lambda o: o["qcodex_frame"])
    if not frames and ("qcodex_pose" not in root or root.get("qcodex_legacy_frames")):
        new_frames = {}
    if frames.keys() != new_frames.keys():
        raise Conflict("Attachment frame identity changed")
    levels = unique((c for c in root.children if "lod" in c), lambda c: c["lod"])
    if sorted(levels) != list(root["qcodex_levels"]):
        raise Conflict("Managed LOD collections changed locally")
    objects = unique((o for c in levels.values() for o in c.objects if "mesh_index" in o),
                     lambda o: (o["lod"], o["node_id"], o["mesh_index"]))
    additions, replacements = [], []
    for layer in fresh.children:
        if layer["lod"] not in levels:
            additions.append(layer)
            continue
        for obj in layer.objects:
            key = (obj["lod"], obj["node_id"], obj["mesh_index"])
            dst = objects.get(key)
            if (not dst or dst.type != 'MESH' or dst.library or dst.data.library or dst.data.users != 1
                    or dst.data.shape_keys or dst.get("qcodex_mesh") != mesh_digest(dst)):
                raise Conflict("Local geometry or binding edits at " + str(key))
            retained[key] = obj.active_material
            replacements.append((dst, obj))
    if objects.keys() != retained.keys():
        raise Conflict("Existing surfaces changed identity or were removed")
    changes = {}
    # 新增层沿用现有层中可唯一匹配的材质及用户节点，歧义时保留新层原生绑定。
    materials = {}
    for layer in levels.values():
        for obj in layer.objects:
            original = obj.get("qcodex_material")
            if original and obj.type == 'MESH' and obj.active_material:
                materials.setdefault((obj.get("node_id"), original.get("logical_key")), set()).add((original, obj.active_material))
    for layer in additions:
        for obj in layer.objects:
            if obj.active_material:
                candidates = materials.get((obj["node_id"], obj.active_material.get("logical_key")), set())
                if len(candidates) == 1:
                    original, assigned = next(iter(candidates))
                    obj.active_material = assigned
                    obj["qcodex_material"] = original
            obj.parent = old[obj["node_id"]]
            for mod in obj.modifiers:
                if mod.type == 'ARMATURE':
                    mod.object = rig
    for key, src in retained.items():
        dst = objects.get(key)
        if not dst or dst.type != 'MESH':
            raise Conflict("Managed object removed or moved")
        mat = dst.active_material
        if not mat or not src or mat != dst.get("qcodex_material") or not mat.node_tree or mat.library:
            continue
        if mat.get("logical_key") != src["logical_key"]:
            raise Conflict("Material identity changed")
        nodes = unique((n for n in mat.node_tree.nodes if n.type == 'TEX_IMAGE' and "source_slot" in n),
                       lambda n: n["source_slot"])
        for n in src.node_tree.nodes:
            if n.type != 'TEX_IMAGE' or not n.image:
                continue
            local = nodes.get(n["source_slot"])
            if not local or local.image != local.get("qcodex_image"):
                continue
            image = local.image
            if image and (image.is_dirty or not image.packed_file or
                          hashlib.sha256(image.packed_file.data).hexdigest() != image.get("qcodex_digest")
                          or image.get("qcodex_digest") == n.image["qcodex_digest"]):
                continue
            changes[local] = n
    if modified:
        if rig.data.users != 1 or rig.data.library or not rig.visible_get():
            raise Conflict("Cannot update a shared or hidden armature")
        bpy.context.view_layer.objects.active = rig
        incoming.select_set(False)
        rig.select_set(True)
        bpy.ops.object.mode_set(mode="EDIT")
        for name in modified:
            bone = rig.data.edit_bones[name]
            bone.matrix = incoming.data.bones[name].matrix_local
            bone.length = incoming.data.bones[name].length
        bpy.ops.object.mode_set(mode="OBJECT")
        current = pose(rig)
        for name in modified:
            baseline[name] = current[name]
        root["qcodex_pose"] = json.dumps(baseline)
    elif rig and "qcodex_pose" not in root:
        root["qcodex_pose"] = fresh["qcodex_pose"]
        root["qcodex_legacy_frames"] = True
    for key, obj in frames.items():
        if matrix(obj) == list(obj.get("qcodex_basis", [])):
            obj.matrix_basis = new_frames[key].matrix_basis
            obj["qcodex_basis"] = matrix(obj)
    for dst, obj in replacements:
        # 替换数据块，保留对象上的用户变换、约束、修改器和材质分配。
        mesh = obj.data
        mesh.materials.clear()
        for material in dst.data.materials:
            mesh.materials.append(material)
        names = [group.name for group in obj.vertex_groups]
        was_bound = any(mod.type == 'ARMATURE' and mod.object == rig for mod in dst.modifiers)
        if not was_bound and not dst.vertex_groups and names and rig:
            dst.modifiers.new("Armature", 'ARMATURE').object = rig
        dst.data = mesh
        if not dst.vertex_groups:
            for name in names:
                dst.vertex_groups.new(name=name)
        dst["qcodex_mesh"] = mesh_digest(dst)
    for k, obj in old.items():
        if matrix(obj) == list(obj.get("qcodex_basis", [])):
            obj.matrix_basis = new[k].matrix_basis
            obj["qcodex_basis"] = matrix(obj)
    for node, src in changes.items():
        node.image = src.image
        node["qcodex_image"] = src.image
        if "image_key" in src:
            node["image_key"] = src["image_key"]
        color = src.outputs["Color"]
        if color.is_linked and not node.outputs["Color"].is_linked:
            shader = next((n for n in node.id_data.nodes if n.type == 'BSDF_PRINCIPLED'), None)
            if shader and not shader.inputs["Base Color"].is_linked:
                node.id_data.links.new(node.outputs["Color"], shader.inputs["Base Color"])
    for layer in additions:
        root.children.link(layer)
        fresh.children.unlink(layer)
    for key in ("qcodex_sources", "qcodex_composition"):
        if key in fresh:
            root[key] = fresh[key]


def previous_blocks(path, root, blocks, signatures):
    if not root:
        return {}
    if "qcodex_blocks" in root:
        return json.loads(root["qcodex_blocks"])
    # 1.1 工程只有整流摘要。只接纳能从新包完整证明的原有前缀，不将用户网格当成导入基线。
    docs = json.loads(path.with_suffix(".sources.json").read_bytes())
    relation = path.with_suffix(".composition.json")
    graph = json.loads(relation.read_bytes()) if relation.exists() else {}
    identity = [docs[0]["scale"], graph.get("weapon_skeleton"), graph.get("character_skeleton"),
                [(n["id"], n.get("bone_map")) for n in graph.get("nodes", [])], docs[0].get("skeleton")]
    if hashlib.sha256(json.dumps(identity, sort_keys=True).encode()).hexdigest() != root.get("qcodex_binding"):
        raise Conflict("Cannot match legacy source bindings")
    geometry, topology = hashlib.sha256(), hashlib.sha256()
    result = {}
    for i, doc in enumerate(docs):
        if doc["lod"] not in root["qcodex_levels"]:
            break
        geometry.update(blocks[i].read_bytes())
        topology.update(json.dumps([doc["asset_id"], doc["lod"], doc.get("node_ids"), doc["meshes"]],
                                   sort_keys=True, separators=(",", ":")).encode())
        result[str(i)] = signatures[str(i)]
    if geometry.hexdigest() != root.get("qcodex_geometry") or topology.hexdigest() != root.get("qcodex_topology"):
        raise Conflict("Legacy geometry changed. Send the original layers first")
    return result


def apply(path, revision, target):
    if digest(path) != revision:
        raise ValueError("Manifest changed")
    manifest = json.loads(path.read_bytes())
    if manifest["schema"] != "qcodex.live/2":
        raise ValueError("Update QCoDex and the Blender plugin together")
    source = manifest["asset_id"]
    matches = [c for c in target.children if c.get("qcodex_source") == source]
    if len(matches) > 1:
        raise Conflict("Multiple roots for this source")
    root = matches[0] if matches else None
    if root and root.get("qcodex_revision") == revision:
        return "unchanged"
    blocks, signatures, image_hashes = validate(path, manifest)
    previous = previous_blocks(path, root, blocks, signatures)
    if root and (root.library or not previous
                 or not previous.keys() <= signatures.keys()):
        raise Conflict("Skeleton or layer structure changed. Choose another destination")
    changed = {int(i) for i, value in signatures.items() if previous.get(i) != value}
    before = set(bpy.data.user_map())
    active = bpy.context.view_layer.objects.active
    selected = list(bpy.context.selected_objects)
    try:
        for obj in selected:
            obj.select_set(False)
        retained = {}
        # 已打包且未编辑的相同图像无需再次解码/打包。
        packed = {}
        if root:
            for obj in root.all_objects:
                mat = obj.get("qcodex_material")
                if not mat or not mat.node_tree:
                    continue
                for node in mat.node_tree.nodes:
                    image = node.get("qcodex_image")
                    if image and image.packed_file and not image.is_dirty and image.get("qcodex_digest") not in packed:
                        key = image.get("qcodex_digest")
                        if hashlib.sha256(image.packed_file.data).hexdigest() == key:
                            packed[key] = image
        images = {name: packed[key] for name, key in image_hashes.items() if key in packed}
        fresh = populate(path, bpy.context.scene.collection, root, retained, blocks, changed, images)
        for mat in set(retained.values()) - {None}:
            for node in mat.node_tree.nodes:
                if node.type == 'TEX_IMAGE' and node.image and "qcodex_digest" not in node.image:
                    node.image["qcodex_digest"] = hashlib.sha256(node.image.packed_file.data).hexdigest()
        if fresh["qcodex_source"] != source:
            raise ValueError("Inconsistent root")
        for obj in parents(fresh).values():
            obj["qcodex_basis"] = matrix(obj)
        for obj in fresh.objects:
            if obj.type == 'ARMATURE':
                fresh["qcodex_rig"] = obj
                fresh["qcodex_pose"] = json.dumps(pose(obj))
            elif "qcodex_frame" in obj:
                obj["qcodex_basis"] = matrix(obj)
        for obj in fresh.all_objects:
            if obj.type == 'MESH':
                obj["qcodex_mesh"] = mesh_digest(obj)
            if obj.type == 'MESH' and obj.active_material:
                obj["qcodex_material"] = obj.active_material
                for n in obj.active_material.node_tree.nodes:
                    if n.type == 'TEX_IMAGE' and n.image:
                        n["qcodex_image"] = n.image
                        if "qcodex_digest" not in n.image:
                            n.image["qcodex_digest"] = hashlib.sha256(n.image.packed_file.data).hexdigest()
        if root:
            merge(root, fresh, retained)
            state = "updated"
        else:
            root = fresh
            state = "created"
            if target != bpy.context.scene.collection:
                target.children.link(root)
                bpy.context.scene.collection.children.unlink(root)
        root["qcodex_levels"] = sorted(c["lod"] for c in root.children if "lod" in c)
        root["qcodex_blocks"] = json.dumps(signatures)
        root["qcodex_revision"] = revision
        return state
    finally:
        if bpy.context.mode != 'OBJECT':
            bpy.ops.object.mode_set(mode='OBJECT')
        # 仅移除本次临时生成且未进入目标工程的 ID，保留用户已有孤立数据。
        temporary = set()
        for child in list(bpy.context.scene.collection.children):
            if child not in before and child != root:
                temporary.add(child)
                temporary.update(child.children_recursive)
                temporary.update(child.all_objects)
                bpy.context.scene.collection.children.unlink(child)
        if temporary:
            bpy.data.batch_remove(ids=temporary - before)
        bpy.context.view_layer.update()
        users = bpy.data.user_map()
        unused = set(users) - before
        while True:
            kept = {data for data in unused if users[data] - unused}
            if not kept:
                break
            unused -= kept
        if unused:
            bpy.data.batch_remove(ids=unused)
        for obj in bpy.context.selected_objects:
            obj.select_set(False)
        for obj in selected:
            obj.select_set(True)
        bpy.context.view_layer.objects.active = active


class LiveSession:
    def __init__(self, folder, target):
        if not target or target.library or not folder.is_dir():
            raise ValueError("Select a trusted directory and a writable collection")
        self.folder = folder.resolve()
        self.target = target
        self.pending = None
        self.connected = False
        k = self.kernel = ct.WinDLL("kernel32", use_last_error=True)
        k.CreateFileW.restype = k.CreateNamedPipeW.restype = ct.c_void_p
        handle = ct.c_void_p(k.CreateFileW(str(self.folder), 128, 7, None, 3, 0x02000000, None))
        info = (ct.c_uint32 * 13)()
        try:
            if not k.GetFileInformationByHandle(handle, info):
                raise ct.WinError(ct.get_last_error())
        finally:
            k.CloseHandle(handle)
        endpoint = fr"\\.\pipe\QCoDex.v1.blend.{info[7]}.{info[11]}.{info[12]}"
        # 双工、首实例、消息模式、非阻塞，拒绝远程客户端。
        self.pipe = ct.c_void_p(k.CreateNamedPipeW(endpoint, 0x80003, 15, 1, 16384, 16384, 0, None))
        if self.pipe.value == ct.c_void_p(-1).value:
            raise ct.WinError(ct.get_last_error())

    def close(self):
        if self.pipe:
            self.kernel.CloseHandle(self.pipe)
            self.pipe = None

    def poll(self):
        k, pipe = self.kernel, self.pipe
        if not self.connected:
            if not k.ConnectNamedPipe(pipe, None) and ct.get_last_error() != 535:
                if ct.get_last_error() != 536:
                    k.DisconnectNamedPipe(pipe)
                return
            self.connected = True
            self.deadline = time.monotonic() + 30
        count = ct.c_uint32()
        if not k.PeekNamedPipe(pipe, None, 0, None, ct.byref(count), None) or time.monotonic() > self.deadline:
            k.DisconnectNamedPipe(pipe)
            self.connected = False
            self.pending = None
            return
        if not count.value:
            return
        buf = ct.create_string_buffer(16384)
        if not k.ReadFile(pipe, buf, len(buf), ct.byref(count), None):
            self.deadline = 0
            return
        reply = dict(id="", revision="", state="error", project=bpy.data.filepath or "Untitled", message="", saved=False)
        try:
            request = json.loads(buf.raw[:count.value])
            action = request.pop("action")
            reply.update(id=request["id"], revision=request["revision"])
            name = request["file"]
            path = (self.folder / name).resolve(strict=True)
            if (not re.fullmatch(r"\.qcodex-staging-[0-9a-f]{32}/[^/\\:]+\.qcue", name)
                    or path.parent.parent != self.folder or path != self.folder / name):
                raise ValueError("Invalid staging path")
            if bpy.context.mode != 'OBJECT' or (self.target != bpy.context.scene.collection
                    and self.target not in bpy.context.scene.collection.children_recursive):
                raise Conflict("Return to Object Mode in the connected scene")
            if action == "offer":
                self.pending = request
                reply["state"] = "ready"
            elif action == "apply" and self.pending == request:
                self.pending = None
                reply["state"] = apply(path, request["revision"], self.target)
                reply["message"] = "Save the Blender project manually"
            else:
                raise ValueError("Unexpected Live Connect request")
        except Exception as exc:
            reply.update(state="conflict" if isinstance(exc, Conflict) else "error", message=str(exc)[:512])
        payload = json.dumps(reply, ensure_ascii=False).encode()
        self.deadline = time.monotonic() + 30
        if not k.WriteFile(pipe, payload, len(payload), ct.byref(count), None):
            self.deadline = 0
