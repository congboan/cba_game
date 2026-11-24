"""并行重烤三套角色的全部动画 FBX（厘米格式）。

为什么必须用 --shard/--of 而不是 --pending-shard/--pending-of：
  后者的切片发生在「过滤掉已存在产物之后」的列表上，而各分片启动时刻不同、看到的磁盘
  状态不同，切片会错位——实测出现两个分片抢同一个文件、同时有文件两边都不管。
  --shard 切在 discover() 出来的完整 jobs 列表上，切分固定不重叠。

为什么 --file-timeout 要给 1800：
  Nero 的 basic_003（Idle_leave_Start）有 2085 帧，单进程理论 542 s，多进程争抢后
  600 s 必被杀，表现和死循环一样。默认 600 只适合均匀短片段的角色。

为什么需要 --skip：
  个别动作会让 retarget_char.py 卡在烘焙循环里永不返回（确定性，重烤必复现）：
  pl0000_gt_jabara_013 / pl0100_basic_004 / pl0100_special_021。干等超时等于白烧半小时。

用法：
    python rebuild_animations.py                        # 全部，默认分片
    python rebuild_animations.py --roles Dante --shards 6
    python rebuild_animations.py --no-export-cm         # 回退旧米制格式（不推荐）
"""
import argparse
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
BAKE_ALL = os.path.join(HERE, 'bake_all.py')
RETARGET = os.path.join(HERE, 'retarget_char.py')
BUILD = os.environ.get('DMC5_BUILD_DIR') or r'E:/GitHub/ReExtractor/output/dmc5_build'
GLB = r'E:/GitHub/ReExtractor/output/DMC5/export/_glbanim'

# role -> (glb 子目录, 源前缀, 输出目录, blend, 默认分片数, 已知死循环)
ROLE_CFG = {
    'Nero': ('nero', 'pl0000_', 'baked_cm_nero', 'Nero_Mannequin.blend', 4,
             'pl0000_gt_jabara_013.fbx'),
    'Dante': ('dante', 'pl0100_', 'baked_cm_dante', 'Dante_Mannequin.blend', 4,
              'pl0100_basic_004.fbx,pl0100_special_021.fbx'),
    'Vergil': ('vergil_playable', 'pl0800_', 'baked_cm_vergil', 'Vergil_Mannequin.blend', 2, ''),
}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--roles', default='Nero,Dante,Vergil')
    ap.add_argument('--blender', default='blender')
    ap.add_argument('--build-dir', default=BUILD)
    ap.add_argument('--glb-root', default=GLB)
    ap.add_argument('--shards', type=int, default=0, help='覆盖所有角色的分片数')
    ap.add_argument('--file-timeout', type=float, default=1800.0)
    ap.add_argument('--export-cm', dest='export_cm', action='store_true', default=True)
    ap.add_argument('--no-export-cm', dest='export_cm', action='store_false')
    ap.add_argument('--log-dir', default='')
    args = ap.parse_args()

    procs = []
    for role in [r.strip() for r in args.roles.split(',') if r.strip()]:
        if role not in ROLE_CFG:
            print('unknown role: %s' % role)
            continue
        glb_sub, prefix, outdir, blend, def_shards, skip = ROLE_CFG[role]
        shards = args.shards or def_shards
        logdir = args.log_dir or os.path.join(args.build_dir, 'Saved', 'bake_logs_%s' % role.lower())
        for i in range(shards):
            cmd = [sys.executable, BAKE_ALL,
                   '--glb-root', os.path.join(args.glb_root, glb_sub),
                   '--prefix', prefix,
                   '--out', os.path.join(args.build_dir, outdir),
                   '--blend', os.path.join(args.build_dir, blend),
                   '--retarget', RETARGET,
                   '--blender', args.blender,
                   '--jobs', '1',
                   '--shard', str(i), '--of', str(shards),
                   '--file-timeout', str(int(args.file_timeout)),
                   '--log-dir', logdir]
            if args.export_cm:
                cmd.append('--export-cm')
            if skip:
                cmd += ['--skip', skip]
            print('start %s shard %d/%d' % (role, i, shards))
            procs.append((role, i, subprocess.Popen(cmd)))

    t0 = time.time()
    print('\n%d shards running. 预计 7-10 个/分钟（10 分片、CPU 打满时）' % len(procs))
    for role, i, p in procs:
        p.wait()
        print('  %s shard %d/%d exited rc=%d  (%.1f min)'
              % (role, i, len(procs), p.returncode, (time.time() - t0) / 60))

    print('\n计数：')
    for role in [r.strip() for r in args.roles.split(',') if r.strip()]:
        if role not in ROLE_CFG:
            continue
        outdir = os.path.join(args.build_dir, ROLE_CFG[role][2])
        n = len([f for f in os.listdir(outdir) if f.endswith('.fbx')]) if os.path.isdir(outdir) else 0
        print('  %-8s %d' % (role, n))
    print('ANIMATIONS_DONE')


if __name__ == '__main__':
    main()
