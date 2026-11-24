"""Batch-drive retarget_char.py over every per-motion glb produced by `animallmerged`.

One Blender process per file is the baseline (measured 19.8 s each: ~7 s boot + read
blend, 2.6 s glTF import, bake, 1.1 s FBX export), so the whole Nero set of 608
motions is over three hours serially.  This driver runs N workers in parallel and
resumes -- an existing non-empty FBX is skipped -- which is what makes an
interrupted 600-file run a restart instead of a redo.

The output name is dictated by the importer, not by taste:
`import_anim.py::split_stem` parses `pl0000_<key>_<index>` into a motlist key and a
zero-padded motion index, then looks the real action name up in
`motion_names_nero.json`.  Rename anything here and asset naming silently degrades
to `AS_Nero<Group>_<index>`.

Usage (paths are machine-specific, never hardcode them in the skill body):
    python bake_all.py --glb-root <dir> --out <dir> --blend <blend> \
        --retarget <retarget_char.py> [--blender <exe>] [--jobs 3] \
        [--shard 0 --of 3] [--limit N]
"""

from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
import sys
import time

MOTION_RE = re.compile(r"_motion(\d+)_id(\d+)\.glb$", re.IGNORECASE)
SOURCE_PREFIX = "pl0000_"


def discover(glb_root: str, prefix: str = "pl0000_") -> list[dict]:
    """<glb_root>/<motlist>/NNN_<motlist>_motion<IDX>_id<N>.glb -> job rows.

    `prefix` is the role's actor id (Nero pl0000_, Dante pl0100_, Vergil pl0300_).
    It decides both how the motlist key is stripped off the directory name and what
    the output FBX is called, so it has to match the importer's SOURCE_PREFIX.
    """
    jobs: list[dict] = []
    for stem in sorted(os.listdir(glb_root)):
        directory = os.path.join(glb_root, stem)
        if not os.path.isdir(directory):
            continue
        # A motlist without the role prefix (`em9999_catch`) keeps its name verbatim
        # so the action-name table still resolves.
        key = stem[len(prefix):] if stem.startswith(prefix) else stem
        for name in sorted(os.listdir(directory)):
            match = MOTION_RE.search(name)
            if not match:
                continue
            index = int(match.group(1))
            anim = "%s%s_%03d" % (prefix, key, index)
            jobs.append({
                "glb": os.path.join(directory, name),
                "fbx": anim + ".fbx",
                "anim": anim,
                "motlist": stem,
                "index": index,
                "mot_number": int(match.group(2)),
            })
    return jobs


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--glb-root", required=True)
    # 角色 actor id 前缀：Nero pl0000_ / Dante pl0100_ / Vergil pl0300_。
    # 输出 FBX 名与 import_anim.py 的 SOURCE_PREFIX 必须一致，否则动作名查不到。
    parser.add_argument("--prefix", default=SOURCE_PREFIX)
    parser.add_argument("--out", required=True)
    parser.add_argument("--blend", required=True)
    parser.add_argument("--retarget", required=True)
    parser.add_argument("--blender", default="blender")
    parser.add_argument("--jobs", type=int, default=3)
    parser.add_argument("--shard", type=int, default=0)
    parser.add_argument("--of", type=int, default=1)
    parser.add_argument("--limit", type=int, default=0)
    parser.add_argument("--log-dir", default="")
    # 单文件超时。实测 `pl0000_gt_jabara_013`（仅 270 帧、正常 70 s）在
    # view_layer.update() 里卡死 48 分钟仍未退出：烘焙是纯 CPU 循环，卡住时进程既不写日志
    # 也不退出，只能靠外部计时判定。默认 600 s ≈ 正常耗时（约 0.26 s/帧）的 5 倍余量。
    parser.add_argument("--file-timeout", type=float, default=600.0)
    parser.add_argument("--no-timeout", action="store_true")
    # `--shard` 按全量 jobs 切，分片之间互斥，适合从头开跑。
    # `--pending-shard` 按「还没烤的那批」切，用于把某个落后分片的尾巴拆给空闲进程：
    # 全量分片此时已经无济于事（快的分片早跑完了，慢的分片里还压着全部剩余量）。
    parser.add_argument("--pending-shard", type=int, default=-1)
    parser.add_argument("--pending-of", type=int, default=1)
    # 厘米导出模式：把骨骼/网格数值烘成厘米再导出，配合 import_anim.py 的
    # DMC_IMPORT_SCALE=1。产物在 UE 里骨骼 scale=1，不会再污染 IK goal 的变换。
    # 旧格式（不传此开关）在 UE 里是 root scale=100，导入端要用 DMC_IMPORT_SCALE=100。
    # 两种格式的 FBX 不能混用，重烤与重导必须成对选择。
    parser.add_argument("--export-cm", action="store_true")
    # 已知会让 retarget_char.py 死循环的文件（重烤可稳定复现），直接跳过而不是
    # 每个白等一次 --file-timeout。实测名单：pl0100_basic_004、pl0100_special_021、
    # pl0000_gt_jabara_013。逗号分隔，只写文件名。
    parser.add_argument("--skip", default="")
    # 定向重烤（见 pending 构造处的注释）。例：--only @Saved/bad_fbx.txt
    parser.add_argument("--only", default="")
    args = parser.parse_args()

    jobs = discover(args.glb_root, args.prefix)
    if args.of > 1:
        # Interleave rather than slice: each shard then samples every motlist, so a
        # single shard finishing early still proves the whole range works.
        jobs = jobs[args.shard::args.of]
    if args.limit:
        jobs = jobs[:args.limit]

    os.makedirs(args.out, exist_ok=True)
    log_dir = args.log_dir or os.path.join(os.path.dirname(args.out.rstrip("/\\")), "Saved", "bake_logs")
    os.makedirs(log_dir, exist_ok=True)
    tag = "p%dof%d" % (args.pending_shard, args.pending_of) \
        if (args.pending_of > 1 and args.pending_shard >= 0) \
        else "s%dof%d" % (args.shard, args.of)
    log_path = os.path.join(log_dir, "bake_%s.log" % tag)
    state_path = os.path.join(log_dir, "bake_%s_status.json" % tag)

    done = 0
    skipped = 0
    failed: list[str] = []
    skip_set = set(s.strip() for s in getattr(args, "skip", "").split(",") if s.strip())
    # `--only` 定向重烤：逗号分隔的 FBX 名（或 @文件，每行一个）。命中集合内**强制重烤**
    # （忽略「产物已存在」的跳过），用于修完 retarget_char.py 后只重做受影响的 clip，
    # 不必把 1665 段全部重来。
    only_arg = getattr(args, "only", "") or ""
    only_set = set()
    if only_arg.startswith("@"):
        with open(only_arg[1:], encoding="utf-8") as fh:
            only_set = {line.strip() for line in fh if line.strip()}
    elif only_arg:
        only_set = {s.strip() for s in only_arg.split(",") if s.strip()}
    pending = []
    for job in jobs:
        if job["fbx"] in skip_set:
            skipped += 1
            continue
        target = os.path.join(args.out, job["fbx"])
        job["target"] = target
        if only_set:
            if job["fbx"] in only_set:
                pending.append(job)
            else:
                skipped += 1
            continue
        if os.path.isfile(target) and os.path.getsize(target) > 0:
            skipped += 1
        else:
            pending.append(job)

    if only_set:
        missing = only_set - {job["fbx"] for job in jobs}
        if missing:
            print("ONLY_NOT_FOUND %d: %s" % (len(missing), sorted(missing)[:8]))

    if args.pending_of > 1 and args.pending_shard >= 0:
        pending = pending[args.pending_shard::args.pending_of]

    started = time.time()
    # 子进程环境：--export-cm 时给 retarget_char.py 打开厘米导出模式，
    # 让 FBX 里骨骼与网格都是厘米数值（UE 端才能 import_uniform_scale=1，
    # 骨骼 scale 保持 1，IK goal 不被 100 倍污染）。
    child_env = dict(os.environ)
    if getattr(args, "export_cm", False):
        child_env["DMC_EXPORT_CM"] = "1"
    with open(log_path, "a", encoding="utf-8") as log:
        log.write("\n=== bake_all shard %s: %d jobs, %d pending, %d already baked ===\n"
                  % (tag, len(jobs), len(pending), skipped))
        log.flush()

        # Simple fixed-size pool: starve one worker at a time instead of a queue so
        # a hung Blender is visible as a stale log rather than a silent queue jam.
        running: list[tuple[subprocess.Popen, dict, object, float]] = []
        queue = list(pending)
        index = 0
        try:
            while queue or running:
                while queue and len(running) < args.jobs:
                    job = queue.pop(0)
                    index += 1
                    cmd = [args.blender, "-b", "--python-exit-code", "1",
                           "--python", args.retarget, "--",
                           job["glb"], job["target"], job["anim"], args.blend]
                    handle = open(os.path.join(log_dir, "w_%s_%03d.log" % (tag, index)), "w",
                                  encoding="utf-8")
                    proc = subprocess.Popen(cmd, stdout=handle, stderr=subprocess.STDOUT,
                                            env=child_env)
                    running.append((proc, job, handle, time.time()))
                    log.write("[%d/%d] start %s\n" % (done + len(running), len(pending), job["fbx"]))
                    log.flush()

                time.sleep(1.0)
                for entry in list(running):
                    proc, job, handle, started_at = entry
                    if proc.poll() is None:
                        if not args.no_timeout and time.time() - started_at > args.file_timeout:
                            proc.kill()
                            proc.wait(timeout=30)
                            running.remove(entry)
                            handle.close()
                            failed.append(job["fbx"] + " (timeout)")
                            log.write("[TIMEOUT %.0fs] %s\n"
                                      % (time.time() - started_at, job["fbx"]))
                            log.flush()
                        continue
                    running.remove(entry)
                    handle.close()
                    ok = proc.returncode == 0 and os.path.isfile(job["target"]) \
                        and os.path.getsize(job["target"]) > 0
                    if ok:
                        done += 1
                        log.write("[%d/%d] OK %s %.2f MB\n"
                                  % (done + skipped, len(jobs), job["fbx"],
                                     os.path.getsize(job["target"]) / 1048576))
                    else:
                        failed.append(job["fbx"])
                        log.write("[FAIL rc=%s] %s\n" % (proc.returncode, job["fbx"]))
                    log.flush()
                    state = {"shard": tag, "total": len(jobs), "ok": done, "skipped": skipped,
                             "failed": len(failed), "pending": len(queue) + len(running),
                             "elapsed_s": round(time.time() - started, 1)}
                    with open(state_path, "w", encoding="utf-8") as state_handle:
                        json.dump(state, state_handle, indent=1)
        except KeyboardInterrupt:
            for proc, _job, handle, _t in running:
                proc.terminate()
                handle.close()
            raise

        log.write("=== shard %s finished: ok=%d skipped=%d failed=%d in %.0fs ===\n"
                  % (tag, done, skipped, len(failed), time.time() - started))
        if failed:
            log.write("FAILED FILES:\n" + "\n".join(failed) + "\n")
    print("SHARD %s ok=%d skipped=%d failed=%d total=%d"
          % (tag, done, skipped, len(failed), len(jobs)))
    if failed:
        print("FAILED " + json.dumps(failed[:20], ensure_ascii=False))
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
