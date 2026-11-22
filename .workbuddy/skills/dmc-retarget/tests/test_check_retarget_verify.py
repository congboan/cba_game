#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""checks/check_retarget_verify.py 的裁决测试。

跑法：python .workbuddy/skills/dmc-retarget/tests/test_check_retarget_verify.py

覆盖四种必须区分的裁决，缺一条这个门禁就有假阳性或假阴性：
  * 无报告            → 0（不误伤无关提交）
  * 报告 pass         → 0
  * 报告 fail         → 1
  * 报告 pass 但 FBX 更新 → 1（导出后没重验）
外加两条协议边界：空载荷 → 2，非 pre_commit 事件 → 0。
"""
from __future__ import annotations

import json
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
CHECK = os.path.normpath(os.path.join(HERE, "..", "checks", "check_retarget_verify.py"))
REPORT_NAME = "dmc_retarget_verify.json"


class GateTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.repo = self._tmp.name
        self.build = os.path.join(self.repo, "build")
        os.makedirs(os.path.join(self.build, "Saved"), exist_ok=True)
        self.report_path = os.path.join(self.build, "Saved", REPORT_NAME)
        self.env = dict(os.environ)
        self.env["DMC5_BUILD_DIR"] = self.build

    def tearDown(self):
        self._tmp.cleanup()

    def _run(self, payload):
        proc = subprocess.run(
            [sys.executable, CHECK],
            input=json.dumps(payload),
            capture_output=True,
            text=True,
            env=self.env,
        )
        return proc.returncode, proc.stdout + proc.stderr

    def _write(self, report):
        with open(self.report_path, "w", encoding="utf-8") as handle:
            json.dump(report, handle)

    def test_no_report_abstains(self):
        code, out = self._run({"event": "pre_commit", "repo_root": self.repo})
        self.assertEqual(code, 0, out)

    def test_pass_allows(self):
        self._write({"status": "pass", "failures": []})
        code, out = self._run({"event": "pre_commit", "repo_root": self.repo})
        self.assertEqual(code, 0, out)

    def test_fail_blocks(self):
        self._write({"status": "fail", "failures": ["pose residual 10.7cm"]})
        code, out = self._run({"event": "pre_commit", "repo_root": self.repo})
        self.assertEqual(code, 1, out)
        self.assertIn("pose residual", out)

    def test_stale_report_blocks(self):
        fbx = os.path.join(self.repo, "Rig.fbx")
        with open(fbx, "wb") as handle:
            handle.write(b"x" * 64)
        stat = os.stat(fbx)
        # report describes the FBX as it was before the re-export
        self._write({
            "status": "pass",
            "failures": [],
            "fbx": fbx,
            "fbx_size": stat.st_size,
            "fbx_mtime": stat.st_mtime - 120.0,
        })
        code, out = self._run({"event": "pre_commit", "repo_root": self.repo})
        self.assertEqual(code, 1, out)

    def test_fresh_report_allows(self):
        fbx = os.path.join(self.repo, "Rig.fbx")
        with open(fbx, "wb") as handle:
            handle.write(b"x" * 64)
        stat = os.stat(fbx)
        self._write({
            "status": "pass",
            "failures": [],
            "fbx": fbx,
            "fbx_size": stat.st_size,
            "fbx_mtime": stat.st_mtime,
        })
        code, out = self._run({"event": "pre_commit", "repo_root": self.repo})
        self.assertEqual(code, 0, out)

    def test_empty_payload_is_failure(self):
        code, out = self._run({})
        self.assertEqual(code, 2, out)

    def test_other_event_skips(self):
        self._write({"status": "fail", "failures": ["x"]})
        code, out = self._run({"event": "pre_write", "repo_root": self.repo})
        self.assertEqual(code, 0, out)


if __name__ == "__main__":
    unittest.main(verbosity=2)
