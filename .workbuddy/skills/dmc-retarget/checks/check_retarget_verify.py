#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""提交门禁：最近一次重定向导出必须已通过验证，且验证晚于 FBX 的改动。

为什么需要它：重定向的产物是 FBX，验证跑在 Blender 进程里、证据在进程内，
`pre_write` 观测不到。所以只能做事后校验——读验证报告，挂 `pre_commit`。

边界：
  * 报告不存在 → 未命中（本仓库从未跑过重定向，不误伤无关提交）
  * 报告 status != pass → 命中
  * 报告比它描述的 FBX 旧 → 命中（导出了却没重验）
  * FBX 路径不可达（别的机器/已清理）→ 只按 status 判，不判新鲜度
  * 载荷损坏 → exit 2，不冒判"通过"

协议：stdin JSON；0 = 未命中，1 = 命中（拒绝），其他 = 故障。
模块级只用标准库：第三方 import 抛错会 exit != 0，被当成"命中"锁死整个会话。
"""
from __future__ import annotations

import io
import json
import os
import sys
import traceback

REPORT_NAME = "dmc_retarget_verify.json"


def _read_payload() -> dict:
    try:
        sys.stdin = io.TextIOWrapper(
            sys.stdin.buffer, encoding="utf-8", errors="replace")
    except Exception:
        pass
    try:
        raw = sys.stdin.read()
    except Exception:
        return {}
    try:
        value = json.loads(raw)
    except ValueError:
        return {}
    return value if isinstance(value, dict) else {}


def _find_report(repo_root: str):
    candidates = []
    build_dir = os.environ.get("DMC5_BUILD_DIR")
    if build_dir:
        candidates.append(os.path.join(build_dir, "Saved", REPORT_NAME))
    if repo_root:
        candidates.append(os.path.join(repo_root, "Saved", REPORT_NAME))
    for path in candidates:
        if os.path.isfile(path):
            return path
    return None


def _stale_reason(report: dict):
    """None when the report still describes the FBX on disk, else why not."""
    fbx = report.get("fbx")
    if not isinstance(fbx, str) or not fbx:
        return None
    if not os.path.isfile(fbx):
        return None  # export lives elsewhere; status alone still applies
    recorded_size = report.get("fbx_size")
    recorded_mtime = report.get("fbx_mtime")
    try:
        actual_size = os.path.getsize(fbx)
        actual_mtime = os.path.getmtime(fbx)
    except OSError:
        return None
    if isinstance(recorded_size, int) and recorded_size not in (0, actual_size):
        return "FBX 大小与验证记录不一致（导出后未重新验证）"
    if isinstance(recorded_mtime, (int, float)) and recorded_mtime:
        if actual_mtime > float(recorded_mtime) + 0.5:
            return "FBX 比验证记录更新（导出后未重新验证）"
    return None


def _evaluate(repo_root: str) -> int:
    report_path = _find_report(repo_root)
    if report_path is None:
        print("无重定向验证报告，本门禁不适用")
        return 0

    try:
        with open(report_path, "r", encoding="utf-8") as handle:
            report = json.load(handle)
    except (OSError, ValueError) as error:
        print("验证报告无法读取：%s" % error)
        print("报告：%s" % report_path)
        return 1

    if not isinstance(report, dict):
        print("验证报告根节点不是对象：%s" % report_path)
        return 1

    status = report.get("status")
    if status != "pass":
        print("重定向产物未通过验证：status=%r" % (status,))
        for item in (report.get("failures") or [])[:8]:
            print("  - %s" % item)
        print("报告：%s" % report_path)
        return 1

    stale = _stale_reason(report)
    if stale:
        print(stale)
        print("重新运行 scripts/verify_rig_anim.py 再提交")
        print("报告：%s" % report_path)
        return 1

    print("重定向验证通过：%s" % report_path)
    return 0


def main() -> int:
    try:
        ctx = _read_payload()
        if not ctx:
            return 2
        if str(ctx.get("event") or "") != "pre_commit":
            return 0
        return _evaluate(str(ctx.get("repo_root") or "").strip())
    except Exception:  # noqa: BLE001 - 协议要求非 0/1 表示故障
        traceback.print_exc()
        return 2


if __name__ == "__main__":
    raise SystemExit(main())
