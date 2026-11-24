"""在 UE 编辑器内启动某角色的动画导入 driver（tick 驱动，立即返回，进度写文件）。

为什么必须异步：import_anim.py 的同步模式会占住 game thread，几百个动画要几十分钟，
MCP 调用直接超时；更糟的是命中断点时调用永不返回。driver 用 Slate tick 接力，
每次处理一小批，MCP 侧只需轮询 Saved/import_driver_status.json。

前提：骨架已由 rebuild_in_editor.py 导入（SK_<Role>_Mannequin 存在），
     动画 FBX 已由 rebuild_animations.py 烤好（厘米格式）。

用法（编辑器内 execute_python）：
    import os
    os.environ['REBUILD_ROLE'] = 'nero'      # nero | dante | vergil
    p = r'E:/Unreal Projects/cba_game/.workbuddy/skills/dmc-retarget/scripts/rebuild_import_driver.py'
    exec(compile(open(p, encoding='utf-8').read(), p, 'exec'))

逐角色串行跑（同时跑多个 driver 会争抢同一个 tick，总吞吐不变但进度互相拖慢）。
角色跑完后换 REBUILD_ROLE 再执行一次即可，进度账本会自动跳过已导入的。
"""
import os

ROLE = os.environ.get('REBUILD_ROLE', 'nero')

CFG = {
    'nero': dict(baked='baked_cm_nero', skel='Nero', pre='pl0000_', asset='AS_Nero_', tag=''),
    'dante': dict(baked='baked_cm_dante', skel='Dante', pre='pl0100_', asset='AS_Dante_', tag='dante'),
    'vergil': dict(baked='baked_cm_vergil', skel='Vergil', pre='pl0800_', asset='AS_Vergil_', tag='vergil'),
}
c = CFG[ROLE]

os.environ['DMC5_BAKED_DIR'] = 'E:/GitHub/ReExtractor/output/dmc5_build/' + c['baked']
os.environ['DMC_SKEL'] = '/DMC_V_Assets/Mannequin/%s/SK_%s_Mannequin' % (c['skel'], c['skel'])
os.environ['DMC_ANIM_ROOT'] = '/DMC_V_Assets/Mannequin/%s/Animations' % c['skel']
os.environ['DMC_SOURCE_PREFIX'] = c['pre']
os.environ['DMC_ASSET_PREFIX'] = c['asset']
os.environ['DMC_ROLE'] = ROLE
os.environ['DMC_STATE_TAG'] = c['tag']
# 厘米格式 FBX 必须配 1.0；旧米制格式才是 100。两者混用会差 100 倍。
os.environ['DMC_IMPORT_SCALE'] = '1'
os.environ['DMC_MIN_AGE_S'] = '0'

_p = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'import_driver.py')
_src = open(_p, encoding='utf-8').read()
_ns = {'__name__': 'rebuild_driver_' + ROLE}
exec(compile(_src, _p, 'exec'), _ns)
print('DRIVER_STARTED role=%s skel=%s scale=%s'
      % (ROLE, os.environ['DMC_SKEL'], os.environ['DMC_IMPORT_SCALE']))
