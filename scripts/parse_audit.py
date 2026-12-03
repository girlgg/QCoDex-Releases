"""Basic asset parsing progress: real provider reads, sequential scans, SQLite checkpoints."""
import argparse
from collections import Counter
import contextlib
import ctypes
import datetime
import json
import os
from pathlib import Path
import signal
import sqlite3
import subprocess
import sys
import time

sys.dont_write_bytecode = True

ROOT = Path(__file__).resolve().parent.parent
APPLICATION_ID = 0x51435041
VERSION = 1
# Bump when report validation or publication semantics change; scheduling/lock waits do not invalidate reads.
DRIVER_REVISION = 1
LABELS = {"complete": "信息读取完成", "partial": "信息不完整", "structure_only": "仅结构",
          "raw_only": "仅原始载荷", "input_missing": "缺少输入", "unsupported": "尚不支持",
          "failed": "解析失败", "uninspected": "未检查"}
CURRENT_SOURCES_VIEW = """CREATE VIEW current_sources AS SELECT *,CASE WHEN state='done' AND
 (json_extract(signature,'$.schema','$.binary','$.stat') !=
    json_extract((SELECT value FROM meta WHERE key='signature'),'$.schema','$.binary','$.stat') OR
  COALESCE(json_extract(signature,'$.driver_revision'),1) !=
    COALESCE(json_extract((SELECT value FROM meta WHERE key='signature'),'$.driver_revision'),1) OR
  options!=(SELECT value FROM meta WHERE key='options'))
 THEN 'stale' ELSE state END AS current_state FROM sources WHERE present=1"""
SCHEMA = """
CREATE TABLE meta(key TEXT PRIMARY KEY,value TEXT NOT NULL);
CREATE TABLE runs(id INTEGER PRIMARY KEY,started TEXT NOT NULL,finished TEXT,state TEXT NOT NULL,
 signature TEXT NOT NULL,options TEXT NOT NULL,inventory_scope TEXT NOT NULL);
CREATE TABLE types(type_id TEXT PRIMARY KEY,native_name TEXT,display_name TEXT);
CREATE TABLE sources(path TEXT PRIMARY KEY,display_name TEXT,observation TEXT,present INTEGER NOT NULL DEFAULT 1,
 state TEXT NOT NULL DEFAULT 'uninspected',run_id INTEGER REFERENCES runs(id),signature TEXT,options TEXT,
 code TEXT,message TEXT,elapsed REAL,declared INTEGER,walked INTEGER,consumed_bytes INTEGER,
 structure_complete INTEGER,information_complete INTEGER,state_gap INTEGER,unresolved_bindings INTEGER,
 input_sha256 TEXT,reader_revision TEXT,components TEXT,dependency_snapshot TEXT);
CREATE TABLE records(path TEXT NOT NULL REFERENCES sources(path),ordinal INTEGER NOT NULL,type_id TEXT NOT NULL,
 native_key TEXT NOT NULL,status TEXT NOT NULL,checker TEXT NOT NULL,structure_verified INTEGER NOT NULL,
 header_bytes INTEGER NOT NULL,values_json TEXT NOT NULL,diagnostics_json TEXT NOT NULL,PRIMARY KEY(path,ordinal));
CREATE INDEX records_type_status ON records(type_id,status);
CREATE TABLE type_counts(path TEXT NOT NULL REFERENCES sources(path),type_id TEXT NOT NULL,status TEXT NOT NULL,
 assets INTEGER NOT NULL,PRIMARY KEY(path,type_id,status));
CREATE TABLE reasons(path TEXT NOT NULL REFERENCES sources(path),code TEXT NOT NULL,assets INTEGER NOT NULL,PRIMARY KEY(path,code));
""" + CURRENT_SOURCES_VIEW + ";" + """
CREATE VIEW current_records AS SELECT r.* FROM records r JOIN current_sources s USING(path) WHERE s.current_state='done';
CREATE VIEW current_type_counts AS SELECT r.* FROM type_counts r JOIN current_sources s USING(path) WHERE s.current_state='done';
"""


def dump(value):
    return json.dumps(value, ensure_ascii=False, separators=(",", ":"), allow_nan=False)


def now():
    return datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds")


def canonical(path):
    resolved = os.path.normcase(str(Path(path).resolve()))
    if os.name == "nt":
        # Product receipts can use GetFinalPathNameByHandle's extended prefix.
        # Resolve first, then compare the same Windows path spelling as inventory.
        if resolved.startswith("\\\\?\\unc\\"):
            resolved = "\\\\" + resolved[8:]
        elif resolved.startswith("\\\\?\\"):
            resolved = resolved[4:]
    return resolved


def stamp(path):
    try:
        s = Path(path).stat()
        return [s.st_size, s.st_mtime_ns, s.st_ctime_ns, s.st_dev, s.st_ino]
    except FileNotFoundError:
        return None


def snapshot(paths):
    return {canonical(p): stamp(p) for p in sorted(set(paths))}


def unchanged(value):
    return bool(value) and all(stamp(p) == s for p, s in json.loads(value).items())


@contextlib.contextmanager
def connect(path, write=False):
    if write:
        path.parent.mkdir(parents=True, exist_ok=True)
    db = sqlite3.connect(path.as_uri() + ("?mode=rwc" if write else "?mode=ro"), uri=True, timeout=30 if write else 0.25)
    db.row_factory = sqlite3.Row
    db.execute("PRAGMA foreign_keys=ON")
    try:
        if write and db.execute("PRAGMA user_version").fetchone()[0] == 0:
            if db.execute("PRAGMA application_id").fetchone()[0] or db.execute("SELECT 1 FROM sqlite_master WHERE type='table' LIMIT 1").fetchone():
                raise ValueError("输出数据库不是解析审计数据库")
            db.executescript("BEGIN IMMEDIATE;" + SCHEMA + f"PRAGMA application_id={APPLICATION_ID};PRAGMA user_version={VERSION};COMMIT;")
        if db.execute("PRAGMA application_id").fetchone()[0] != APPLICATION_ID or db.execute("PRAGMA user_version").fetchone()[0] != VERSION:
            raise ValueError("不支持的解析审计数据库版本")
        if write and db.execute("PRAGMA journal_mode=WAL").fetchone()[0].lower() != "wal":
            raise ValueError("解析审计进度数据库无法启用 WAL")
        if write and db.execute("SELECT sql FROM sqlite_master WHERE type='view' AND name='current_sources'").fetchone()[0] != CURRENT_SOURCES_VIEW:
            with db:
                db.execute("BEGIN IMMEDIATE")
                db.execute("DROP VIEW current_sources")
                db.execute(CURRENT_SOURCES_VIEW)
        yield db
    finally:
        db.close()


@contextlib.contextmanager
def query_budget(db):
    deadline = time.monotonic() + 5
    db.set_progress_handler(lambda: int(time.monotonic() > deadline), 1000)
    try:
        yield
    finally:
        db.set_progress_handler(None, 0)


def stop_process(process):
    if process.poll() is None:
        if os.name == "nt":
            subprocess.run(["taskkill", "/PID", str(process.pid), "/T", "/F"], stdout=subprocess.DEVNULL,
                           stderr=subprocess.DEVNULL, timeout=15, check=False)
        else:
            os.killpg(process.pid, signal.SIGKILL)
        process.wait(timeout=15)


class ReadFailure(Exception):
    def __init__(self, code, message):
        super().__init__(message)
        self.code = code


@contextlib.contextmanager
def memory_budget(process, mib):
    """Bound the actual known eager world expansion in the owned reader process."""
    if os.name != "nt":
        import resource
        resource.prlimit(process.pid, resource.RLIMIT_AS, (mib << 20, mib << 20))
        yield
        return
    from ctypes import wintypes
    class Basic(ctypes.Structure):
        _fields_ = [("process_time", ctypes.c_int64), ("job_time", ctypes.c_int64), ("flags", wintypes.DWORD),
                    ("minimum", ctypes.c_size_t), ("maximum", ctypes.c_size_t), ("active", wintypes.DWORD),
                    ("affinity", ctypes.c_size_t), ("priority", wintypes.DWORD), ("scheduling", wintypes.DWORD)]
    class Extended(ctypes.Structure):
        _fields_ = [("basic", Basic), ("io", ctypes.c_uint64 * 6), ("process_memory", ctypes.c_size_t),
                    ("job_memory", ctypes.c_size_t), ("process_peak", ctypes.c_size_t), ("job_peak", ctypes.c_size_t)]
    kernel = ctypes.WinDLL("kernel32", use_last_error=True)
    kernel.CreateJobObjectW.argtypes = [ctypes.c_void_p, wintypes.LPCWSTR]
    kernel.CreateJobObjectW.restype = wintypes.HANDLE
    kernel.SetInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
    kernel.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
    kernel.CloseHandle.argtypes = [wintypes.HANDLE]
    handle = kernel.CreateJobObjectW(None, None)
    if not handle:
        raise OSError(ctypes.get_last_error(), "Cannot create audit memory budget")
    try:
        limit = Extended()
        limit.basic.flags = 0x100 | 0x200 | 0x2000  # process/job memory, kill children on close
        limit.process_memory = limit.job_memory = mib << 20
        if not kernel.SetInformationJobObject(handle, 9, ctypes.byref(limit), ctypes.sizeof(limit)) or not kernel.AssignProcessToJobObject(handle, int(process._handle)):
            raise OSError(ctypes.get_last_error(), "Cannot apply audit memory budget")
        yield
    finally:
        kernel.CloseHandle(handle)


def invoke(command, scratch, timeout, memory_mib):
    """One owned process tree, finite deadline, one reusable temporary report."""
    stdout, stderr = scratch / f"report-{os.getpid()}.json", scratch / f"stderr-{os.getpid()}.txt"
    flags = {"creationflags": subprocess.CREATE_NEW_PROCESS_GROUP | subprocess.CREATE_NO_WINDOW} if os.name == "nt" else {"start_new_session": True}
    try:
        with stdout.open("wb") as out, stderr.open("wb") as err:
            process = subprocess.Popen(command, stdout=out, stderr=err, **flags)
            try:
                with memory_budget(process, memory_mib):
                    code = process.wait(timeout=timeout)
            except subprocess.TimeoutExpired:
                stop_process(process)
                raise ReadFailure("timeout", f"单文件读取超过 {timeout:g} 秒；未发布部分结果")
            except BaseException:
                stop_process(process)
                raise
        try:
            with stdout.open(encoding="utf-8-sig") as stream:
                result = json.load(stream)
        except (ValueError, OSError) as error:
            with stderr.open("rb") as stream:
                detail = stream.read(4096).decode("utf-8", errors="replace")
            try:
                diagnostic = json.loads(detail)
            except ValueError:
                diagnostic = None
            if isinstance(diagnostic, dict) and diagnostic.get("schema") == "qcodex.error/1":
                raise ReadFailure(diagnostic.get("code", "process_failed"), diagnostic.get("message", detail)) from error
            raise ReadFailure("process_failed" if code else "invalid_report", f"退出码 {code}: {detail or error}") from error
        if code or "error" in result or result.get("status") == "error":
            error = result.get("error", result)
            if not isinstance(error, dict):
                error = {"message": str(error)}
            raise ReadFailure(error.get("code", "process_failed"), error.get("message", f"退出码 {code}"))
        return result
    finally:
        stdout.unlink(missing_ok=True)
        stderr.unlink(missing_ok=True)


def validate_report(report, path):
    if report.get("schema") != "qcodex.parse-audit.source/1" or canonical(report["path"]) != path:
        raise ReadFailure("invalid_report", "报告版本或输入路径不匹配")
    declared, records = report["declared"], report["records"]
    if declared != len(records) or len({r["ordinal"] for r in records}) != declared:
        raise ReadFailure("invalid_report", "报告未保留全部声明资产或序号重复")
    if any(r["status"] not in LABELS or not 0 <= r["ordinal"] < declared for r in records):
        raise ReadFailure("invalid_report", "资产状态或序号无效")
    if report["information_complete"] and (not report["structure_complete"] or any(r["status"] != "complete" for r in records)):
        raise ReadFailure("invalid_report", "完整信息统计与资产明细矛盾")


def publish(db, path, report, elapsed, dependencies):
    counts = Counter((r["type_id"], r["status"]) for r in report["records"])
    reasons = Counter(code for r in report["records"] if r["status"] != "complete" for code in {d["code"] for d in r["diagnostics"]})
    with db:
        db.execute("DELETE FROM records WHERE path=?", (path,))
        db.execute("DELETE FROM type_counts WHERE path=?", (path,))
        db.execute("DELETE FROM reasons WHERE path=?", (path,))
        db.executemany("INSERT INTO type_counts VALUES(?,?,?,?)", ((path, t, s, n) for (t, s), n in counts.items()))
        db.executemany("INSERT INTO reasons VALUES(?,?,?)", ((path, code, n) for code, n in reasons.items()))
        db.executemany("INSERT INTO records VALUES(?,?,?,?,?,?,?,?,?,?)", ((path, r["ordinal"], r["type_id"], r["native_key"],
            r["status"], r["checker"], r["structure_verified"], r["header_bytes"], dump(r["values"]), dump(r["diagnostics"])) for r in report["records"]))
        db.execute("""UPDATE sources SET state='done',code=NULL,message=NULL,elapsed=?,declared=?,walked=?,consumed_bytes=?,
          structure_complete=?,information_complete=?,state_gap=?,unresolved_bindings=?,input_sha256=?,reader_revision=?,
          components=?,dependency_snapshot=? WHERE path=?""", (elapsed, report["declared"], report["walked"], report["consumed_bytes"],
          report["structure_complete"], report["information_complete"], report["state_gap"], report["unresolved_bindings"],
          report["input_sha256"], report["reader_revision"], dump(report["components"]), dump(dependencies), path))


def scan(args):
    output = Path(args.output).resolve()
    temporary = ROOT / ".local/tasks/parse-audit"
    data = Path(args.data_root).resolve() if args.data_root else output / "data"
    temporary.mkdir(parents=True, exist_ok=True)
    binary = Path(args.binary).resolve()
    if not binary.is_file():
        raise ValueError(f"程序不存在：{binary}")
    signature = dump({"schema": VERSION, "binary": canonical(binary), "stat": stamp(binary), "driver_stat": stamp(__file__), "driver_revision": DRIVER_REVISION})
    options = dump({"structure_only": args.structure_only, "types": sorted(set(args.type)), "asset_limit": args.asset_limit, "memory_mib": args.memory_mib, "data_root": canonical(data)})
    base = [str(binary), "parse-audit", "--data-root", str(data)] + (["--source", canonical(args.source)] if args.source else ["--resource", args.resource])
    inventory = invoke(base + ["--list"], temporary, args.timeout, args.memory_mib)
    if inventory.get("schema") != "qcodex.parse-audit.inventory/1":
        raise ValueError("程序未返回解析审计清单；请先构建包含 parse-audit 的 QCoDex")
    candidates = {canonical(r["path"]): r for r in inventory["sources"]}
    selected = {canonical(p) for p in args.file} if args.file else set(candidates)
    absent = selected - set(candidates)
    if absent:
        raise ValueError("所选文件不在当前安装来源范围内：" + ", ".join(sorted(absent)))
    with connect(output / "progress.sqlite", True) as db:
        old_input = db.execute("SELECT value FROM meta WHERE key='input'").fetchone()
        if old_input and old_input[0] != canonical(inventory["input"]):
            raise ValueError("此数据库绑定了其他输入；请为新安装使用独立输出目录")
        with db:
            db.executemany("INSERT OR REPLACE INTO meta VALUES(?,?)", [("input", canonical(inventory["input"])), ("signature", signature), ("options", options), ("inventory_at", now()), ("inventory_scope", inventory["scope"])])
            db.executemany("INSERT OR REPLACE INTO types VALUES(?,?,?)", ((t["type_id"], t.get("native_name"), t["display_name"]) for t in inventory["types"]))
            db.execute("UPDATE sources SET present=0")
            for path, row in candidates.items():
                old = db.execute("SELECT observation,dependency_snapshot,state FROM sources WHERE path=?", (path,)).fetchone()
                stale = old and old["state"] == "done" and (old["observation"] != row["observation_key"] or not unchanged(old["dependency_snapshot"]))
                db.execute("""INSERT INTO sources(path,display_name,observation,present) VALUES(?,?,?,1)
                  ON CONFLICT(path) DO UPDATE SET display_name=excluded.display_name,observation=excluded.observation,present=1""", (path, row["display_name"], row["observation_key"]))
                if stale:
                    db.execute("UPDATE sources SET state='stale' WHERE path=?", (path,))
                    if old["observation"] != row["observation_key"]:
                        db.execute("UPDATE sources SET declared=NULL,walked=NULL WHERE path=?", (path,))
            run = db.execute("INSERT INTO runs(started,state,signature,options,inventory_scope) VALUES(?,'running',?,?,?)", (now(), signature, options, inventory["scope"])).lastrowid
        skipped = attempted = 0
        try:
            for path in sorted(selected):
                old = db.execute("SELECT * FROM current_sources WHERE path=?", (path,)).fetchone()
                if args.resume and old["current_state"] == "done" and old["observation"] and unchanged(old["dependency_snapshot"]):
                    skipped += 1
                    continue
                attempted += 1
                before = snapshot([path, str(Path(path).with_suffix(".fp")), str(Path(path).parent)])
                with db:
                    db.execute("UPDATE sources SET state='running',run_id=?,signature=?,options=?,code=NULL,message=NULL WHERE path=?", (run, signature, options, path))
                command = base + ["--file", path]
                if args.structure_only:
                    command.append("--structure-only")
                if args.asset_limit:
                    command += ["--asset-limit", str(args.asset_limit)]
                for type_id in args.type:
                    command += ["--type", type_id]
                started = time.monotonic()
                try:
                    report = invoke(command, temporary, args.timeout, args.memory_mib)
                    validate_report(report, path)
                    if not unchanged(dump(before)) or (report.get("observation_key") and report["observation_key"] != old["observation"]):
                        raise ReadFailure("source_changed", "清点后输入已变化，请重新扫描")
                    components = [c["path"] for c in report["components"]]
                    dependencies = snapshot(list(before) + components + [str(Path(p).parent) for p in components] + [m["path"] for m in report.get("membership", [])])
                    publish(db, path, report, time.monotonic() - started, dependencies)
                    print(f"[{attempted}/{len(selected) - skipped}] {Path(path).name}: 结构 {report['walked']}/{report['declared']}; {dump(report['counts'])}", flush=True)
                except ReadFailure as error:
                    with db:
                        db.execute("DELETE FROM records WHERE path=?", (path,))
                        db.execute("DELETE FROM type_counts WHERE path=?", (path,))
                        db.execute("DELETE FROM reasons WHERE path=?", (path,))
                        db.execute("UPDATE sources SET state='error',code=?,message=?,elapsed=?,declared=NULL,walked=NULL,structure_complete=0,information_complete=0,input_sha256=NULL,reader_revision=NULL,components=NULL,dependency_snapshot=NULL,consumed_bytes=NULL,unresolved_bindings=NULL,state_gap=NULL WHERE path=?", (error.code, str(error), time.monotonic() - started, path))
                    print(f"{Path(path).name}: {error.code}: {error}", file=sys.stderr, flush=True)
            with db:
                db.execute("UPDATE runs SET state='done',finished=? WHERE id=?", (now(), run))
        except BaseException:
            with db:
                db.execute("UPDATE sources SET state='interrupted',code='interrupted',message='读取中断；未发布部分结果' WHERE run_id=? AND state='running'", (run,))
                db.execute("UPDATE runs SET state='interrupted',finished=? WHERE id=?", (now(), run))
            raise
        print(f"本轮读取 {attempted} 个文件，复用 {skipped} 个文件。数据库：{output / 'progress.sqlite'}")
    report_summary(output / "progress.sqlite", False)


def summary(path):
    with connect(path) as db, query_budget(db):
        meta = dict(db.execute("SELECT key,value FROM meta"))
        files = dict(db.execute("SELECT current_state,COUNT(*) FROM current_sources GROUP BY current_state"))
        counts = dict(db.execute("SELECT status,SUM(assets) FROM current_type_counts GROUP BY status"))
        known = db.execute("SELECT COALESCE(SUM(declared),0),COUNT(*) FILTER(WHERE declared IS NULL),COALESCE(SUM(structure_complete AND current_state='done'),0),COALESCE(SUM(information_complete AND current_state='done'),0) FROM current_sources").fetchone()
        unchecked = db.execute("SELECT COALESCE(SUM(declared),0) FROM current_sources WHERE current_state!='done'").fetchone()[0]
        counts["uninspected"] = counts.get("uninspected", 0) + unchecked
        types = [dict(r) for r in db.execute("""SELECT t.type_id,t.native_name,t.display_name,r.status,COALESCE(SUM(r.assets),0) AS assets,
          COUNT(DISTINCT r.path) AS files FROM types t LEFT JOIN current_type_counts r USING(type_id)
          GROUP BY t.type_id,r.status ORDER BY t.type_id,r.status""")]
        unknown_types = [dict(r) for r in db.execute("SELECT type_id,status,SUM(assets) assets,COUNT(DISTINCT path) files FROM current_type_counts WHERE type_id NOT IN (SELECT type_id FROM types) GROUP BY type_id,status")]
        failures = [dict(r) for r in db.execute("SELECT code,COUNT(*) files,MIN(path) example FROM current_sources WHERE current_state='error' GROUP BY code ORDER BY files DESC,code LIMIT 20")]
        reasons = [dict(r) for r in db.execute("""SELECT r.code,SUM(r.assets) assets,COUNT(*) files,MIN(r.path) example
          FROM reasons r JOIN current_sources s USING(path) WHERE s.current_state='done' GROUP BY r.code ORDER BY assets DESC,r.code LIMIT 20""")]
        return {"schema": "qcodex.parse-audit.summary/1", "input": meta.get("input"), "inventory_at": meta.get("inventory_at"),
                "options": json.loads(meta["options"]), "inventory_scope": meta.get("inventory_scope"), "files": files,
                "known_asset_slots": known[0], "files_with_unknown_asset_count": known[1], "structure_complete_files": known[2],
                "information_complete_files": known[3], "assets": counts, "types": types + unknown_types,
                "file_failures": failures, "asset_reasons": reasons,
                "scope_note": "complete 仅指对应 checker 的基础信息范围；不含 HLSL/GPU。仅结构、原始载荷与未检查不计为完整信息。未读取文件的资产总数未知，不按零计。"}


def report_summary(path, as_json):
    result = summary(path)
    if as_json:
        print(json.dumps(result, ensure_ascii=False, indent=2))
        return
    print(f"输入：{result['input']}\n清单时间：{result['inventory_at']}")
    print("文件状态：" + dump(result["files"]))
    print(f"结构完整文件 {result['structure_complete_files']}；信息完整文件 {result['information_complete_files']}；已知资产槽 {result['known_asset_slots']}；资产总数未知的文件 {result['files_with_unknown_asset_count']}")
    print("资产状态：" + "；".join(f"{LABELS.get(k,k)} {v}" for k, v in result["assets"].items()))
    print("类型\t信息完成\t仅结构\t原始载荷\t部分/缺失/失败\t未检查")
    grouped = {}
    for row in result["types"]:
        group = grouped.setdefault(row["type_id"], {"name": row.get("native_name") or row["type_id"], "counts": {}})
        if row["status"]:
            group["counts"][row["status"]] = row["assets"]
    for group in grouped.values():
        c = group["counts"]
        if not c:
            continue
        failed = sum(c.get(k, 0) for k in ("partial", "failed", "input_missing", "unsupported"))
        print(f"{group['name']}\t{c.get('complete',0)}\t{c.get('structure_only',0)}\t{c.get('raw_only',0)}\t{failed}\t{c.get('uninspected',0)}")
    print(f"已声明类型 {len(grouped)}，有本轮明细 {sum(bool(g['counts']) for g in grouped.values())}；无明细不代表该类型不存在。")
    for row in result["file_failures"]:
        print(f"文件失败 {row['code']}: {row['files']}；{row['example']}")
    for row in result["asset_reasons"]:
        print(f"资产诊断 {row['code']}: {row['assets']}；影响 {row['files']} 文件；{row['example']}")
    print(result["scope_note"])


def show_failures(args):
    with connect(Path(args.database).resolve()) as db, query_budget(db):
        condition, values = ["status!='complete'"], []
        for flag, field in ((args.type, "type_id"), (args.status, "status"), (canonical(args.file) if args.file else None, "path")):
            if flag:
                condition.append(field + "=?")
                values.append(flag)
        rows = db.execute("SELECT * FROM current_records WHERE " + " AND ".join(condition) + " ORDER BY path,ordinal LIMIT ?", values + [args.limit])
        for row in rows:
            value = dict(row)
            value["values"] = json.loads(value.pop("values_json"))
            value["diagnostics"] = json.loads(value.pop("diagnostics_json"))
            print(dump(value))


def show_files(args):
    with connect(Path(args.database).resolve()) as db, query_budget(db):
        condition = "current_state=?" if args.state else "(current_state!='done' OR information_complete=0)"
        values = [args.state] if args.state else []
        for row in db.execute("SELECT path,current_state,code,message,declared,walked,structure_complete,information_complete,elapsed,input_sha256 FROM current_sources WHERE " + condition + " ORDER BY path LIMIT ?", values + [args.limit]):
            print(dump(dict(row)))


def compare(args):
    before, after = summary(Path(args.before).resolve()), summary(Path(args.after).resolve())
    types = {}
    for sign, report in ((-1, before), (1, after)):
        for row in report["types"]:
            if row["status"]:
                key = (row["type_id"], row["status"])
                types[key] = types.get(key, 0) + sign * row["assets"]
    print(json.dumps({"schema": "qcodex.parse-audit.comparison/1", "same_input_root": before["input"] == after["input"],
        "same_options": before["options"] == after["options"], "before_inventory_at": before["inventory_at"], "after_inventory_at": after["inventory_at"],
        "files_before": before["files"], "files_after": after["files"],
        "asset_deltas": {key: after["assets"].get(key, 0) - before["assets"].get(key, 0) for key in set(before["assets"]) | set(after["assets"])},
        "type_deltas": [{"type_id": t, "status": s, "delta": n} for (t, s), n in sorted(types.items()) if n],
        "note": "数量差值不是支持证明；需核对扫描范围、输入更新和 checker 范围。"}, ensure_ascii=False, indent=2))


def main():
    parser = argparse.ArgumentParser(description="基础资产解析进度；不运行渲染或 HLSL 转换")
    commands = parser.add_subparsers(dest="command", required=True)
    p = commands.add_parser("scan", help="顺序读取、原子保存单文件结果")
    source = p.add_mutually_exclusive_group(required=True)
    source.add_argument("--source")
    source.add_argument("--resource")
    p.add_argument("--binary", default=str(ROOT / "out/build/windows-release/bin/QCoDex-Cmd.exe"))
    p.add_argument("--data-root")
    p.add_argument("--output", default=str(ROOT / "out/parse-audit"))
    p.add_argument("--file", action="append", default=[])
    p.add_argument("--type", action="append", default=[])
    p.add_argument("--structure-only", action="store_true")
    p.add_argument("--asset-limit", type=int)
    p.add_argument("--timeout", type=float, default=300)
    p.add_argument("--memory-mib", type=int, default=4096)
    p.add_argument("--resume", action="store_true")
    p = commands.add_parser("summary", help="只读文件/类型/状态与公共失败原因汇总")
    p.add_argument("--database", default=str(ROOT / "out/parse-audit/progress.sqlite"))
    p.add_argument("--json", action="store_true")
    p = commands.add_parser("failures", help="只读非完整资产的序号、来源、检查范围与诊断")
    p.add_argument("--database", default=str(ROOT / "out/parse-audit/progress.sqlite"))
    p.add_argument("--type")
    p.add_argument("--status", choices=sorted(LABELS))
    p.add_argument("--file")
    p.add_argument("--limit", type=int, default=20)
    p = commands.add_parser("files", help="只读文件级进度与错误，包括无法取得资产目录的文件")
    p.add_argument("--database", default=str(ROOT / "out/parse-audit/progress.sqlite"))
    p.add_argument("--state", choices=["uninspected", "running", "done", "error", "interrupted", "stale"])
    p.add_argument("--limit", type=int, default=20)
    p = commands.add_parser("compare", help="对比两份保留的基线数据库；不复制资产或自动归档")
    p.add_argument("--before", required=True)
    p.add_argument("--after", required=True)
    args = parser.parse_args()
    if args.command == "scan":
        if not 0 < args.timeout <= 86400 or (args.asset_limit is not None and args.asset_limit <= 0):
            parser.error("timeout 与 asset-limit 必须是有限正数，timeout 最大 86400 秒")
        if not 128 <= args.memory_mib <= 65536:
            parser.error("memory-mib 必须为 128..65536；预算不足会报告 resource_limit，不计成功")
        scan(args)
    elif args.command == "summary":
        report_summary(Path(args.database).resolve(), args.json)
    elif args.command == "compare":
        compare(args)
    else:
        if not 0 < args.limit <= 1000:
            parser.error("limit 必须为 1..1000")
        (show_files if args.command == "files" else show_failures)(args)


if __name__ == "__main__":
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
        sys.stderr.reconfigure(encoding="utf-8")
    try:
        main()
    except KeyboardInterrupt:
        print("扫描已中断；已完成文件保留，当前文件没有发布部分结果。", file=sys.stderr)
        sys.exit(130)
    except (ValueError, OSError, sqlite3.Error, ReadFailure) as error:
        print(str(error), file=sys.stderr)
        sys.exit(2)
