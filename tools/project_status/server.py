#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""cba_game 项目状态看板 —— 只读本地服务（仅标准库）。

- GET /              页面（web/index.html）
- GET /api/overview  实时扫描磁盘 / git / p4 汇总 JSON（不缓存、不落盘、不写入任何文件）
- 没有写接口；状态变化由人或 agent 直接编辑 specs/*.md 后点页面「刷新」。

用法：python tools/project_status/server.py [--port 8765] [--open]
"""

from __future__ import annotations

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import threading
import time
import webbrowser
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]  # tools/project_status -> repo root
WEB_INDEX = HERE / "web" / "index.html"
P4_CANDIDATES = [
    r"E:\Program Files\p4.EXE",
    r"C:\Program Files\Perforce\p4.exe",
]
CREATE_NO_WINDOW = getattr(subprocess, "CREATE_NO_WINDOW", 0)

CHECKBOX_RE = re.compile(r"^\s*[-*]\s+\[([ xX])\]\s+(.*)$")


def fmt_ts(ts: float) -> str:
    return datetime.fromtimestamp(ts).strftime("%Y-%m-%d %H:%M")


def run_cmd(args: list[str], timeout: float = 15.0) -> tuple[bool, str, str]:
    """运行外部命令；返回 (ok, stdout, error)。任何失败都不抛异常。"""
    try:
        p = subprocess.run(
            args,
            cwd=str(ROOT),
            capture_output=True,
            encoding="utf-8",
            errors="replace",
            timeout=timeout,
            creationflags=CREATE_NO_WINDOW,
        )
    except FileNotFoundError:
        return False, "", "命令不存在"
    except subprocess.TimeoutExpired:
        return False, "", f"超时（>{timeout:.0f}s）"
    except OSError as e:
        return False, "", str(e)
    if p.returncode != 0:
        return False, p.stdout, (p.stderr or "").strip() or f"exit {p.returncode}"
    return True, p.stdout, ""


def p4_exe() -> str | None:
    exe = shutil.which("p4")
    if exe:
        return exe
    for cand in P4_CANDIDATES:
        if Path(cand).is_file():
            return cand
    return None


# ─────────────────────────── markdown 解析 ───────────────────────────


def parse_frontmatter(text: str) -> dict:
    if not text.startswith("---"):
        return {}
    lines = text.splitlines()
    if lines[0].strip() != "---":
        return {}
    fm: dict = {}
    for line in lines[1:]:
        if line.strip() == "---":
            break
        if ":" in line:
            k, v = line.split(":", 1)
            fm[k.strip()] = v.strip().strip('"').strip("'")
    return fm


def first_heading(text: str) -> str:
    for line in text.splitlines():
        if line.startswith("# "):
            return line[2:].strip()
    return ""


TRUE_STR = {"true", "1", "yes", "on"}


def fm_bool(v) -> bool:
    return str(v).strip().lower() in TRUE_STR


def sections_with_checkboxes(text: str) -> list[dict]:
    """按 `## ` 小节聚合复选框（跳过 frontmatter）；无小节归属的归到 section=""。"""
    sections: list[dict] = []
    cur = None
    in_fm = text.startswith("---")
    for line in text.splitlines():
        if in_fm:
            if line.strip() == "---":
                in_fm = False
            continue
        if line.startswith("## "):
            cur = {"section": line[3:].strip(), "items": []}
            sections.append(cur)
            continue
        m = CHECKBOX_RE.match(line)
        if m:
            if cur is None:
                cur = {"section": "", "items": []}
                sections.append(cur)
            cur["items"].append({"done": m.group(1).lower() == "x", "text": m.group(2).strip()})
    out = []
    for sec in sections:
        if not sec["items"]:
            continue
        sec["total"] = len(sec["items"])
        sec["done"] = sum(1 for it in sec["items"] if it["done"])
        out.append(sec)
    return out


# ─────────────────────────── 各版块扫描 ───────────────────────────


def scan_specs() -> dict:
    specs = []
    by_status: dict[str, int] = {}
    spec_dir = ROOT / "specs"
    for p in sorted(spec_dir.glob("*.md")):
        try:
            text = p.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        fm = parse_frontmatter(text)
        sections = sections_with_checkboxes(text)
        total = sum(s["total"] for s in sections)
        done = sum(s["done"] for s in sections)
        status = fm.get("status") or "—"
        by_status[status] = by_status.get(status, 0) + 1
        mtime_ts = p.stat().st_mtime
        specs.append(
            {
                "id": p.stem,
                "file": f"specs/{p.name}",
                "title": fm.get("title") or first_heading(text) or p.stem,
                "status": status,
                "created": fm.get("created") or "",
                "active": fm_bool(fm.get("active", "")),
                "focus": fm_bool(fm.get("focus", "")),
                "mtime": fmt_ts(mtime_ts),
                "checkboxes_total": total,
                "checkboxes_done": done,
                "sections": sections,
                "_ts": mtime_ts,
            }
        )
    order = {"confirmed": 0, "draft": 1, "done": 2}
    specs.sort(
        key=lambda s: (
            0 if s["focus"] else 1,
            0 if s["active"] else 1,
            order.get(s["status"], 9),
            -s["_ts"],
            s["id"],
        )
    )
    for s in specs:
        s.pop("_ts", None)
    return {"items": specs, "by_status": by_status, "total": len(specs)}


def scan_systems() -> dict:
    path = ROOT / "specs" / "survival-systems.md"
    if not path.is_file():
        return {"exists": False, "file": "specs/survival-systems.md", "modules": [], "total": 0, "done": 0}
    text = path.read_text(encoding="utf-8", errors="replace")
    modules: list[dict] = []
    cur = None
    in_fm = text.startswith("---")
    for line in text.splitlines():
        if in_fm:
            if line.strip() == "---":
                in_fm = False
            continue
        if line.startswith("## "):
            title = line[3:].strip()
            m = re.match(r"^(\S+)\s+(.*)$", title)
            mid, mtitle = (m.group(1), m.group(2)) if m else ("", title)
            cur = {"id": mid, "title": mtitle, "items": []}
            modules.append(cur)
        elif cur is not None:
            m = CHECKBOX_RE.match(line)
            if m:
                cur["items"].append({"done": m.group(1).lower() == "x", "text": m.group(2).strip()})
    for mod in modules:
        mod["total"] = len(mod["items"])
        mod["done"] = sum(1 for it in mod["items"] if it["done"])
    modules = [m for m in modules if m["total"] > 0]  # 跳过只有说明、无勾选项的小节（如「横切」）
    total = sum(m["total"] for m in modules)
    done = sum(m["done"] for m in modules)
    return {
        "exists": True,
        "file": "specs/survival-systems.md",
        "mtime": fmt_ts(path.stat().st_mtime),
        "modules": modules,
        "total": total,
        "done": done,
    }


def scan_plugins() -> dict:
    uproject = ROOT / "cba_game.uproject"
    enabled: dict[str, bool] = {}
    try:
        data = json.loads(uproject.read_text(encoding="utf-8"))
        for entry in data.get("Plugins", []):
            enabled[entry.get("Name", "")] = bool(entry.get("Enabled", False))
    except Exception:
        pass

    items = []
    patterns = ["Plugins/*/*.uplugin", "Plugins/GameFeatures/*/*.uplugin"]
    seen = set()
    for pat in patterns:
        for up in ROOT.glob(pat):
            if up in seen:
                continue
            seen.add(up)
            rel = up.relative_to(ROOT).as_posix()
            folder = up.parent
            try:
                j = json.loads(up.read_text(encoding="utf-8", errors="replace"))
            except Exception:
                j = {}
            modules = j.get("Modules") or []
            if rel.startswith("Plugins/GameFeatures/"):
                kind_label = "GameFeature"
            elif modules:
                kind_label = "框架插件"
            else:
                kind_label = "内容插件"
            # 启用状态：uproject 显式列出 > EnabledByDefault > 未列出（多为 Build.cs 依赖带入）
            if up.stem in enabled:
                state = "on" if enabled[up.stem] else "off"
            elif bool(j.get("EnabledByDefault", False)):
                state = "default"
            else:
                state = "implicit"
            items.append(
                {
                    "name": up.stem,
                    "rel": rel,
                    "kind": kind_label,
                    "state": state,
                    "enabled": state in ("on", "default"),
                    "explicit_loaded": bool(j.get("ExplicitlyLoaded", False)),
                    "modules": len(modules),
                    "has_source": (folder / "Source").is_dir(),
                    "has_content": (folder / "Content").is_dir(),
                    "has_docs": any((folder / "Docs").glob("*.md")) if (folder / "Docs").is_dir() else False,
                }
            )
    order = {"GameFeature": 0, "框架插件": 1, "内容插件": 2}
    items.sort(key=lambda x: (order.get(x["kind"], 9), x["name"].lower()))

    source_modules = []
    src = ROOT / "Source"
    if src.is_dir():
        for d in sorted(src.iterdir()):
            if d.is_dir() and (d / f"{d.name}.Build.cs").is_file():
                source_modules.append(d.name)

    script_files = []
    script_dir = ROOT / "Script"
    if script_dir.is_dir():
        for f in sorted(script_dir.rglob("*.as")):
            script_files.append(f.relative_to(ROOT).as_posix())

    return {
        "items": items,
        "total": len(items),
        "enabled": sum(1 for i in items if i["enabled"]),
        "gamefeature": sum(1 for i in items if i["kind"] == "GameFeature"),
        "source_modules": source_modules,
        "script_files": script_files,
    }


def scan_git() -> dict:
    ok_branch, branch, _ = run_cmd(["git", "rev-parse", "--abbrev-ref", "HEAD"], 8)
    if not ok_branch:
        return {"available": False, "error": "git 不可用或此目录不是 git 仓库"}
    ok_log, out, err = run_cmd(
        ["git", "log", "-n", "10", "--date=format:%m-%d %H:%M", "--pretty=format:%h%x1f%ad%x1f%s"], 10
    )
    commits = []
    if ok_log:
        for line in out.splitlines():
            parts = line.split("\x1f")
            if len(parts) == 3:
                commits.append({"hash": parts[0], "date": parts[1], "subject": parts[2]})
    ok_st, st, _ = run_cmd(["git", "status", "--porcelain"], 10)
    dirty_modified = dirty_untracked = 0
    if ok_st:
        for line in st.splitlines():
            if not line.strip():
                continue
            if line.startswith("??"):
                dirty_untracked += 1
            else:
                dirty_modified += 1
    return {
        "available": True,
        "branch": branch.strip(),
        "commits": commits,
        "dirty_modified": dirty_modified,
        "dirty_untracked": dirty_untracked,
    }


def scan_p4() -> dict:
    exe = p4_exe()
    if not exe:
        return {"available": False, "error": "未找到 p4 可执行文件"}
    ok, out, err = run_cmd([exe, "changes", "-m", "5", "-l"], 15)
    if not ok:
        return {"available": False, "error": err or "p4 changes 失败"}
    changes = []
    cur = None
    for line in out.splitlines():
        m = re.match(r"^Change (\d+) on ([\d/]+) by (\S+)", line)
        if m:
            cur = {"change": int(m.group(1)), "date": m.group(2), "user": m.group(3).split("@")[0], "desc": ""}
            changes.append(cur)
        elif cur is not None and line.strip() and not cur["desc"] and line.startswith("\t"):
            cur["desc"] = line.strip()
    ok_open, open_out, _ = run_cmd([exe, "opened"], 15)
    opened_total = 0
    opened_by_change: dict[str, int] = {}
    if ok_open:
        for line in open_out.splitlines():
            if not line.strip():
                continue
            opened_total += 1
            m = re.search(r"change (\d+)", line)
            key = f"CL {m.group(1)}" if m else "default"
            opened_by_change[key] = opened_by_change.get(key, 0) + 1
    return {"available": True, "changes": changes, "opened": opened_total, "opened_by_change": opened_by_change}


def scan_memory() -> dict:
    d = ROOT / ".workbuddy" / "memory"
    items = []
    if d.is_dir():
        for p in sorted(d.glob("*.md")):
            if p.name == "MEMORY.md":
                continue
            items.append(
                {
                    "name": p.name,
                    "date": p.stem,
                    "mtime": fmt_ts(p.stat().st_mtime),
                    "size": p.stat().st_size,
                }
            )
    items.sort(key=lambda x: x["date"], reverse=True)
    return {"total": len(items), "latest": items[:6]}


def scan_build() -> dict:
    dlls = []
    bindir = ROOT / "Binaries" / "Win64"
    if bindir.is_dir():
        for p in bindir.glob("UnrealEditor-*.dll"):
            st = p.stat()
            dlls.append({"name": p.name, "mtime": fmt_ts(st.st_mtime), "size_kb": st.st_size // 1024})
    dlls.sort(key=lambda x: x["mtime"], reverse=True)
    fp = ROOT / "Saved" / "harness_last_build.json"
    return {
        "dlls": dlls[:4],
        "harness_last_build": {"exists": fp.is_file(), "mtime": fmt_ts(fp.stat().st_mtime) if fp.is_file() else ""},
    }


def build_overview() -> dict:
    def safe(fn, fallback):
        try:
            return fn()
        except Exception as e:  # 单块失败不影响整页
            return {**fallback, "error": f"{type(e).__name__}: {e}"}

    specs = safe(scan_specs, {"items": [], "by_status": {}, "total": 0})
    systems = safe(scan_systems, {"exists": False, "modules": [], "total": 0, "done": 0})
    plugins = safe(scan_plugins, {"items": [], "total": 0, "enabled": 0, "gamefeature": 0, "source_modules": [], "script_files": []})
    git = safe(scan_git, {"available": False, "error": "异常"})
    p4 = safe(scan_p4, {"available": False, "error": "异常"})
    memory = safe(scan_memory, {"total": 0, "latest": []})
    build = safe(scan_build, {"dlls": [], "harness_last_build": {"exists": False, "mtime": ""}})

    spec_items = specs.get("items", [])
    in_progress_specs = [
        s["id"] for s in spec_items if s["status"] != "done" and (s["focus"] or s["active"] or s["checkboxes_done"] > 0)
    ]
    focus_specs = [s["id"] for s in spec_items if s["focus"] and s["status"] != "done"]
    active_specs = [s["id"] for s in spec_items if s["active"] and s["status"] != "done"]

    return {
        "project": "cba_game",
        "generated_at": datetime.now().strftime("%Y-%m-%d %H:%M:%S"),
        "readonly": True,
        "summary": {
            "specs_total": specs.get("total", 0),
            "specs_by_status": specs.get("by_status", {}),
            "specs_in_progress": in_progress_specs,
            "specs_focus": focus_specs,
            "specs_active": active_specs,
            "systems_done": systems.get("done", 0),
            "systems_total": systems.get("total", 0),
            "plugins_total": plugins.get("total", 0),
            "gamefeature_total": plugins.get("gamefeature", 0),
            "git_dirty": git.get("dirty_modified", 0) + git.get("dirty_untracked", 0) if git.get("available") else None,
            "p4_opened": p4.get("opened") if p4.get("available") else None,
        },
        "specs": specs,
        "systems": systems,
        "plugins": plugins,
        "activity": {"git": git, "p4": p4, "memory": memory},
        "build": build,
    }


# ─────────────────────────── HTTP ───────────────────────────


class StatusServer(ThreadingHTTPServer):
    # Windows 下 allow_reuse_address=True 会让第二个实例也能绑同一端口（请求被随机分走，易跑到旧代码）。
    # 关掉它：端口被占时明确报错退出。
    allow_reuse_address = False
    daemon_threads = True


class Handler(BaseHTTPRequestHandler):
    server_version = "CBAProjectStatus/1.0"

    def _send(self, code: int, body: bytes, ctype: str) -> None:
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self) -> None:  # noqa: N802
        path = urlparse(self.path).path
        if path in ("/", "/index.html"):
            if not WEB_INDEX.is_file():
                self._send(404, "web/index.html 不存在".encode("utf-8"), "text/plain; charset=utf-8")
                return
            self._send(200, WEB_INDEX.read_bytes(), "text/html; charset=utf-8")
        elif path == "/api/overview":
            data = build_overview()
            self._send(200, json.dumps(data, ensure_ascii=False).encode("utf-8"), "application/json; charset=utf-8")
        else:
            self._send(404, b'{"error":"not found"}', "application/json; charset=utf-8")

    def log_message(self, fmt: str, *args) -> None:  # 精简日志
        sys.stderr.write("[status] %s %s\n" % (time.strftime("%H:%M:%S"), fmt % args))


def main() -> None:
    ap = argparse.ArgumentParser(description="cba_game project status dashboard (read-only)")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--open", action="store_true", help="启动后自动打开浏览器")
    args = ap.parse_args()

    try:
        httpd = StatusServer((args.host, args.port), Handler)
    except OSError as e:
        print(f"无法监听 {args.host}:{args.port}: {e}（端口可能被旧实例占用，先结束旧进程）", file=sys.stderr, flush=True)
        sys.exit(1)
    url = f"http://{args.host}:{args.port}/"
    print(f"cba_game 项目状态看板（只读）: {url}  [pid {os.getpid()}]", flush=True)
    print("Ctrl+C 退出", flush=True)
    if args.open:
        threading.Timer(0.6, lambda: webbrowser.open(url)).start()
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\nbye")
    finally:
        httpd.server_close()


if __name__ == "__main__":
    main()
