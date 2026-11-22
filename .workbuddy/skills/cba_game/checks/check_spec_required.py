#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Reject code writes when no active spec is selected.

Purpose:
    Enforce the "start from a spec" workflow gate. When an AI attempts to write
    to code paths while harness_state.json has an empty active_spec, the write
    is denied.

Constraint data fields:
    path_patterns: glob list for code paths (preferred; 与机制前置过滤共用同一份声明)
    code_paths:    旧字段名，仅在 path_patterns 缺失时作为兼容回退
    默认范围: ["Source/**", "Plugins/**"]

Protocol:
    stdin JSON (path, data, ...); exit 0 = not hit, exit 1 = hit, other = gate failure.
"""
from __future__ import annotations

import json
import os
import sys

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.normpath(os.path.join(SCRIPT_DIR, "..", "..", "..", ".."))
STATE_FILE = os.path.join(REPO_ROOT, "harness", "state", "harness_state.json")

if SCRIPT_DIR not in sys.path:
    sys.path.insert(0, SCRIPT_DIR)

import _pathscope  # noqa: E402

_DEFAULT_CODE_PATHS = ("Source/**", "Plugins/**")


def _read_active_spec() -> str:
    try:
        with open(STATE_FILE, "r", encoding="utf-8") as handle:
            state = json.load(handle)
    except (OSError, ValueError) as error:
        raise RuntimeError("state file missing or corrupted") from error
    if not isinstance(state, dict):
        raise RuntimeError("state root must be object")
    value = state.get("active_spec")
    if not isinstance(value, str):
        raise RuntimeError("active_spec must be string")
    return value


def main() -> int:
    try:
        payload = json.loads(sys.stdin.read() or "{}")
    except (TypeError, ValueError) as error:
        print("gate input not valid JSON: " + str(error), file=sys.stderr)
        return 2
    if not isinstance(payload, dict):
        print("gate input root must be object", file=sys.stderr)
        return 2

    path = payload.get("path")
    if not isinstance(path, str) or not path:
        return 0

    constraint_data = payload.get("data")
    if not isinstance(constraint_data, dict):
        constraint_data = {}
    raw_paths = (constraint_data.get("path_patterns")
                 or constraint_data.get("code_paths")
                 or _DEFAULT_CODE_PATHS)

    if not _pathscope.matches(path, raw_paths):
        return 0

    try:
        active_spec = _read_active_spec()
    except RuntimeError as error:
        print("gate state failure: " + str(error), file=sys.stderr)
        return 2

    if not active_spec.strip():
        print("code write blocked: no active spec selected")
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
