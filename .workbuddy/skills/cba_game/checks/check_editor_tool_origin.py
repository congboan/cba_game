#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Reject UE editor operations that bypass the Unreal-side MCP provider.

Purpose:
    Editor operations must be carried out by the ue-editor / ue-editor-2 MCP
    providers. Two other entries reach the same live editor process while
    staying outside that tool surface:

    * ``mcp__rider__ue_*`` — Rider's editor tools, including
      ``ue_execute_python``, which runs arbitrary Python inside the editor.
    * ``run_editor_job.py`` — the shell-side job driver that the editor ticker
      polls through ``Saved/dmc_job.json``.

    Both can mutate assets without the asset toolset ever entering the
    picture. Measured incident (2026-11-22): 566 animation assets were deleted
    through ``ue_execute_python`` instead of ``AssetToolset.Delete``, and the
    ``pre_write`` capability constraint never fired because the payload carried
    no path — the path was inside the Python source string.

Constraint data fields:
    blocked_tool_prefixes:   non-empty string list; omitted uses
                             ``("mcp__rider__ue_",)``.
    blocked_command_markers: non-empty string list; omitted uses
                             ``("run_editor_job.py",)``.

Protocol:
    stdin JSON (source_tool, command, data, ...); exit 0 = not hit,
    exit 1 = hit, other = gate failure.
"""
from __future__ import annotations

import json
import sys

_DEFAULT_TOOL_PREFIXES = ("mcp__rider__ue_",)
_DEFAULT_COMMAND_MARKERS = ("run_editor_job.py",)


def _string_list(value, fallback):
    if (isinstance(value, list) and value
            and all(isinstance(item, str) and item for item in value)):
        return tuple(value)
    return fallback


def main() -> int:
    try:
        payload = json.loads(sys.stdin.read() or "{}")
    except (TypeError, ValueError) as error:
        print("gate input not valid JSON: " + str(error), file=sys.stderr)
        return 2
    if not isinstance(payload, dict):
        print("gate input root must be object", file=sys.stderr)
        return 2

    constraint_data = payload.get("data")
    if not isinstance(constraint_data, dict):
        constraint_data = {}
    prefixes = _string_list(
        constraint_data.get("blocked_tool_prefixes"), _DEFAULT_TOOL_PREFIXES)
    markers = _string_list(
        constraint_data.get("blocked_command_markers"), _DEFAULT_COMMAND_MARKERS)

    tool = payload.get("source_tool")
    if isinstance(tool, str) and tool:
        for prefix in prefixes:
            if tool.startswith(prefix):
                print("editor operation bypasses the ue-editor MCP provider: "
                      + tool)
                return 1

    command = payload.get("command")
    if isinstance(command, str) and command:
        for marker in markers:
            if marker in command:
                print("editor operation bypasses the ue-editor MCP provider: "
                      + marker)
                return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
