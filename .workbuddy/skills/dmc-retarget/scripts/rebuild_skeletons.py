"""重烤三套骨架 FBX（厘米格式），供 UE 内 rebuild_in_editor.py 导入。

厘米格式的关键：rebuild_char.py 在 DMC_EXPORT_CM=1 下会把骨骼 rest 与网格顶点同步 ×100，
并把 scene.unit_settings.scale_length 设成 0.01，导出后 UE 端 import_uniform_scale=1 即可，
骨骼 rest scale 恒为 1（旧米制格式是 root scale=100，会让蒙皮整体下陷十几厘米）。

用法：
    python rebuild_skeletons.py                       # 三个角色全烤
    python rebuild_skeletons.py --roles Dante         # 只烤一个
    python rebuild_skeletons.py --blender <exe>       # 指定 Blender

产物：<DMC5_BUILD_DIR>/<Role>_Mannequin.fbx（默认 E:/GitHub/ReExtractor/output/dmc5_build）
"""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REBUILD_CHAR = os.path.join(HERE, 'rebuild_char.py')
DEFAULT_BUILD = os.environ.get('DMC5_BUILD_DIR') or r'E:/GitHub/ReExtractor/output/dmc5_build'


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--roles', default='Nero,Dante,Vergil')
    ap.add_argument('--blender', default='blender')
    ap.add_argument('--build-dir', default=DEFAULT_BUILD)
    ap.add_argument('--timeout', type=float, default=1800.0)
    args = ap.parse_args()

    env = dict(os.environ)
    env['DMC_EXPORT_CM'] = '1'
    env['DMC5_BUILD_DIR'] = args.build_dir

    failed = []
    for role in [r.strip() for r in args.roles.split(',') if r.strip()]:
        cmd = [args.blender, '-b', '--python-exit-code', '1', '--python', REBUILD_CHAR, '--', role]
        print('=== rebuild skeleton: %s' % role)
        r = subprocess.run(cmd, capture_output=True, text=True, errors='replace',
                           env=env, timeout=args.timeout)
        out = os.path.join(args.build_dir, '%s_Mannequin.fbx' % role)
        ok = os.path.isfile(out) and os.path.getsize(out) > 0
        # 关键行：unit fix 打印 pelvis 的厘米坐标，应与旧值（米）差 100 倍
        tail = [l for l in (r.stdout or '').splitlines() if 'unit fix' in l or 'exported' in l]
        print('    rc=%d size=%.2f MB %s' % (r.returncode,
                                             (os.path.getsize(out) / 2**20) if ok else 0,
                                             'OK' if ok else 'FAIL'))
        for line in tail[-2:]:
            print('    ' + line.strip()[:110])
        if not ok:
            failed.append(role)
            print('    stderr: ' + (r.stderr or '')[-300:].replace('\n', ' | '))

    print('\nSKELETONS_DONE ok=%d failed=%s' % (3 - len(failed), failed or 'none'))
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
