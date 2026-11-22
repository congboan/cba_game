"""Drive `import_anim.py` one file per Slate tick.

Why a tick driver: one animation costs ~2 s (FbxFactory still translates the whole FBX).
Looping 600 of them inside a single `execute_python` call blows the channel's 120 s budget and
freezes the editor for the whole stretch. One file per tick keeps the editor responsive between
imports and lets the caller poll progress from disk.

State lives in `sys.modules['_dmc_import_driver']` so it survives across execute_python calls.

Usage (same script, three modes):
  - not running          -> starts the run
  - running              -> returns status
  - running + STOP=True  -> stops after the current file
"""

import json
import os
import sys
import time
import types

import unreal

def _project_saved_dir():
    """UE 返回的是相对引擎 Binaries 的路径，必须转成绝对路径。"""
    try:
        raw = unreal.Paths.project_saved_dir()
        return unreal.Paths.convert_relative_path_to_full(raw).rstrip('/\\')
    except Exception:
        return os.getcwd()


SKILL_DIR = os.path.dirname(os.path.abspath(__file__)) if '__file__' in globals() else \
    os.path.join(_project_saved_dir(), '..', '.workbuddy', 'skills', 'dmc-retarget', 'scripts')
IMPORT_SCRIPT = os.path.join(SKILL_DIR, 'import_anim.py')

STATE_DIR = _project_saved_dir()
STATUS_FILE = os.path.join(STATE_DIR, 'import_driver_status.json')
LOG_FILE = os.path.join(STATE_DIR, 'import_driver_log.jsonl')
STOP = False

mod = sys.modules.get('_dmc_import_driver')
if mod is None:
    mod = types.ModuleType('_dmc_import_driver')
    sys.modules['_dmc_import_driver'] = mod
    mod.running = False


def write_status():
    os.makedirs(STATE_DIR, exist_ok=True)
    payload = {
        'running': bool(getattr(mod, 'running', False)),
        'busy': bool(getattr(mod, 'busy', False)),
        'total': getattr(mod, 'total', 0),
        'done': getattr(mod, 'done', 0),
        'ok': getattr(mod, 'ok', 0),
        'failed': getattr(mod, 'failed', 0),
        'remaining': len(getattr(mod, 'pending', [])),
        'current': getattr(mod, 'current', None),
        'started_at': getattr(mod, 'started_at', None),
        'last_error': getattr(mod, 'last_error', None),
    }
    with open(STATUS_FILE, 'w', encoding='utf-8') as handle:
        json.dump(payload, handle, ensure_ascii=False, indent=1)


def append_log(row):
    with open(LOG_FILE, 'a', encoding='utf-8') as handle:
        handle.write(json.dumps(row, ensure_ascii=False) + '\n')


def finish():
    mod.running = False
    try:
        unreal.unregister_slate_post_tick_callback(mod.handle)
    except Exception:
        pass
    write_status()


def tick(delta):
    if getattr(mod, 'stop_requested', False):
        finish()
        return
    if getattr(mod, 'busy', False) or not getattr(mod, 'running', False):
        return
    if not mod.pending:
        finish()
        return
    mod.busy = True
    fbx = mod.pending.pop(0)
    mod.current = os.path.basename(fbx)
    try:
        row = mod.import_one(fbx, mod.skeleton, mod.manager)
    except Exception as exc:
        row = {'fbx': os.path.basename(fbx), 'status': 'EXC', 'error': str(exc)[:300]}
    finally:
        mod.busy = False

    mod.done += 1
    if row.get('status') == 'OK':
        mod.ok += 1
        if hasattr(mod, 'mark_done'):
            mod.mark_done(row['fbx'])
    elif str(row.get('status', '')).startswith('SKIP'):
        # 源动画本身没有可导入内容（0~3 帧），重试也不会有资产 —— 记进度，别再试。
        mod.skipped = getattr(mod, 'skipped', 0) + 1
        if hasattr(mod, 'mark_done'):
            mod.mark_done(row['fbx'])
        append_log(row)
    else:
        mod.failed += 1
        mod.last_error = row
        append_log(row)
    write_status()


if getattr(mod, 'running', False):
    if STOP:
        mod.stop_requested = True
        write_status()
    status = {'already_running': True,
              'done': mod.done, 'ok': mod.ok, 'failed': mod.failed,
              'remaining': len(mod.pending), 'current': mod.current}
else:
    src = open(IMPORT_SCRIPT, encoding='utf-8').read()
    src = src.replace('RUN_NOW = True', 'RUN_NOW = False')
    ns = {'__name__': 'dmc_import_anim'}
    exec(compile(src, IMPORT_SCRIPT, 'exec'), ns)

    files = ns['scan']()
    done = ns['load_progress']()
    pending = [f for f in files if os.path.basename(f) not in done]

    mod.import_one = ns['import_one']
    mod.mark_done = ns['mark_done']
    mod.manager = unreal.AssetToolsHelpers.get_asset_tools()
    mod.skeleton = unreal.load_asset(ns['SKEL_PATH'])
    mod.pending = pending
    mod.total = len(pending)
    mod.done = 0
    mod.ok = 0
    mod.failed = 0
    mod.current = None
    mod.last_error = None
    mod.busy = False
    mod.stop_requested = False
    mod.started_at = time.strftime('%Y-%m-%d %H:%M:%S')

    open(LOG_FILE, 'w', encoding='utf-8').close()
    if not pending:
        mod.running = False
        write_status()
        status = {'already_running': False, 'pending': 0}
    else:
        mod.running = True
        mod.handle = unreal.register_slate_post_tick_callback(tick)
        write_status()
        status = {'started': True, 'pending': len(pending)}

status
