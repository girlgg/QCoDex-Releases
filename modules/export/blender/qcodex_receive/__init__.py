"""从可信目录接收一次离线交付，或连接到当前集合持续接收实时更新。"""
from pathlib import Path

import bpy
import time

bl_info = {
    "name": "QCoDex Receive",
    "author": "QCoDex",
    "version": (1, 4, 0),
    "blender": (4, 5, 0),
    "location": "File > Import > QCoDex",
    "category": "Import-Export",
}


def append_project(path, target):
    # 只请求工程根集合。Text、图片、骨架及 LOD 都由该集合引用。
    before = set(bpy.data.user_map())
    try:
        with bpy.data.libraries.load(str(path), link=False) as (source, result):
            roots = [name for name in source.collections if name.startswith("QCoDex ")]
            if len(roots) != 1:
                raise ValueError("Expected exactly one QCoDex root collection")
            result.collections = roots
        root = result.collections[0]
        if not root or not root.get("qcodex_source") or not root.get("qcodex_sources"):
            raise ValueError("Missing QCoDex source metadata")
        if any(child.get("qcodex_source") == root["qcodex_source"] for child in target.children):
            raise ValueError("Source already present. Select another collection to keep both versions.")
        target.children.link(root)
        return root
    except Exception:
        bpy.data.batch_remove(ids=list(set(bpy.data.user_map()) - before))
        raise


def projects(folder):
    # 只处理用户明确选定目录中的发布文件，不递归扫描工程或暂存区。
    for path in folder.glob("*.blend"):
        if path.is_file() and not path.is_symlink() and path.with_suffix(".sources.json").is_file():
            stat = path.stat()
            yield path, (stat.st_mtime_ns, stat.st_size, stat.st_ino)


class QCODEX_OT_receive(bpy.types.Operator):
    """Wait for the next QCoDex .blend in a trusted export directory. Esc cancels"""
    bl_idname = "import_scene.qcodex_receive"
    bl_label = "Receive next QCoDex project"
    bl_options = {'UNDO'}

    directory: bpy.props.StringProperty(subtype='DIR_PATH', name="Trusted QCoDex output folder")
    timer = None

    def invoke(self, context, event):
        context.window_manager.fileselect_add(self)
        return {'RUNNING_MODAL'}

    def execute(self, context):
        self.folder = Path(bpy.path.abspath(self.directory))
        self.target = context.collection
        self.scene = context.scene
        if not self.directory or not self.folder.is_dir() or not self.target or self.target.library:
            self.report({'ERROR'}, "Choose a trusted directory and a writable collection")
            return {'CANCELLED'}
        self.existing = dict(projects(self.folder))
        self.next_poll = time.monotonic()
        self.timer = context.window_manager.event_timer_add(1.0, window=context.window)
        context.window_manager.modal_handler_add(self)
        self.report({'INFO'}, f"Waiting for QCoDex in {self.folder} (Esc to cancel)")
        return {'RUNNING_MODAL'}

    def cancel(self, context):
        if self.timer is not None:
            context.window_manager.event_timer_remove(self.timer)
            self.timer = None

    def modal(self, context, event):
        if event.type == 'ESC' or context.scene != self.scene:
            self.cancel(context)
            return {'CANCELLED'}
        if event.type != 'TIMER' or time.monotonic() < self.next_poll or context.mode != 'OBJECT':
            return {'PASS_THROUGH'}
        self.next_poll = time.monotonic() + 0.8
        try:
            import msvcrt
            lock = self.folder / ".qcodex-export.lock"
            if not lock.exists():
                return {'PASS_THROUGH'}
            # 与 Export::lock_output 使用同一文件的首字节。发布或回滚期间不读取。
            with lock.open("r+b") as handle:
                try:
                    msvcrt.locking(handle.fileno(), msvcrt.LK_NBLCK, 1)
                except OSError:
                    return {'PASS_THROUGH'}
                changed = [p for p, stamp in projects(self.folder) if self.existing.get(p) != stamp]
                if not changed:
                    return {'PASS_THROUGH'}
                if len(changed) != 1:
                    raise ValueError("Multiple deliveries detected. Choose a dedicated output folder.")
                if self.target != self.scene.collection and self.target not in self.scene.collection.children_recursive:
                    raise ValueError("The destination collection is no longer in the current scene")
                root = append_project(changed[0], self.target)
        except Exception as error:
            self.cancel(context)
            self.report({'ERROR'}, str(error))
            return {'CANCELLED'}
        self.cancel(context)
        self.report({'INFO'}, f"Added {root.name} to {self.target.name}. Project not saved.")
        return {'FINISHED'}


from .live import LiveSession
from .map_import import QCODEX_OT_map

session = None


def disconnect(*args):
    global session
    if session:
        session.close()
        session = None


def tick():
    if not session:
        return None
    try:
        session.poll()
        return 0.1
    except Exception:
        disconnect()
        raise


class QCODEX_OT_live(bpy.types.Operator):
    """Connect a trusted local directory to the active collection or disconnect"""
    bl_idname = "import_scene.qcodex_live"
    bl_label = "QCoDex Live Connect"

    directory: bpy.props.StringProperty(subtype='DIR_PATH', name="Trusted QCoDex output folder")

    def invoke(self, context, event):
        if session:
            disconnect()
            return {'FINISHED'}
        context.window_manager.fileselect_add(self)
        return {'RUNNING_MODAL'}

    def execute(self, context):
        global session
        try:
            session = LiveSession(Path(bpy.path.abspath(self.directory)), context.collection)
        except Exception as error:
            self.report({'ERROR'}, str(error))
            return {'CANCELLED'}
        if not bpy.app.timers.is_registered(tick):
            bpy.app.timers.register(tick)
        self.report({'INFO'}, f"Connected to {context.collection.name}. Save changes manually.")
        return {'FINISHED'}


bpy.app.handlers.persistent(disconnect)


def menu(self, context):
    self.layout.operator(QCODEX_OT_map.bl_idname, text="QCoDex Map (.qcmap)")
    self.layout.operator(QCODEX_OT_live.bl_idname, text="QCoDex Disconnect" if session else "QCoDex Live Connect...")
    self.layout.operator(QCODEX_OT_receive.bl_idname, text="QCoDex (Receive next .blend)")


def register():
    bpy.app.handlers.load_pre.append(disconnect)
    bpy.utils.register_class(QCODEX_OT_map)
    bpy.utils.register_class(QCODEX_OT_live)
    bpy.utils.register_class(QCODEX_OT_receive)
    bpy.types.TOPBAR_MT_file_import.append(menu)


def unregister():
    disconnect()
    bpy.app.handlers.load_pre.remove(disconnect)
    if bpy.app.timers.is_registered(tick):
        bpy.app.timers.unregister(tick)
    bpy.utils.unregister_class(QCODEX_OT_live)
    bpy.utils.unregister_class(QCODEX_OT_map)
    bpy.types.TOPBAR_MT_file_import.remove(menu)
    bpy.utils.unregister_class(QCODEX_OT_receive)
