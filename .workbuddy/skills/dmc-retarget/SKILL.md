---
name: dmc-retarget
description: 把 DMC5 角色（Nero/Dante/Vergil）的骨骼与动画重定向到项目的 91 骨 Mannequin 重构骨架（UE 里是 SK_Nero_Mannequin，与 GASP 的 SK_UEFN_Mannequin 共用 91 核心骨）。用于从游戏 pak 提取 mesh/motlist、重建 Mannequin 骨架并迁移蒙皮权重、烘焙世界空间增量动画、按五道门禁验证后导出 FBX，以及**把烘焙产物导入 UE**（动画导入唯一正确路径、动作名命名规则、100 倍单位差的判定与修法、批量导入续跑入口）。凡是"给 DMC 角色做动画/骨骼/导入 UE/命名动画资产/动画尺寸不对"的任务都必须先读本技能。含已证伪做法（Twist 分摊、位置性重刷权重、单 part 导动画、坐标系修在 dq 上、Interchange 动画专用路、CBADevToolset.ImportAnimationOnly），避免重复烧轮次。
constraints:
  - id: dmc-retarget.export-verified
    evaluator: script
    when: pre_commit
    data:
      script: checks/check_retarget_verify.py
      timeout: 10
    action: deny
    reason: "最近一次重定向导出未通过验证，或验证早于 FBX 变更"
---

# DMC5 → Mannequin Retarget

`<skill_dir>` 指 `.workbuddy/skills/dmc-retarget`。脚本是 Blender 侧实现，**不在 UE 进程内运行**。

## 唯一入口 / 已废弃路径（2026-11-22 血账，先读这段）

正确流水线只有一条：`dmc5_build/` + 本技能 `scripts/`，目标骨架是
`<DMC5_BUILD_DIR>/Nero_Mannequin.blend`（**91 骨**）。参考机器上是
`E:/GitHub/ReExtractor/output/dmc5_build/`，**换机器路径会变，开工先问用户**（见「环境依赖」节）。

`<DMC5_BUILD_DIR 的上一级>/DMC5/retarget2/` 是 **10-31 18:27 的早期版本，已被取代**
（参考机器：`E:/GitHub/ReExtractor/output/DMC5/retarget2/`）：

| 文件 | 归属 | 状态 |
|---|---|---|
| `retarget2/rebuild_to_manny.py` → `Nero_Retarget5.blend`（330 骨） | 早期 | **废弃** |
| `retarget2/bake_retarget.py` | 早期 | **废弃** |
| `dmc5_build/rebuild_char.py` → `Nero_Mannequin.blend`（91 骨） | 正确 | 在用 |
| `dmc5_build/retarget_char.py` | 正确 | 在用 |

两者骨**位置完全相同**、骨**朝向差 90°**，所以用错 pipeline 的结果是
「静态看着正常，一播动画腿被拉成细棍、躯干压扁」，极容易被误判成蒙皮权重或单位问题。
拿 `retarget2` 的产物套到 91 骨骨架上，怎么调参数都修不好——因为那是两套 rig。

**判定当前资产来自哪条流水线，只认这一条证据**，不要靠目录相邻、文件时间或 docstring：

```python
unreal.load_asset('<已验收的动画资产>').get_editor_property('asset_import_data').script_get_first_filename()
# 正确结果应指向 <DMC5_BUILD_DIR>/<Name>_<Anim>.fbx（参考机器在 E:/GitHub/ReExtractor/output/dmc5_build/）
```

补充判据：`comp.get_num_bones()` 对 `SKM_Nero_Mannequin` 必须是 **91**。
如果手里 rig 的骨数是 330，就说明用错了 pipeline。

**烘焙完要导入 UE 的，直接跳到「第五步：导入 UE」**：那里是唯一正确的导入配方
（FbxFactory 动画专用 + `import_uniform_scale=100`）、命名规则（用动作名不用序号）、
四项验收门禁和续跑入口。不要重新推导，也不要走 `ImportAnimationOnly`。

> 注意：这一段描述的是**旧米制格式**的导入配方（scale=100）。自 2026-11-24 起，
> 全量重建走**厘米格式**（`DMC_EXPORT_CM=1` + `DMC_IMPORT_SCALE=1`），见下一节 SOP。
> 旧格式仅作为「不重建、只补几个动画」时的兼容路径保留。

## 全量重建 SOP（2026-11-24 完整跑通，三套角色）

换骨架格式、换角色、或需要一次性重建时按这个顺序做。四个脚本都在本技能 `scripts/`：

| 阶段 | 脚本 | 执行环境 | 产物 |
|---|---|---|---|
| ① 骨架 | `rebuild_skeletons.py` | 命令行（调 Blender） | `<Role>_Mannequin.fbx`（厘米格式） |
| ② 动画 | `rebuild_animations.py` | 命令行（调 bake_all + Blender） | `baked_cm_<role>/*.fbx` |
| ③ 骨架/材质/物理/IK | `rebuild_in_editor.py` | **UE 编辑器内** python | SKM / SK / PHYS / IK_Rig |
| ④ 动画导入 | `rebuild_import_driver.py` | **UE 编辑器内** python | AnimSequence |

```bash
# ① 三套骨架（每个约 40 秒）
python .workbuddy/skills/dmc-retarget/scripts/rebuild_skeletons.py --blender <blender.exe>

# ② 全部动画（1770 个，10 分片约 3.5 小时；CPU 打满、磁盘 0.6%，瓶颈是 CPU）
python .workbuddy/skills/dmc-retarget/scripts/rebuild_animations.py --blender <blender.exe>
```

```python
# ③ UE 内：清场 -> 导入骨架 -> 材质 -> 物理 -> IK -> 验收
import os
os.environ['REBUILD_STAGE'] = 'all'          # 或单独跑 cleanup/import_skel/materials/physics/ik/verify
p = r'E:/Unreal Projects/cba_game/.workbuddy/skills/dmc-retarget/scripts/rebuild_in_editor.py'
exec(compile(open(p, encoding='utf-8').read(), p, 'exec'))

# ④ UE 内：逐角色串行导动画（每个约 20-40 分钟，异步 tick，用 Saved/import_driver_status.json 看进度）
os.environ['REBUILD_ROLE'] = 'nero'          # nero -> dante -> vergil
p = r'E:/Unreal Projects/cba_game/.workbuddy/skills/dmc-retarget/scripts/rebuild_import_driver.py'
exec(compile(open(p, encoding='utf-8').read(), p, 'exec'))
```

**验收判据（`REBUILD_STAGE=verify` 直接打印全套）**：

| 指标 | 合格值 | 不合格说明 |
|---|---|---|
| 全部骨骼 `scale` | **1.0** | 米制格式是 `root=100` |
| 纯网格蒙皮后最低点 | **±2 cm** 内 | 米制格式 -13 ~ -20 cm（脚陷地） |
| IK goal 的 `Transform.scale` | **1** | 旧格式 100，方块放大 100 倍 |
| IK `goal_size` | **7.0** | 旧格式要靠 0.07 补偿 |
| IK 链数 | **30** | 重载后再读才可信 |
| 材质 `grid_left` | **0**（Nero 允许 1：`m_handR` 槽历史为空） | 说明漏绑 |
| 动画 sole 采样 | 每段 6 帧内 `min(foot/ball)` 都 **≥ -5 cm** | 见「部分 clip 的 root 被写成骨盆静止高度」；A/B/D 类命中即不合格 |
| 动画 sole 采样（**已知误报，先排除再判**） | 排除后应为 0 段 | ①**部分体 clip**（名含 `_diff`/`_U-Body`/`_Arm-Only`/`_NormalShot`/`_add`）下半身无动画，root 恒定沉一个骨盆高度，天生如此；②**带根运动 clip**（root 竖直 span > 100 cm，最高 15.6 m，如 `Damage_Away_*_Fly`、`Trickstar_Mustang_Air`、`Emperor_Bike-Stinger_Jump_*`）是源动画合法的击飞/坠落位移，见下节 |
| Persona `Approx Size` 的 Z | 等于**纯网格高**（Nero 194.3 / Dante 194.4 / Vergil 198.5） | 多出 4~6 cm = 物理体胶囊体撑大组件 bounds，Persona 会抬角色 |

**四条硬约束，违反任何一条都会白跑几小时**：

1. **烘焙与导入必须成对切换**。厘米 FBX 配 `DMC_IMPORT_SCALE=1`，米制 FBX 配 `100`。
   混用差 100 倍，且「只重烤骨架不重烤动画」会得到 scale=1 骨架 + scale=100 动画，比现状更糟。
2. **动画必须输出到新目录**。`bake_all.py` 会跳过已存在产物，指向旧目录等于什么都没做。
3. **多分片一律用 `--shard/--of`**，不要用 `--pending-shard`（切片位置随磁盘状态漂移，会重复+漏）。
   核对：各分片 jobs 数之和 == 源总数（Dante 208×2+207×2=830）。
4. **`--file-timeout 1800`**，只用 `--skip` 排掉确认死循环的三个文件。
   2000+ 帧的动作在并行下会超 600 s，看着和死循环一样。

**参考实测数据（2026-11-24）**：烘焙 Nero 607 / Dante 828 / Vergil 335 = 1770；
导入 1665（Nero 568 / Dante 764 / Vergil 333）；缺 3 个确定性死循环
（`pl0000_gt_jabara_013`、`pl0100_basic_004`、`pl0100_special_021`）。

## 覆盖缺口（先认清边界，别虚构门禁）

产物是 FBX，验证跑在 Blender 进程里，`pre_write` 看不到这条路径。因此：

- **能做成硬门禁**的只有事后指标：本 skill 的 `pre_commit` 门禁读
  `scripts/verify_rig_anim.py` 落盘的 `Saved/dmc_retarget_verify.json`，
  报告缺失 → abstain，`status != pass` 或报告比 FBX 旧 → deny。
- **做不成门禁**的：解包出来的 motlist 是否选对、骨架层是否正确、
  Blender 脚本自身逻辑、UE 里实际观感、布料骨是否覆盖整件大衣。
  这些只能靠验证脚本的数值 + 渲染对比 + 人工看一眼。
- 不要因为写了 YAML 就把上面第二类说成机械强制。

## 环境依赖与数据链（换机器 / 新 session 先读这一节）

### 仓库存什么、不存什么

| 在 git 里 | 不在 git 里 |
|---|---|
| 本项目源码、Config、`Plugins/GameFeatures/DMC_V_Assets/Content/**`（`SK_`/`SKM_`/`PHYS_` 与动画 `.uasset`） | `Saved/`（项目 `.gitignore:5`）—— 一次性脚本、进度、报告都在这里。**需要固化的东西一律放进本技能，不要放 `Saved/`** |
| `.workbuddy/skills/**`（含本技能 `scripts/` `checks/` `tests/`） | ReExtractor 的 `output/`（其仓库 `.gitignore:40`）—— 解包产物、glb、blend、烘焙 FBX 全在这里 |

推论：**换机器后 DMC5 侧的一切中间产物都要重跑**，本项目的 UE 资产不用重建。

### 开工第一件事：向用户索取机器相关输入

数据源、工具路径**因机器而异**，一律不入库、不硬编码、不跨机器复用。
每个新 session 的第一句就该是问这个，而不是去猜路径：

| 变量 | 要问什么 | 用途 | 缺了会怎样 |
|---|---|---|---|
| `DMC5_GAME_DIR` | DMC5 安装目录（含 `*.pak` 与补丁/DLC 子目录） | `extract` / `find` / `motnames` | 无法解包 |
| `DMC5_LISTFILE` | pak 路径字典（每行一个 pak 内路径；Steam 版实测 70,771 行 / 5.35 MB） | `--list` 必需 | 报 `Entry not found in any loaded PAK` |
| `DMC5_CLI` | ReExtractor CLI 可执行/`dll` 路径 | 全部提取与 `motnames` | 无工具 |
| `DMC5_EXTRACTED` | 已解包目录 | `--folder` 模式（`motnames` / `animallmerged`） | 只能走 `--game-dir` |
| `DMC5_BUILD_DIR` | 中间产物根目录（glb / blend / mapping / baked） | 第二~四步输入输出 | 脚本缺省会回落参考机器的 `E:/GitHub/ReExtractor/output/dmc5_build`，换机器会读错盘 |
| `DMC5_BAKED_DIR` | `retarget_char.py` 产物目录（含 `*.fbx`） | `import_anim.py` 的输入 | **脚本直接报错**并提示来问用户 |
| `BLENDER_EXE` | Blender 可执行文件 | 第二~四步 | 无工具 |

两个固定要求（与机器无关，属于功能门槛）：

- **Blender** 需支持 5.3 的 slotted Action API（`action.layers[].strips[].channelbags[].fcurves`；
  旧版 `action.fcurves` 已移除）
- **UE 5.9 源码构建**，导入依赖 Interchange 与 `AnimPoseExtensions`；MCP 走 `ue-editor`
  （`http://localhost:8000/mcp`）

**`listfile` 是什么**：RE Engine 的 pak **只存路径 hash、不存文件名**。`PakService.LoadListFile`
逐行 `GetFilepathHash(line)` 建 `hash → 真实路径` 的字典，`extract <path>` 才能定位条目。
所以它是「该游戏版本的全量路径清单」，跟版本强绑定（`DMC5_STM_Release` = Steam 版）；
路径里的 `.motlist.85` / `.mesh.1808282334` 这类数字也随之变化。

### 已确认在 git 里、不需要重造的

`Plugins/GameFeatures/DMC_V_Assets/Content/Mannequin/**`：`SK_Nero_Mannequin`、
`SKM_Nero_Mannequin`、`PHYS_Nero_Mannequin`、已导入的 AnimSequence、布料资产。
换机器时**这些不用重建**，只有 DMC5 侧的中间产物要重跑。

### 数据链（严格按序）

```
<DMC5_GAME_DIR> + <DMC5_LISTFILE>
  └─ extract motlist / meshpart              → <DMC5_EXTRACTED>/natives/x64/...
       └─ animallmerged <parts.txt> <motlist.txt>   → <DMC5_BUILD_DIR>/<Name>.glb
            └─ rebuild_char.py <Name>                → <Name>_Mannequin.blend / .fbx（91 骨）
                 ├─ gen_cloth_bones.py <Role>        → mannequin_bones.json:cloth_by_role
                 └─ retarget_char.py（每动作一次）    → <DMC5_BAKED_DIR>/<Anim>.fbx
                      └─ import_anim.py              → UE AnimSequence
```

### pak 内路径必须现查，禁止硬编码

`.motlist.85`、`.mesh.1808282334` 里的数字是**游戏版本相关**的。换机器或换版本后先 `find`：

```
CLI --game-dir <DMC5> --list <listfile> find "animation/player/pl0000/motlist"
CLI --game-dir <DMC5> --list <listfile> find "character/player/pl0000_nero"
```

`parts.txt` 每行一个 mesh part。Nero 实测就这四行（Dante / Vergil 换 ID 后同样用 `find` 确认）：

```
natives/x64/character/player/pl0000_nero/pl0000_body/pl0000.mesh.1808282334
natives/x64/character/player/pl0000_nero/pl0000_01_head/pl0000_01.mesh.1808282334
natives/x64/character/player/pl0000_nero/pl0000_03_hair/pl0000_03.mesh.1808282334
natives/x64/character/player/pl0000_nero/pl0000_08_humanarm/pl0000_08.mesh.1808282334
```

`motlist.txt` 每行一个 motlist 的**pak 内路径**。注意有一部分在 `motlist/dlc/` 下，
所以要递归搜 `motlist/`，不能只列一层。Nero 实测 **22** 个 motlist。

### 开工最小自检

| 检查 | 期望 |
|---|---|
| `output/DMC5/extracted/natives/x64/animation/player/<id>/motlist` | 有 `.motlist.*`，数量与 `motlist.txt` 行数一致 |
| `output/dmc5_build/*.blend` | 有 `<Name>_Mannequin.blend`（91 骨那套） |
| `output/dmc5_build/baked/*.fbx` | 与目标动作数一致；只有个位数 = 还没批量 retarget |
| UE 里 `SK_<Name>_Mannequin` | 已随仓库提交，不需要重建 |

## 首次准备（每个工作区一次）

脚本不硬编码路径：`BASE` 取环境变量 `DMC5_BUILD_DIR`，缺省是**参考机器**的
`E:/GitHub/ReExtractor/output/dmc5_build`。换机器必须显式设，不要依赖缺省值。

1. 建工作目录，放入 ReExtractor 合并导出的源资产 `<Name>.glb`
2. 把 `<skill_dir>/scripts/mannequin_bones.json` 复制到 `$DMC5_BUILD_DIR/` ——
   这是 Mannequin 91 核心骨的层级表加上各角色的 `cloth_by_role` 段，是第一、二步的输入
3. Blender 需支持 5.3 的 slotted Action API（`action.layers[].strips[].channelbags[].fcurves`；
   旧版 `action.fcurves` 已移除）

| 脚本 | 用途 |
|---|---|
| `scripts/rebuild_char.py` | 建 Mannequin 骨架 + 迁移权重 → `<Name>_Mannequin.blend/.fbx` |
| `scripts/gen_cloth_bones.py` | 按角色生成布料骨 → `mannequin_bones.json` 的 `cloth_by_role` |
| `scripts/retarget_char.py` | 烘焙世界空间增量动画 → `<Anim>.fbx` |
| `scripts/bake_all.py` | 全量烘焙驱动：扫 per-motion glb → 并发布 Blender 进程跑 `retarget_char.py` → 断点续跑 + 分片 |
| `scripts/verify_rig_anim.py` | 五道门禁，落盘验证报告（`pre_commit` 门禁的证据） |
| `scripts/render_check.py` | 全身三联对比：源 clip / 同网格 GT / 重定向 |
| `scripts/render_wrist.py` | 手腕三视图，机位按关节世界坐标对齐 |
| `scripts/probe_clothweight.py` | 统计哪些布料骨真正带权重 |
| `scripts/probe_axis.py` | 量骨骼位置与轴向，判 twist 骨是否落在肢体轴上 |

## 角色 ID（先查表，别猜）

| 角色 | ID | 说明 |
|---|---|---|
| Nero | `pl0000` | 恶魔右手；`pl0000_br` 是 Blue Rose 手枪动作组 |
| Dante | `pl0100` | **不是 pl0001**；双枪是 `pl0100_ebo_ivo` |
| Vergil | `pl0300` | 未验证，本 skill 的首个复用对象 |

motlist 路径形如 `natives/x64/animation/player/<id>/motlist/<id>_<group>.motlist.85`。

查动作名不要靠猜下标，用 `motnames` 一次列出 `index|id|name|frames|fps`：

```
"<ReExtractor>/src/ReExtractor.Cli/bin/Release/net10.0/ReExtractor.Cli.exe" --game-dir "<DMC5>" --list "<pl_players.list>" motnames "<motlist path>"
```

## 第一步：提取动画（必须走合并骨架）

```
... ReExtractor.Cli.exe --game-dir "<DMC5>" --list "<pl_players.list>" animallmerged <parts.txt> <motlist.txt> --out <dir>
```

`parts.txt` 每行一个 mesh part（body / head / hair / humanarm），`motlist.txt` 每行一个 motlist。

**不要用 `anim2glb`**。它只吃单个 part，而 body part 的骨架里不含 `Head` / `Neck_Middle`
（Dante 实测 `UNMAPPED target bones: ['root','neck_02','head']`），导出的动画头部整段不动。
CLI 源码注释已写明这一点。`animallmerged` 会合并全部 part（Dante：832 骨 / 493 别名 / 54 motion）。

## 第二步：重建 Mannequin 骨架并迁移权重

```
blender -b --python <skill_dir>/scripts/rebuild_char.py -- <Name>
```

读 `<DMC5_BUILD_DIR>/<Name>.glb`，输出 `<Name>_Mannequin.blend/.fbx`。四件事都必须成立：

**1) 左右不能反。** DMC5 的 `L_*` 在 +X，即角色**左侧**，和 Mannequin 的 `*_l` 同侧，
所以 `L_*` 直接喂 `*_l`。历史事故：按"观察者视角"写映射表，导致整条动画落在镜像骨上，
表现为"骨骼对、动画怪"。三处映射表（rebuild / retarget / gen_cloth）必须用同一份 `_flip_side`。

**2) 骨骼 roll 要对齐源骨架。** 名称与层级相同 ≠ 局部坐标轴相同（实测差 160°）。
脚本按源 rest 世界矩阵写回 `edit_bone.matrix`，输出应为 `bones aligned to source rest orientation: 54 / 54`。

**3) 权重解析必须是链条，不能查表。** 顺序：
`EXPLICIT` → `remap` → 剥辅助后缀（`_SR`/`_ST`/`_SS`/`_Glove`…，允许两层）→
`FAMILY_TO`（`FACIAL_*` / `HairCloth*` → `head`）→ **沿源骨骼层级上溯** → 最长前缀。

层级上溯是主力：DMC5 用父子关系编码了每根辅助骨跟随谁。手写辅助骨表是当初肩甲绑错骨的原因。
**上溯时每一跳都要先剥 `__partN_` 再查 `remap`**——`remap` 的 key 是剥过前缀的名字，
用原始名查会让所有 `__part2_*` 骨越过自己的祖先直接掉到 `head`。

断言 `zero-weight verts = 0`：无权重顶点会被钉在绑定姿势上并撕裂网格。

**4) 布料骨按角色生成，不能共用一张表。**

```
blender -b --python <skill_dir>/scripts/gen_cloth_bones.py -- <Role>
```

写进 `mannequin_bones.json` 的 `cloth_by_role[<Role>]`。Dante 与 Nero 的布料骨只重合 65 根：

| 差异 | 内容 |
|---|---|
| Dante 独有 | `CoatCoverCloth_*`、`CollarCloth_*`、`ShirtCollarCloth*`、`__part2_<B\|I\|L\|R\|T>_HairCloth*` |
| Nero 独有 | `L/R_SleeveCloth*`、`HoodCloth*`、`NeckCloth*`、`NeckGameCloth*`、`CoatCollorCloth*` |
| 拼写不同 | Dante `StomatchCloth`，Nero `StomachCloth` — 正则用 `St[oa]ma[ct]chCloth` |

复用 Nero 的表会让但丁的整件大衣退化成绑在 `clavicle` / `spine_05` 上，布料求解器无从下手。
判据：生成后 `probe` 一次，**带权重的布料骨数量**要接近链数（Dante 实测 156 根里 94 根有权重，
空的全是 `_start`/`_end` 标记骨）。

## 第三步：烘焙重定向动画

```
blender -b --python <skill_dir>/scripts/retarget_char.py -- "<src.glb>" "<out.fbx>" "<AnimName>" "<blend>"
```

做法是**世界空间增量**，绕开局部曲线解释问题：

```
dq = src_pose_world_q @ src_rest_q⁻¹
target_q = dq @ tgt_rest_q
```

三种必须处理的偏差，缺一个结果就是错的：

| 偏差 | 症状 | 修法 |
|---|---|---|
| 源与目标 rest 世界系不同 | 整体歪 90°，角色躺倒 | 见下 |
| `root` 不承载蹲伏位移 | 角色不随动作上下 | 用 Hip 的位置差（不是矩阵差）驱动 `root` |
| 脚悬空/陷地 | 站立高度不对 | 按脚踝高度差整体下沉 |

**世界系修正只能作用在 `rest` 上，不能作用在 `dq` 上。** `animallmerged` 的产物
**rest 是 Y-up、pose 是 Z-up**（同一瞬间：`matrix_local` 里 Hip 在 `(0,-1.11,-0.03)`，
`pose.bones[].matrix` 里在 `(0.03,0.02,1.05)`）。若对 `dq` 做共轭再乘 `shift`，
旋转是对的，但把整个 rest 向量当成了 root 偏移，角色会**下沉 1.1 m 并躺平**
（实测 bbox `z[-1.536,-0.660]`、pelvis `y=2.192`）。正确写法：

```python
_FM = R_FIX.to_matrix().to_4x4()
bone_src = {t: (a, _FM @ rest) for t, (a, rest) in bone_src.items()}
pairs    = [(s, t, a, _FM @ rest) for s, t, a, rest in pairs]
# dq 保持 pose.rot @ rest.rot^-1；shift 直接 pose - rest，不再乘 R
```

`R_FIX` 从 rest **位置**做 Kabsch 求得（不用朝向，避免 roll 污染），`> 1°` 才启用。
Nero 的单 part clip 实测 **0.00°**，完全不触发，重建后逐字不变。

## 第四步：验证（五道门禁，不接受"看起来对"）

```
blender -b --python <skill_dir>/scripts/verify_rig_anim.py -- "<src.glb>" "<out.fbx>" "<char.glb>"
```

输出同时落盘 `<DMC5_BUILD_DIR>/Saved/dmc_retarget_verify.json`（`pre_commit` 门禁的证据）。

| 门禁 | 判据 | Nero / Dante 实测 |
|---|---|---|
| 蒙皮覆盖 | `unweighted = 0`，每顶点影响骨 `≤ 8` | 0 / 0 |
| 边长拉伸 | 峰值不应显著劣化 | 11.83× / 6.35× |
| 姿态对齐 | Kabsch 残差、全局旋转漂移 | 1.58cm·1.22° / 0.03cm·0.03° |
| 时长帧率 | 与源一致 | 1.40s·60fps / 1.32s·60fps |
| 逐顶点精度 | 同网格 GT 对比 | 1.12mm / 0.46mm |

看渲染图用 `render_check.py`（全身三联：源 clip / 同网格 GT / 重定向）和
`render_wrist.py`（手腕三视图，机位按关节世界坐标对齐，两栏必然重合才可比）。

**读数的两个陷阱**：

- 逐顶点误差出现"所有骨几乎相同的数值"（如全都 1570mm）时，是**整体平移**，不是形变。
  先怀疑比较脚本的坐标系，别去改权重。
- 聚合指标会掩盖分侧差异。`max` 要结合绝对值和主导骨一起看。

## 第五步：导入 UE（2026-11-22 重写，唯一正确路径）

### 先看：全量烘焙的耗时模型（别按文件数估）

单文件耗时**正比于帧数**，不是常数。实测基线 34 帧 ≈ 20 s（其中启动读 blend 7 s、
glTF 导入 2.6 s、FBX 导出 1.1 s 是固定开销，烘焙本体约 0.26 s/帧）。

Nero 全量：**608 个 motion / 64,888 帧 / 平均 107 帧**。
于是「608 个 × 20 s」这种算法会低估一个数量级——真正的时间大头是 `basic_003`
（`pl0000_Idle_leave_Start`，**2085 帧，单文件约 9 分钟**）这类长动作。

| 模式 | 估算 | 备注 |
|---|---|---|
| 串行 | ≈ 6.5 h | 608 × 11 s 固定 + 64888 × 0.26 s |
| 3 并发 | ≈ 2.2 h | 本机 16 核 / 3 个 Blender 各约 2.5 GB，实测未 OOM |

**不要把「3 并发比单文件基线慢」误判成并发放大了开销**——先数那批文件的帧数。
曾经因为拿「7 个文件 283 s」对比「34 帧 19.8 s」得出结论说并发负优化，实际那 7 个里
含 2085 帧的长动作，折算后并发是接近线性的。

### 全量烘焙入口：`bake_all.py`

```bash
python <skill_dir>/scripts/bake_all.py \
    --glb-root <DMC5_BUILD_DIR 同级的 export/_glbanim/nero> \
    --out <DMC5_BAKED_DIR> --blend <Name>_Mannequin.blend \
    --retarget <skill_dir>/scripts/retarget_char.py \
    --blender <BLENDER_EXE> --jobs 3 [--shard i --of n] [--limit N]
```

- 输出名固定为 `pl0000_<key>_<IDX 三位>.fbx`，因为 `import_anim.py::split_stem` 就是这么解析的；
  改动它会让资产命名静默退化成 `AS_Nero<Group>_<index>`。
- 已存在且非空的 FBX 直接跳过，所以中断后原样重跑就是续跑。
- `--shard i --of n` 用 `jobs[i::n]` 交错分配，每个分片都覆盖全部 motlist，
  这样单独一个分片跑完也能证明整段链路可用。
- 状态落在 `<DMC5_BAKED_DIR 的上级>/Saved/bake_logs/`：`bake_s<i>of<n>.log` 与
  `_status.json`（`ok/skipped/failed/pending/elapsed_s`）。
- Blender 自身 stdout 是**块缓冲**，`w_*.log` 会滞后几 KB，别据此判断卡死；看 status json 的 ok 计数。

### 单位 ×100 只在导入端做一次

`retarget_char.py` **不做**任何 location 缩放。曾经有过一段
`DMC5_ANIM_TRANSLATION_SCALE`（默认 100）在 Blender 侧放大 location 的 rest 偏移，
它与导入端的 `import_uniform_scale=100` 是同一件事的两条路，同时开启就是 ×10000。
导入端那条已用 head 世界 Z = 169.33 验收，所以留导入端、删了 Blender 侧那段。
**症状是「动画比骨骼小 100 倍」时，修 `import_anim.py`，不要修 `retarget_char.py`。**

### root 骨 scale=100 的真相，以及厘米导出模式（2026-11-23 实证）

**先纠正一个常见误判**：不是「整个骨架带 100 倍缩放」，**只有 `root` 一根骨带 scale=100**，
另外 90 根全是 1。骨骼的局部位置是**米制**（`pelvis.head_local = 1.11`），root 的 100 负责把
整棵树换算到厘米。这是 UE 处理米制 FBX 的标准做法。

**导入路径不是变量**：用 `SkeletalMeshToolset.ImportFile`（Interchange，与手动 Import 对话框
同一条路）和老的 `FbxImportUI + AssetImportTask`（FbxFactory）分别导入同一个 `Dante_Mannequin.fbx`，
网格 bounds（194.39 / origin_z 98.14 / extent_x 51.29）与 91 根骨的 rest 变换**逐位相同**。
所以「换导入方式能不能修好」的答案是**不能**，别再往这条路上花时间。

要看骨骼 rest 用 `Skeleton.get_reference_pose()`，它返回 `AnimPose`（**不能** `len()`）：
```python
pose = skel.get_reference_pose()
t = pose.get_ref_bone_pose('pelvis')      # 无参数顺序问题
# 播放态用静态方法，顺序是 (anim, time, options)
pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, 0.0, unreal.AnimPoseEvaluationOptions())
t = pose.get_bone_pose('pelvis', unreal.AnimPoseSpaces.WORLD)     # 枚举是 AnimPoseSpaces（复数）
```

**要彻底消除 root scale=100，只能在导出端把数据换成厘米**，三个要素缺一不可：

| 步骤 | 做法 | 漏掉的后果 |
|---|---|---|
| ① 骨骼 rest ×100 | `edit_bone.head/tail *= 100`（**不要**用 `transform_apply`） | 骨架仍是米制 |
| ② 网格顶点 ×100 | `v.co *= 100` | Interchange 报 `nothing to import`（骨架与网格差 100 倍） |
| ③ 场景单位声明厘米 | `scene.unit_settings.scale_length = 0.01` | 导出器再补一次 ×100 → 19439 cm |

`global_scale` 必须保持 **1.0**：任何值都会在①的基础上再乘一次。
`transform_apply` 不能用：mesh 是 armature 的子对象，父子各 apply 一次会变成 ×10000。

开关已固化，**烘焙与导入必须成对选择**：

```bash
# 骨架
env DMC_EXPORT_CM=1 blender -b --python rebuild_char.py -- Dante
# 动画
python bake_all.py ... --export-cm          # 内部给子进程注入 DMC_EXPORT_CM
# 导入
DMC_IMPORT_SCALE=1                          # import_anim.py 读这个环境变量
```

实测对照（Dante，同一动作）：

| | 新（厘米导出 + 导入 scale=1） | 旧（米制 + 导入 scale=100） |
|---|---|---|
| 骨架高度 | 194.39 cm | 194.39 cm |
| **root / 全部骨骼 scale** | **1.0** | **100.0** |
| 动画首帧 pelvis Z | 107.95 cm | 108.33 cm |

世界位置一致、只有 scale 从 100 变 1，这才是干净形态（`apply_auto_fbik` 不再把 100 传给 IK goal）。
默认 `DMC_IMPORT_SCALE=100` / 不带 `DMC_EXPORT_CM` 仍然是旧的米制行为，可作为回滚点。

**但 scale=100 不只是“显示/IK goal”问题，它会让蒙皮后的网格整体下移十几厘米（脚陷进地面）。**
这是 2026-11-23 用组件级 bounds 测出来的，资产级 `get_bounds()` 完全看不出来：

| 资产 | 资产级 bounds 最低点 | **蒙皮后（组件/Actor bounds）最低点** |
|---|---|---|
| Nero（米制） | -0.08 | **-13.57** |
| Dante（米制） | +0.94 | **-12.66** |
| Vergil（米制） | +0.35 | **-20.42** |
| Dante（厘米格式） | +0.94 | **+0.94** ✓ |
| UEFN（原生 cm 资产） | -0.01 | **+0.70** ✓ |

测法（资产级看不出问题的关键就在这一步）：
```python
actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(
    unreal.SkeletalMeshActor, unreal.Vector(0, 0, 0))
comp = actor.skeletal_mesh_component
comp.set_skeletal_mesh(skm)                      # set_skeletal_mesh 之后再取 bounds
origin, extent = actor.get_actor_bounds(False)   # SkeletalMeshComponent 没有 get_bounds
```
**判据就用 `origin.z - extent.z` 是否接近 0**；米制资产会掉到 -13 ~ -20，厘米格式回到 0 附近。
所以「脚不贴地 / 陷进地面」不要往蒙皮权重、绑定姿势或物理资产上查，先量这个数。

**注意**：换格式等于换骨架 rest，现有动画资产会全部失配，必须整批重烤重导。
只重建骨架 FBX 而不重烤动画，会得到「scale=1 的骨架 + scale=100 的动画」这种更糟的组合。
重烤要输出到**新目录**：`bake_all.py` 会跳过已存在的 FBX，直接指向旧目录等于什么都没做。

### 开工自检（新 session 先跑这三条，别凭印象）

| 检查 | 怎么查 | 期望 |
|---|---|---|
| 烘焙产物齐不齐 | 数 `<DMC5_BAKED_DIR>/*.fbx` | 等于目标动作数。个位数 = 还没用 `retarget_char.py` 批量重烤，此时任何「批量导入」都是空跑 |
| 已经导到哪了 | `Saved/imported_v3.txt` 的行数 | 等于已处理数；重跑会自动跳过这些 |
| 资产单位对不对 | 抽 1 个 AnimSequence，量 0.5s 处 `head` 的 WORLD Z | 100–180。**1.x = ×100 丢了**，说明走了 Interchange 动画专用路或漏了 `import_uniform_scale` |

三条都过再动手。历史教训：跳过自检直接干，会把「1/100 的动画」和「空的 baked 目录」
各当成一次「成功」，白烧两轮。

### 一段话

导入一律走 **FbxFactory 动画专用路**，并把导入数据上的 `import_uniform_scale` 设成 **100**。
每个 FBX 只产 **1 个 AnimSequence**，名字等于 `destination_name`（没有 `_Anim` 后缀），
单位与手动 Import 逐位一致。约 2 秒/个。

### 病理：为什么以前一直错

烘焙产物是「米制数值 + 声明 `UnitScaleFactor=1.0`（厘米）」，所以**导入端必须补 ×100**。
Interchange 的动画专用路（`bImportOnlyAnimations=True`）和不设 scale 的 FbxFactory 都拿不到
这个换算，结果是 1/100 —— 人物只有 1.7 厘米高，在 Persona 里像根火柴。

同一份 `pl0000_move_000.fbx`、同一个骨架，实测：

| 路径 | 产出资产 | 名字 | head 世界 Z |
|---|---|---|---|
| 手动 Interchange 导入（参照基准） | 网格+动画+物理+N 材质 | `<name>` / `<name>_Anim` | **169.33** |
| **FbxFactory `FBXIT_ANIMATION` + scale=100** | **1 个** | **= `destination_name`** | **169.33** |
| `SkeletalMeshToolset.ImportFile`（Interchange 克隆项目管线栈） | 2 个（网格+动画） | `<name>` / `<name>_Anim` | 169.33 |
| Interchange 动画专用 = `CBADevToolset.ImportAnimationOnly` | 1 个 | `<name>` / `<name>_Anim` | 1.69 |
| FbxFactory 动画专用但 scale=1 | 1 个 | — | 1.69 |
| `only_anim=False` + `import_meshes=False` | **0 个** | — | 根本不产动画 |

四个动作逐位复现（FbxFactory+100 vs Interchange 带网格）：BR_008 152.17 / GT4_000 120.15 /
Basic_000 170.77 / Special_000 166.06。

### 正确配方（`execute_python` 内）

```python
ui = unreal.FbxImportUI()
ui.automated_import_should_detect_type = False
ui.import_mesh = False                 # 不建网格
ui.import_as_skeletal = True
ui.import_animations = True
ui.import_materials = False
ui.import_textures = False
ui.create_physics_asset = False
ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
ui.original_import_type = unreal.FBXImportType.FBXIT_ANIMATION
ui.skeleton = unreal.load_asset('/DMC_V_Assets/Mannequin/Nero/SK_Nero_Mannequin')
for holder in ('anim_sequence_import_data', 'skeletal_mesh_import_data'):
    data = ui.get_editor_property(holder)
    data.set_editor_property('convert_scene_unit', True)
    data.set_editor_property('import_uniform_scale', 100.0)

task = unreal.AssetImportTask()
task.filename = fbx
task.destination_path = folder
task.destination_name = name      # 产出就叫这个名字
task.automated = True
task.replace_existing = True
task.save = True                  # 逐资产落盘，崩溃不丢已完成部分
task.options = ui
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
```

**Python 属性名没有 `b_` 前缀**：是 `convert_scene_unit` / `import_uniform_scale`，不是
`b_convert_scene_unit`。`Content/Python/dmc_importer.py:120` 写的就是带 `b_` 的那个，
包在 try/except 里 → 一直 AttributeError 被吞，**那两行从来没生效过**。别照抄它。

### 导入期间：断点必须被「发现」，再按类型处置（2026-11-22 反复踩）

批量导入时编辑器被 Rider 断点冻住，是这个流水线最常见的「假卡死」。**目标不是绕开断点，
而是断了之后一定能发现、能判断、能续上。**

#### 为什么 agent 会卡死在这里（机制层面）

`execute_python` 是**同步**的：编辑器 game thread 在导入中途命中断点 → 整个 game thread 冻结
→ 这次 MCP 调用**永远不返回** → agent 就在那里等，等不到任何错误、也等不到超时提示。
所以「卡住」不是 agent 判断失误，而是**同步调用 + 断点**的必然结果。

**因此长批量导入不能用同步 `execute_python`，要用 tick 驱动（`import_driver.py`）**：
它注册 Slate post-tick 回调后立刻返回，每个 tick 处理一个文件，进度写
`Saved/import_driver_status.json`。这样「调用」和「执行」解耦，agent 每轮都能自由探查。

#### 发现机制（每轮轮询必须同时做两件事）

```
① 读 Saved/import_driver_status.json        # done/ok/failed 是否在动
② xdebug_get_debugger_status                # 是否 paused
```

只要 `done` 停住超过一两分钟，② 就一定已经返回 `paused`。**不要用别的信号推断**：
- 「进程活着但内存连续 20 s 一个字节都不变」→ 断点暂停的正常表现，不是死锁
- 「`mcp__ue-editor__*` 返回 `internal_error` / `fetch failed`」→ game thread 被停住，不是断连
- 「`tasklist` 里进程还在」→ 进程没死，只是被调试器冻住

唯一判据就是 `xdebug_get_debugger_status` 返回 `paused`。

#### 处置流程：先读异常码，再决定 resume 还是诊断

命中后 `xdebug_get_frame_values(sessionId, frameIndex=0)`，输出的第一行就是异常类型：

| `异常 = Exception 0x...` | 含义 | 动作 |
|---|---|---|
| `0x80000003` | `STATUS_BREAKPOINT` —— 软件断点 / `check()` 断言 | **可直接 `RESUME` 继续**。断言是引擎在报告「这条数据不符合预期」，不是本进程已损坏 |
| `0xC0000005` | `ACCESS_VIOLATION` —— 空指针 / 野指针 | **不要盲目 resume**。`xdebug_get_stack` 取栈定位，把「文件:行 + 参数」作为缺陷报告，本轮该文件跳过 |
| `0xC0000409` | `STACK_BUFFER_OVERRUN` —— 栈溢出 / `/GS` 保护 | 同上，按崩溃诊断，不要 resume |
| `0xE06D7363` | C++ 异常（`throw`） | 看栈里 `throw` 的源位置再判断 |

拿到栈后再决定：`RESUME` → 回到「发现机制」的两件事继续轮询。

**实测案例（值得记住的形状）**：停在 `InterchangeAnimSequenceFactory.cpp:632`
（`RetrieveAnimationPayloads`），异常 `0x80000003`。当前帧参数里
`AssetName = "AS_Nero_GT_Wire_Hellbound_Fly_loop"`、`RangeEnd = 0.0166`（=1 帧 / 60fps）、
`RawTrack = {PosKeys=Empty, RotKeys=Empty, ScaleKeys=Empty}` ——
一个只有 1 帧、所有骨骼轨道全空的片段，Interchange 对它断言。这是**数据边界**，`RESUME` 即可；
同一批后面还有十几个同类（Nero 全集共 16 个源帧数 0~3 的片段）。
判据在 `import_anim.py`：`source_frames(fbx) <= MIN_SOURCE_FRAMES` 的可提前识别，
`scan()` 会把它们列进 `report['too_short']` 并排除出导入队列（省掉一轮轮断言）。

#### 千万不要做的事

**不要先杀编辑器进程。** 杀掉后 Rider 会话变僵尸（`RESUME` 仍回 `running` 但进程已不存在，
`taskkill` 说「没有此任务的实例」而 `tasklist` 还列着它），现场丢失，
d2 次启动还可能踩显存残留（`Out of video memory`，见下）。可 resume 的导入只能重启重来。

#### 顺带：重启编辑器时显存会被上一个进程占着

强杀编辑器后立刻重启，常崩在 `D3D12RHI` 的 `Out of video memory trying to allocate a rendering resource`，
而此时 `nvidia-smi` 显示「空闲很多」是**假象**（被杀进程的 GPU 资源还没回收，且 `tasklist` 里
它的 PID 可能仍列着但 `GetExitCodeProcess` 已返回非 259）。处置顺序：
① 用 `OpenProcess`+`GetExitCodeProcess` 确认进程真的退出（`259` 才是活着）；
② 有存活的残留就 `taskkill /F /T /PID`；
③ 等 `nvidia-smi` 的 used 明显回落再启动。
启动必须走 **Rider 的 run configuration**（`get_run_configurations` 找 `cba_game` →
`xdebug_start_debugger_session(configurationName='cba_game')`），这样断点才在控制之下；
命令行裸启动会绕过调试器，等于把断点藏起来。

### 命名：用动作名，不用序号

规则：`AS_Nero_` + 动作名去掉角色前缀 —— `pl0000_BR_Reload` → `AS_Nero_BR_Reload`
（与已验收的那个资产严格同构）。文件夹仍按 22 个 motlist 分类（`Animations/<Group>/`）。

动作名来源：CLI `motnames <motlist 路径>`，输出 `index|motNumber|name|frames|fps`；
导出 glb / FBX 名里的 `motionNNN` 就是 index，`idNN` 是 motNumber。交叉验证：
`br` index 8 = `pl0000_BR_Reload_Auto`（154 帧 = 2.567 s）正好等于 `pl0000_br_008.fbx` 的导入时长。

生成方式：`scripts/dump_motion_names.sh`（调 CLI，逐 motlist 落 raw）
→ `scripts/parse_motion_names.py`（解析成表）→ `motion_names.json`。
**随技能走的快照放在 `scripts/motion_names_nero.json`**（22 motlist / 670 动作，换机器直接可用）；
`import_anim.py` 先找技能内快照，再找 `Saved/motion_names.json`。

两个坑：本机 Git Bash 的 `PATH` 缺 `usr/bin`（**不能用 grep / sed / sort**，只靠重定向）；
`export/motlists/nero.txt` 是 CRLF，`read` 之后必须 `path=${path%$'\r'}`，
否则 CLI 报 `Entry not found in any loaded PAK`（路径尾部带回车）。
另外 `dotnet` 从 Python `subprocess` 起会解析到旧运行时（`System.Runtime 10.0.0.0` 找不到），
所以 CLI 调用必须留在 bash 里，不能塞进 Python。

### 验收门禁（不信「导入成功」，只信数值）

导入后 load 出来查四项，任一不满足即判失败：

| 检查 | 通过值 |
|---|---|
| `get_class().get_name()` | `AnimSequence` |
| `skeleton.get_name()` | `SK_Nero_Mannequin` |
| 0.5 s 处 `head` 的 WORLD Z | **≥ 50**（正常 100–180；1.x 就是 ×100 丢了） |
| `get_play_length()` | 等于 motlist 的 `frames / fps` |

读位姿用 `AnimPoseExtensions.get_anim_pose_at_time` + `get_bone_pose(pose, 'head',
AnimPoseSpaces.WORLD)`。**不要**用 Persona 截图判断尺度 —— 相机自动取景会把结论带偏。

### 换角色复用：per-role 参数 + 两个单位陷阱（2026-11-22 Dante/Vergil 实证）

同一套脚本服务三个角色，靠环境变量切换，**不要复制脚本**：

| 环境变量 | Nero | Dante | Vergil（玩家版 pl0800） |
|---|---|---|---|
| `DMC_SOURCE_PREFIX` / `bake_all.py --prefix` | `pl0000_` | `pl0100_` | `pl0800_` |
| `DMC_ASSET_PREFIX` | `AS_Nero_` | `AS_Dante_` | `AS_Vergil_` |
| `DMC_SKEL` | `/…/Nero/SK_Nero_Mannequin` | `/…/Dante/SK_Dante_Mannequin` | `/…/Vergil/SK_Vergil_Mannequin` |
| `DMC_ANIM_ROOT` | `/…/Nero/Animations` | `/…/Dante/Animations` | `/…/Vergil/Animations` |
| `DMC_ROLE` / `DMC_STATE_TAG` | `nero` | `dante` | `vergil` |
| motlist 数 / 可烤动作 | 22 / 608 | 27 / 828 | 10 / 335 |

`DMC_STATE_TAG` 决定进度文件名（`imported_v3_<tag>.txt`）。**不给就会把另一个角色的账本覆盖掉。**

**陷阱一：骨架网格体是 ×1，动画 FBX 是 ×100。** 两者单位不同，不能用同一套导入参数：

| 资产 | `import_uniform_scale` | 结果高度 |
|---|---|---|
| `SKM_*_Mannequin`（rebuild_char.py 产出） | **1.0**（`convert_scene_unit=False`） | 194.4 / 198.5 cm ✅ |
| `AS_*`（retarget_char.py 产出） | **100.0** | 正常 |

给 SKM 加 ×100 会得到 **19439 cm（194 米）**的网格——实测踩过。验收判据是 `SKM.get_bounds().box_extent.z*2`，
Nero 194.3 / Dante 194.4 / Vergil 198.5 cm，三者应同量级。

**陷阱二：可玩 Vergil（pl0800）只有 body 一个 part。** pak 里 `pl0800_01_head` / `pl0800_03_hair`
只有材质（`.mdf2`）没有网格，所以 `animallmerged` 报 `merged parts=1 bones=364 aliases=0`
（Nero/Dante 是 832 骨 / 493 别名）。**这不影响 retarget**：364 骨里 54 个核心骨齐全，
`retarget_char.py` 报 `mapped pairs 54` + `world frame fix 0.00 deg`，可直接复用 pl0300 的
`Vergil_Mannequin.blend`（91 骨），不必为 pl0800 重建骨架。

**退化动画的判据要用关键帧数，不能用时间轴长度。** 实测有两种退化形态：
`tmax=0.001/keys=2`（Nero、Dante 那批）和 `tmax=0.0167/keys=2`（pl0800 的 `basic_008`）。
只判 `tmax<=0.002` 会漏掉后者，然后在 Interchange 里反复命中 `0x80000003` 断言。
统一判据：**`animations[0].samplers[].input` 的 accessor `count <= 2`**。

### IK Rig：链能复制，goal 和 solver 只能靠 apply_auto_fbik()

每个角色一份 `Mannequin/<Role>/Rigs/IK_<Role>_Mannequin`。与 `IK_UEFN_Mannequin` 对比后的结论：

| 项 | 说明 |
|---|---|
| retarget chains | 30 条，三骨架同构 → **可从任一现有 rig 逐条复制** |
| 链命名差异 | Nero 叫 `LeftFoot`/`RightFoot`，UEFN 叫 `LeftToe`/`RightToe`，**骨骼都是 `ball_l`/`ball_r`**，纯命名差别 |
| IK Goals | 4 个：`LeftFootIK→foot_l`、`LeftHandIK→hand_l`、`RightFootIK→foot_r`、`RightHandIK→hand_r` |
| Solver | 1 个 `Full Body IK`（`IKRigFullBodyIKSolver`，enabled） |

**读**（`IKRigController`）：

```python
ctrl = unreal.IKRigController.get_controller(rig)
ctrl.get_retarget_chains()      # 返回 BoneChain 结构体数组，不是 FName！
# start_bone / end_bone 本身又是 FBoneReference，字段名 bone_name —— 要逐层取，str() 出来是结构体 repr
ctrl.get_all_goals()            # IKGoal 数组：goal_name / bone_name
ctrl.get_num_solvers()          # int（不要 len()）
ctrl.get_solver_name(i) / get_solver_type(i) / get_solver_enabled(i)
```

**IK goal 的显示方块会因 Transform scale=100 而放大 100 倍。** 这是 viewport 里"goal 盒子巨大"的真因，
排查时最容易漏，因为所有 rig 级和 goal 级数值看起来都正常。引擎源码
`IKRigEditor/Private/RigEditor/IKRigEditMode.cpp`：

```cpp
const float Size      = IKRigAsset->GoalSize * Goal->SizeMultiplier;      // :122
const float Thickness = IKRigAsset->GoalThickness * Goal->ThicknessMultiplier;
IKRigDebugRendering::DrawWireCube(PDI, Goal->CurrentTransform, Color, Size, Thickness);  // :126
```

`DrawWireCube` 用的是 **`Goal->CurrentTransform`（含 scale）**，所以实际边长 = `GoalSize × SizeMultiplier × scale`。
`apply_auto_fbik()` 用骨骼的当前变换初始化 goal，而我们的骨架是 **glTF ×100 导入**的，于是每个 goal 都带着
`scale=(100,100,100)`：

| Rig | GoalSize | SizeMultiplier | goal scale | 实际绘制尺寸 |
|---|---|---|---|---|
| IK_UEFN（正常） | 7 | 1.0 | **1** | 7 |
| IK_Nero / IK_Dante / IK_Vergil | 7 | 1.0 | **100** | **700** |

**这三个值（GoalSize / SizeMultiplier / scale）单独看都正常，只有乘起来才暴露。** 修复：

```python
for g in ctrl.get_all_goals():
    name = str(g.get_editor_property('goal_name'))
    t = ctrl.get_goal_current_transform(name)
    t.scale3d = unreal.Vector(1.0, 1.0, 1.0)   # 注意：赋值后 s.x 会变成新值，想记录旧值要先存
    ctrl.set_goal_current_transform(name, t)
unreal.EditorAssetLibrary.save_asset(rig_path)
```

改 scale 不会移动 goal（`translation` 独立），改完应复核每个 goal 的 `loc` 仍等于对应骨骼的
`get_ref_pose_transform_of_bone()` 位置。**这个 scale 不只是显示问题**：goal 的 transform 会传给 solver，
scale 100 可能连带影响 IK 求解结果，所以必须修而不是关掉显示。

**`rotation_alpha` 决定手部会不会额外画出一个三轴旋转环。**
 `apply_auto_fbik()` 把 4 个 goal 的
`rotation_alpha` 全填成 `1.0`，而 `IK_UEFN_Mannequin` 的手部是 `0.0`：

| Goal | apply_auto_fbik 产出 | UEFN 参考值 |
|---|---|---|
| LeftFootIK / RightFootIK | 1.0 | 1.0 |
| LeftHandIK / RightHandIK | **1.0** | **0.0** |

`rotation_alpha > 0` 时编辑器会在 goal 位置绘制**旋转 gizmo（三轴彩色环）**，尺寸远大于位置 gizmo。
手部两个 goal 都设 1.0 之后，视图里就会出现覆盖半个视口的大彩环，看起来像"配置炸了"，
但 `goalSize` / `goalThickness` / `drawGoals` 三个显示属性其实与 UEFN 完全相同 —— 唯一差别就是这个 alpha。

```python
for g in ctrl.get_all_goals():
    if str(g.get_editor_property('goal_name')) in ('LeftHandIK', 'RightHandIK'):
        g.set_editor_property('rotation_alpha', 0.0)   # 直接改有效，不是结构体副本
unreal.EditorAssetLibrary.save_asset(rig_path)
```

排查这类"数据显示异常"时，先比 `goalSize`/`goalThickness`/`drawGoals`，再比每个 goal 的
`position_alpha`/`rotation_alpha`；这六个值一致就说明是相机距离或视口显示开关，不是资产问题。

**写**：只有一条路真正生效 ——

```python
ctrl.set_retarget_root('pelvis')                      # 有效
ctrl.add_retarget_chain(name, start, end, goal)        # 有效
ctrl.apply_auto_fbik()                                 # 有效：一步生成 4 个 goal + Full Body IK
```

**两个静默失败的坑**（都试过）：

- `ctrl.add_new_goal(bone, goal_name)` —— 不抛错，但 `get_all_goals()` 仍然是空，等于没建
- `ctrl.add_solver(...)` —— 传类/实例都报 `Cannot nativize 'IKRigFullBodyIKSolver...'`（参数是 InstancedStruct，
  Python 侧造不出来）；传字符串 `"Full Body IK"` 不报错但 `get_num_solvers()` 仍为 0

换句话说：**链可以手工复制，goal 和 solver 必须交给 `apply_auto_fbik()`**。它对已配置过的 rig 幂等，
先判 `get_num_solvers()==0` 再调即可。

Dante/Vergil 的 rig 一开始是空壳（0 链、`retarget_root` 为 `None`，只绑了网格体），
所以换角色时不仅要补 goal/solver，链也要从模板复制过去。

### 从零重建 IK Rig 的三个坑（2026-11-24 全量重建实测）

骨架换格式后 IK Rig 必须重建，这时模板 rig 已经不存在了。踩到三个坑：

**① 用刚删除的资产名 `create_asset` 会返回 None。**
删除后名字在 AssetRegistry 里仍有残留占用，`create_asset('IK_Nero_Mannequin', …)` 静默失败
（换成本不存在的 `IK_Nero_Test` 就成功）。做法是先建临时名再 rename：

```python
rig = at.create_asset('IK_Tmp_Nero', folder, unreal.IKRigDefinition.static_class(),
                      unreal.IKRigDefinitionFactory())
unreal.EditorAssetLibrary.save_asset(tmp_path)          # 必须先存
unreal.EditorAssetLibrary.rename_asset(tmp_path, rig_path)
```
类别参数要用 `unreal.IKRigDefinition.static_class()`。

**② 只设 `rig.set_editor_property('preview_skeletal_mesh', skm)` 不够。**
IK Rig 仍不认识骨骼，随后 `set_retarget_root('pelvis')` 直接报
`IKRigController: SetRetargetRoot: Bone does not exist: pelvis`。必须走 controller：

```python
ctrl = unreal.IKRigController.get_controller(rig)
ctrl.set_skeletal_mesh(skm)        # 只有这个能让 rig 认识骨骼
ctrl.set_retarget_root('pelvis')
```

**③ 别把 `BoneReference` 直接 `str()` 存盘。**
`str(bc.get_editor_property('start_bone'))` 得到的是 `<Struct 'BoneReference' (0x...)>`，
按这种“模板”加链会全部失败（`add_retarget_chain` 不报错但计数一直是 0）。
正确做法是 `v.get_editor_property('bone_name')`。**模板丢了就直接读 `IK_UEFN_Mannequin`
的 30 条链**——它和 DMC Mannequin 同体系，实测 30 条链的 start/end 骨骼在 91 骨里全部存在：

```
Root root→root / Spine spine_01→spine_05 / Neck neck_01→neck_02 / Head head→head
LeftLeg thigh_l→foot_l(goal LeftFootIK) / LeftArm upperarm_l→hand_l(goal LeftHandIK)
LeftToe ball_l→ball_l / RightToe ball_r→ball_r / 其余为手指与锁骨单骨链
```

重建后的验证：`len(ctrl.get_retarget_chains()) == 30`，且**重新 load 资产后再读一次**
（live controller 有缓存，新建时的计数不可信）。

### 量「脚贴地」时要摘掉物理资产

`get_actor_bounds()` 会把 `PHYS_*` 的胶囊体算进去，自动生成的胶囊体比脚底低约 5 cm，
看起来像"网格陷进地面"。判据要分开：

| 场景 | Nero | Dante | Vergil |
|---|---|---|---|
| 纯网格（临时把 `physics_asset` 设 None） | **-0.08** | **+0.94** | **+0.35** |
| 含物理胶囊体 | -4.50 | -4.71 | -5.92 |

**只有纯网格那一行才是网格质量指标**；含物理那行恒为负，不是缺陷。

### 骨架网格体之后：材质与物理资产（导入 SKM 时最容易漏的两件）

**材质**：`import_materials=False`（避免 Interchange 生成一堆垃圾材质）会让 16 个槽全部
指向 `/Engine/EngineMaterials/WorldGridMaterial`，角色显示成灰白棋盘格。材质实例其实**早就存在**，
命名规律是 `MI_<Role>_<material_slot_name>`，与 FBX 带来的槽名一一对应（Dante 16/16、Vergil 16/16
实测全中）。绑定要点：

```python
# SkeletalMesh 的 Python API **没有** set_material()；材质槽是 SkeletalMaterial 数组，
# 必须整体重写 materials 属性，且要保留原 material_slot_name（否则对不上 section）。
entry = unreal.SkeletalMaterial()
entry.set_editor_property('material_interface', mi)
entry.set_editor_property('material_slot_name', slot_name)   # slot_name 是 Name 对象，用 str() 转
skm.set_editor_property('materials', rebuilt)
```

验收判据：`WorldGridMaterial` 剩余数量必须为 0，且每个 MI 的 `texture_parameter_values`
里没有空贴图（有槽但贴图空 = 粉红）。

**物理资产**：`rebuild_char.py` 导出的 FBX **不含碰撞体**，所以导入时 `create_physics_asset=True`
什么也不产（Dante/Vergil 一度没有 PHYS，而 Nero 有）。正解只有一个：

```python
# 其余两种写法都不可用：unreal.PhysicsAssetEditingTools 不存在；
# PhysicsAssetFactory 没有 target_skeletal_mesh 属性。
sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
pa = sub.create_physics_asset(skm)          # 只接受 skeletal_mesh 一个参数
unreal.EditorAssetLibrary.rename_asset(pa.get_path_name().split('.')[0], want_path)
sub.assign_physics_asset(skm, pa)
```

生成物是每骨一个 capsule 的初版，够用但偏密，需要精细碰撞再手调。

**物理体会把 Persona 里的角色抬高 4~6 cm（不是网格问题）**：`create_physics_asset` 的胶囊体
比真实鞋底低，`SkeletalMeshComponent` 的 bounds 变成「网格 ∪ 物理体」，而 Persona/预览是
**按组件 bounds 的底边贴地**摆网格的，于是整具角色被抬起一个物理体膨出量。判据与量级：

| 角色 | 纯网格 z_min | 带物理体组件 z_min | Persona 抬起量 | Persona 显示的 Approx Size |
|---|---|---|---|---|
| Nero | -0.08 cm | -4.50 cm | **4.50 cm** | 136x70x205 |
| Dante | +0.94 cm | -4.71 cm | **4.71 cm** | 108x84x204 |
| Vergil | +0.35 cm | -5.92 cm | **5.92 cm** | **119x104x210** |

判据：Persona 右上角 `Approx Size` 的 Z 若等于「纯网格高 + 物理体膨出」而不是网格高，
就是这个问题（Vergil 实测 210.1 vs 网格 198.5）。想看贴地就把 SKM 的 `physics_asset`
临时置空再量。

**MCP 的 PhysicsAssetToolset 修不掉这个膨胀（2026-11-24 实测）**：
`PhysicsToolsets.PhysicsAssetToolset` 有 `SetCapsule/SetBox/SetSphere/RemoveBody/GetBodyShapes/
CreateFromMesh`，能读能改胶囊体，但**组件 bounds 是物理体创建时算好的缓存**，改形状不会刷新它：

| 操作 | with-physics bounds 是否变化 |
|---|---|
| 把 foot_l 的胶囊 center.z +5 | 不变（-4.50） |
| 把 foot_l 的 radius 8.83 → 4.41 | 不变（-4.50） |
| `RemoveBody("foot_l")` | 不变（-4.50） |
| `CreateFromMesh` 全新生成一份 | 一样膨胀（136.3 x 69.7 x 205.3） |

结论：**自动拟合的物理体天生就把 bounds 撑大 4~6 cm**，工具层面收不掉。当前处置是
`physics_asset = None`（资产 PHYS_*_Mannequin 保留在磁盘），Persona/关卡里网格因此与
`get_bounds()` 完全一致、不再浮空；等真正要 ragdoll 时再手作物理体并重新挂上。
挂回去只要一行：`skm.set_editor_property('physics_asset', unreal.load_asset(path))`。

**不要用「正交视图里看着浮空」判断网格是否贴地**：先量 `get_bounds()` 的 z_min，再查物理体。

### 部分 clip 的 root 被写成「骨盆静止高度」（1665 段里约 88 段，5.3%）

症状：该 clip 一放，角色整体沉到地下 ~107/111 cm（A 类），或整具骨架塌缩成一个点（B 类）。
根因在 `retarget_char.py` 写 root 的那段：

```python
shift = harm.pose.bones["Hip"].matrix.translation - hrest.translation   # ← 坐标系不一致时整条 rest 向量落进 shift
rb.matrix = Matrix.Translation(tgt_rest["root"].translation + shift) @ ...
```

而坐标系修正 `R_FIX` 是用 **rest 姿态点集做 SVD** 估出来的（`world frame fix: X deg`）。源 clip 的
rest 是 Z-up、动画曲线却是 Y-up 时，rest 本身两边一致 → SVD 判 **0.00 度** → 不修正 →
`shift` 吸收整个骨盆静止向量。烘焙日志的指纹：

```
world frame fix: 0.00 deg
  rest poses already share a world frame; no correction applied
DEBUG hip rest=[0.0, 0.0, 1.1113] pose=[0.0, -1.1113, 0.0] shift=[0.0, -1.1113, -1.1113]
```

（`shift` 的 Y 和 Z **同时**等于 `-骨盆静止高度` 就是这个 bug；Nero 1.068、Vergil 1.1113。）

全量判据只能从**源 FBX 的曲线值**或**引擎姿态采样**得出，两者结论一致：

```python
# 单段采样（endpoint 会返回退化值，采样点避开 0 和 sequence_length）
opts = unreal.AnimPoseEvaluationOptions()   # RAW/COMPRESSED/SOURCE 三种结果一致，可任选
pose = unreal.AnimPoseExtensions.get_anim_pose_at_time(anim, dur * 0.4, opts)
sole = min(pose.get_bone_pose(b, unreal.AnimPoseSpaces.WORLD).translation.z
           for b in ('foot_l', 'foot_r', 'ball_l', 'ball_r'))   # 参考位姿 foot≈11.7
```

清单产物：`Saved/dmc_anim_ground_report.md`（按 A/B/C/D 分类，逐条列出）+
`Saved/anim_ground_audit2.json`（原始采样）。

**已落地的修法（2026-11-24）**：`retarget_char.py` 在帧循环之前做一次 `POSE_FIX` 检测 ——
骨盆 rest 的主轴在 Z、而动画通道首帧的主轴在 Y 时，构造
`(x,y,z)->(x,z,-y)` 的矩阵，帧循环里**所有** `pose.bones[].matrix` 读数先左乘它，
`dq` / `shift` / foot-plant 三处全部走同一个 `_pose_matrix()` / `_pose_translation()` 包装。
只修 `shift` 不够：B 类（塌缩）是**旋转**坏，`dq` 带着 90° 帧误差会让骨架缩到 root 附近
（实测修 shift 后 sole 从 -119.62 抬到 -8.49、但 pelvis/head 仍在 0；补上旋转修正后
pelvis=111.13、foot=11.71、head=176.47，与正常 clip 差 <3 cm）。

定向重烤用 `bake_all.py --only @<名单文件>`（命中集合强制重烤，忽略「产物已存在」）。
实测命中 251 段（Nero 79 / Dante 136 / Vergil 36，判据 = 日志里 `hip rest` 主轴在 Z
且 `hip pose` 主轴在 Y），重烤 + 定向重导约 25 分钟，不必全量重来。
**副作用**：`frame range 0 0` 的单帧 clip（如 `pl0000_br_012`、`pl0000_strafe_023`）
重烤后 FBX 里没有 action，导入报 `FAIL_NO_ASSET` —— 这类源动作本身没有可烘的帧，
与修法无关，留旧资产即可。

**修复后的残留（2026-11-25 定案：保留原样，不再改）**：整段下沉 116 → 44 段，
其中 **33 段是源动画的合法根运动**，20 段是部分体 clip 的天生姿态，都不算缺陷。

「坠落/飞行族」的实证（`pl0800_damage_motion005` 源 GLB，直接读 `pose.bones[].matrix`）：

| 帧 | 0 | 6 | 16 |
|---|---|---|---|
| `Hip` Z | +0.20 m | −2.50 m | −6.80 m |
| `root` Z | 0.00 | −2.70 m | **−7.00 m** |

root 是一条直线斜坡，整具骨架骑着走 —— 烘焙只是如实复现。同族里 `Damage_Away_S_Fly`
的 sole 在三套角色上都是 **−1312.5 cm**（同一份动作复用），可用来识别这类 clip。

**处置（用户 2026-11-25 决定）**：不动这些源数据；需要时在编辑器里对这些 AnimSequence
关掉 Root Motion（`bEnableRootMotion = false`，它们当前就是 false），
或按 Montage 播放策略处理。**不要**为了「让 sole ≥ -5」去抹平它们的 root 竖直曲线 ——
那会把击飞位移一起删掉。

### 批量重定向：`use_source_path=True` 会**原地覆盖源资产**（2026-11-25 实测，险酿大祸）

`unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)` 的
`IKRetargetBatchOperationInputs.use_source_path` **不是**「在 target_path 下重建源的子目录结构」，
而是「**直接用源资产自己的路径当输出路径**」——即原地覆盖。实测：拿 2 个 Vergil 资产试探该参数，
`/DMC_V_Assets/Mannequin/Vergil/Animations/{Basic,Move}/AS_Vergil_*_001` 当场被改写成
绑 `SK_UEFN_Mannequin` 的重定向结果，原 DMC 骨架版本丢失。

恢复办法（已验证）：
1. `EditorAssetLibrary.delete_asset(p)` 删掉被污染的资产 —— **不能**直接重导，`import_anim.py`
   有骨架校验，会返回 `FAIL_SKELETON`（它拒绝把异骨架资产覆盖回去）；
2. 清掉 `Saved/imported_v3_<tag>.txt` 里对应行或换 tag；
3. 用 `import_anim.py`（`ONLY_FILES=[<该 FBX>]`、`DMC_IMPORT_SCALE=1`）从 `baked_cm_<role>` 重导。
   恢复后 `skeleton` 应回到 `SK_<Role>_Mannequin`。

**正确做法：`use_source_path=False`（默认），并按源子目录分组，逐组传不同的 `target_path`。**
例：源在 `.../Vergil/Animations/Basic` → `target_path='/DMC_V_Assets/Retargeted/Vergil/Animations/Basic'`，
这样既保留目录结构又不会碰源。

### 全量重定向到 UEFN 骨架（2026-11-25 实跑，1665/1665 通过）

前置：三套 `RTG_<Role>ToUEFN`（源 `IK_<Role>_Mannequin` → 目标 `IK_UEFN_Mannequin`）。
目标骨架是 `/Game/Characters/UEFN_Mannequin/Meshes/SK_UEFN_Mannequin`（**注意不在 `Rigs/` 下**），
93 骨 = 源 91 骨 + `VB hand_l/r_prop_01`，源是目标的真子集。

**op 栈必须逐项核对**（`get_op_controller(int)` 取控制器，注意入参是 **int 索引**，不是 op 名）：

| op | 应该是什么 | 取/设的方法 |
|---|---|---|
| Pelvis Motion | source/target 都是 `pelvis` | `get_source_pelvis_bone()` / `get_target_pelvis_bone()` |
| Root Motion | source_root / target_root 都是 `root`，target_pelvis=`pelvis` | `get_source_root_bone()` / `get_target_root_bone()` |
| FK Chains / Run IK Rig | `ik_rig_asset` = `IK_UEFN_Mannequin` | `get_settings()` |
| Remap Curves | `copy_all_source_curves=True` | `get_settings()` |

**换过 source rig 的 retargeter 必须 `run_op_initial_setup(i)` 重跑**，否则 op 内的骨名还是旧骨架的
（实测 Dante 原指 `IK_Dante`，换 rig 后 Root Motion 的 source root 仍是 `Hip` →
`validate_retargeter` 报 `could not find source root bone Hip` / `ops_that_cannot_run=(Pelvis Motion, Root Motion)`）。
重跑后自愈为 `root`→`root`。

唯一的合法告警：`Root chain too short`（`root`→`root` 链长度为 0，不参与求解）。

**实测结果（2026-11-25）**：

| 项 | 数值 |
|---|---|
| 批量产物 | 1665/1665（Nero 568 / Dante 764 / Vergil 333），**0 失败**，1357 MB |
| 落点 | `/DMC_V_Assets/Retargeted/<Role>/Animations/<源子目录>/`（保留 Basic/Move/Damage… 结构） |
| 时长 | 与源**完全一致**（最大偏差 0.00000 s） |
| `head−pelvis` 三维距离比 | 0.817 ~ 0.917（中位 0.889） |
| root 竖向跨度比 | 0.832 ~ 0.873（中位 0.839） |

比值恒定在 0.84 左右**不是 bug**：目标骨架高 165.57 cm，源 mannequin 194.4/198.5 cm，
retarget 按目标骨长重构姿态。判定阈值就按 0.80~0.95 设，别用 1.0。

**执行节奏**：每批 ≤120 条、每次 MCP 调用 ≤8 批（约 150~300 条，1 分钟级）；
按源子目录分组逐组传 `target_path`，用「目标路径是否已存在」做断点续跑。
**开工前关掉 Auto Save**：1000+ 段新资产会触发一次 autosave 风暴（逐段写
`/Temp/Autosaves/...` + 渲染缩略图），期间 MCP 一律返回
`the Unreal Editor is running a slow task`，最后几十段会被堵住十几分钟。

### 少数动作会让 retarget 真死循环（必须靠超时保护，别重烤）

`retarget_char.py` 对个别动作会卡在烘焙循环里**永不返回**：日志停在
`glTF import finished` 之后就不再前进，进程既不报错也不退出，CPU 空转。

| 已知案例 | 帧数 | 表现 |
|---|---|---|
| Nero `pl0000_gt_jabara_013` | 270 | 卡 48 分钟无输出 |
| Dante `pl0100_basic_004`（`Idle_Leave_2`） | 1030 | 600 s 超时被 kill，单独重烤 4m49s 后仍卡在导入之后 |
| Dante `pl0100_special_021` | — | 600 s 超时 |

**它是确定性的，重烤只会再卡一次**（`basic_004` 重烤复现过）。所以处置只有一条：
用 `--skip` 直接把它们排除，别指望超时慢慢兜：

```bash
bake_all.py ... --skip "pl0100_basic_004.fbx,pl0100_special_021.fbx"
```

比例很低（Nero 1/608、Dante 2/830），当作已知缺口写进最终账本即可。

判据是「日志完全不动 + 进程还活着」，与「断点暂停」的区别是后者 `xdebug_get_debugger_status`
返回 `paused`（Blender 不挂在 Rider 上，所以烘焙卡死只能用超时兜）。

**但「日志不动」不等于死循环**——先查帧数。超长动作在并行下会远超默认超时：
Nero `basic_003`（`Idle_leave_Start`）**2085 帧**，单进程理论 542 s，8 进程争抢后
600 s 必被杀；看着和死循环一模一样。判据：`motion_names_<role>.json` 里 `frames > 1500`
的一律把 `--file-timeout` 放宽到 **1800**，不要动 `--skip`。

### 多分片：用 `--shard/--of`，不要用 `--pending-shard/--pending-of`

`--pending-shard` 的切片发生在**「过滤掉已存在产物之后」**的列表上，而这个列表随磁盘状态变化。
多个分片不是同一时刻启动时，各自看到的 pending 长度不同 → 切片错位，实测日志出现
`p0of4: [6/187]` 与 `p3of4: [5/186]` **同时烤 `pl0100_basic_008`**，同时有文件两边都不管。

`--shard/--of` 切在 `discover()` 出来的**完整 jobs 列表**上，与磁盘状态无关，切分固定不重叠：

| 参数 | 切片对象 | 适合 |
|---|---|---|
| `--shard N --of M` | 完整 jobs（先切，后跳过已存在） | **多进程并行从头/续跑，一律用这个** |
| `--pending-shard N --pending-of M` | 已过滤的 pending | 只在单进程收尾、把剩余量补切时用 |

核对方法：每个分片的 `jobs` 数之和必须等于源总数
（Dante 208+208+207+207 = 830，Vergil 168+167 = 335，Nero 304+304 = 608）。
对不上就是切错了。

### 源数据边界：Nero 全量 608 → 可导入 572（2026-11-22 实测）

全量跑完的确定数字，换角色/换版本时按这个形状核对，别把缺口当失败反复重试：

| 分类 | 数量 | 判据 | 处理 |
|---|---|---|---|
| 成功导入 | **572** | 四项门禁全过 | — |
| 源动画退化 | **22** | glb 里 `animations[0].samplers[].input` 的 accessor **max = 0.001 s、count = 2** | Interchange 报 `There was nothing to import`，产不出资产。`FAIL_NO_ASSET`，不可修复 |
| 源帧数过短 | **14** | `motion_names` 的 `frames <= 3`（含 2 条 `frames=-1 / fps=0`） | `scan()` 直接排除，记入 `report['too_short']` |

**`motion_names` 的 `frames` 不可信**：这批退化片段里有报 `frames=63 / 50 / 34` 的
（如 `pl0000_Walk_Hand_loop`、`pl0000_BR_LockOff`），实际 glb 只有 2 个关键帧、跨度 0.001 s。
判断「源有没有动画」要读 glb 的 sampler 输入 accessor，不能只看那张名字表的帧数：

```python
# accessors[sampler['input']] 的 max[0] 就是时间轴末端（秒），count 是关键帧数
# 正常样本 pl0000_move_motion001: max=0.5667, count=33
# 退化样本 pl0000_move_motion027: max=0.0010, count=2
```

烘焙对这类片段是**忠实**的（2 帧进 → 2 帧出，FBX 恒为 6.05 MB），所以「FBX 明显偏小」
是源退化的可靠旁证，不是烘焙丢数据。**不要**去重烤这 22 个，重烤结果一样。

### 续跑入口（新 session 从这里开始，别重新推导）

固化在技能里的（随 git 走）：

| 文件（`<skill_dir>/scripts/`） | 作用 |
|---|---|
| `import_anim.py` | 正式导入脚本：命名映射 + 断点续跑 + 逐资产保存 + 四项自检 |
| `import_driver.py` | 每 Slate tick 处理一个文件，避免单次 `execute_python` 卡满 120 s |
| `motion_names_nero.json` | motlist index → 动作名快照（22 motlist / 670 动作），离线可用 |
| `dump_motion_names.sh` + `parse_motion_names.py` | 重生成上面那张表的工具（换游戏版本时用） |

运行时状态（不进 git，`Saved/` 下）：

| 文件 | 作用 |
|---|---|
| `Saved/imported_v3.txt` | 进度，每行一个 fbx 名；重跑自动跳过 |
| `Saved/imported_v3_report.json` | 每批的 ok / failed / remaining / elapsed |
| `Saved/import_driver_status.json` | 驱动器状态：running / done / ok / failed / current |

调用方式（`execute_python` 里）：

```python
# 单批（BATCH_LIMIT 由 DMC_BATCH_LIMIT 控制，默认 20 个 ≈ 40 s 编辑器冻结）
exec(compile(open(r'<skill_dir>/scripts/import_anim.py', encoding='utf-8').read(),
             '<path>', 'exec'))
# 全量（每 tick 一个文件，跑完自动停）
exec(compile(open(r'<skill_dir>/scripts/import_driver.py', encoding='utf-8').read(),
             '<path>', 'exec'))
```

**通道要说清，否则每次换 session 都得重新找**：编辑器里的 Python 入口是
`mcp__ue-editor__call_tool`，而 `toolset_name` 的**注册全名**是

```
editor_toolset.toolsets.python_scripting.PythonScriptingTools   tool_name=execute_python
```

- `list_toolsets` 输出 8.8 万字符、`describe_toolsets('PythonScriptingTools')` 报 not found——
  名字必须带 `editor_toolset.toolsets.python_scripting.` 前缀。
- `call_tool` 的 `tool_name` **不带** toolset 前缀（写 `execute_python`，不是
  `PythonScriptingTools.execute_python`），前缀重复会报 toolset not found。
- 参数是 `{'script': {'content': <源码>, 'language': 'Python'}}`；返回值取脚本最后一个表达式，
  `print` 只进 Output Log（用 `ConsoleToolset.LogsToolset.GetLogEntries` 读，`logCategory='LogPython'`）。
- 首次在本会话使用前调一次同 toolset 的 `read_me`。
- `unreal` 已预导入；禁 `time.sleep` / `subprocess.run` 等阻塞调用，长循环用 `await asyncio.sleep(0)` 让出。
- 每次调用处理 `DMC_BATCH_LIMIT` 个文件，全量靠反复调用推进——**不要指望一次调完 600 个**，
  编辑器在整个调用期间是冻结的。

`mcp__rider__ue_execute_python` 只用于**只读**对照；写入类编辑器操作一律走 `ue-editor`（见根技能）。

路径来源（换机器不用改代码）：

| 变量 | 必要性 | 说明 |
|---|---|---|
| `DMC5_BAKED_DIR` | **必需** | FBX 目录；未设置时脚本抛错并提示「向用户确认」，不会静默用某个盘上的旧路径 |
| `DMC_SKEL` | 可选 | 默认 `/DMC_V_Assets/Mannequin/Nero/SK_Nero_Mannequin`（UE 资产路径，跨机器稳定） |
| `DMC_ANIM_ROOT` | 可选 | 默认 `/DMC_V_Assets/Mannequin/Nero/Animations` |

运行时状态写到 **项目自身** 的 `Saved/`（`unreal.Paths.project_saved_dir()` 解析），
不写死项目绝对路径，所以项目挪盘也能用。

历史脚本 `Saved/dmc_import_anim_v2.py` 已**废弃**（Interchange 带网格 → 删网格 → 改名，慢且脏），
`Saved/dmc_import_anim_v3.py` 是它的后继，已迁入技能改名为 `scripts/import_anim.py`。

### 前置条件：FBX 必须来自正确流水线

`<DMC5_BAKED_DIR>/` 里只应有 `retarget_char.py` 的产物。
`retarget2/baked/` 那批是 330 骨错误流水线的产物，**已删除**；拿它导入会让整个骨架拧 90°
（静态正常、一播就腿成细棍）。要导入前先数文件数，和预期动作数对不上就先重烤。

## 已证伪（全部实测过，别再来一遍）

| 做法 | 为什么不行 |
|---|---|
| **Twist 权重分摊**（`lowerarm_*` 权重拆给 `lowerarm_twist_01/02` + 烘 1/3、2/3 曲线） | 纯扭转 55° 单测确实变干净，但真实片段腕部是 43° 弯曲 + 37° 扭转叠加，绕前臂轴滚转会把弯曲的横截面扫成锥面。frame 43 实测：`edges>3x` 50→76、峰值 11.83×→15.96×、`hand_l` 0.32→5.99mm。**单姿态 A/B 通过 ≠ 全片段通过。** |
| 位置性重刷右手腕权重 | 三次尝试（腕带、ramp、分层）全部失败。源里那圈折痕来自 RE Engine 运行时驱动的 `_ST`/`_SR` 辅助骨，片段里根本没有它们的曲线，位置性重刷复现不出来 |
| 右手腕加密细分 | 折痕不是顶点密度问题，细分只改变了它的形状 |
| `anim2glb` 导单 part 动画 | body part 骨架不含 `Head`/`Neck_Middle`，头部整段不动 |
| 坐标系修正加在 `dq` 上 | 角色下沉 1.1m 并躺平（见第三步） |
| 让多个角色共用一张布料骨表 | 但丁大衣链全丢，退化成绑躯干 |
| 用四元数 swing-twist 分解做诊断 | 大摆角下失真（把 upper arm 报成 141° 的"roll"）。要量 roll 就用几何法：把骨骼 X 轴投影到垂直于肢体轴的平面取夹角 |

## 复用清单（换 Vergil / 新角色时）

- [ ] `motnames` 确认动作名与帧数，别按下标猜
- [ ] `parts.txt` 列全该角色的 part（Vergil 无 humanarm）
- [ ] `animallmerged` 而非 `anim2glb`，确认输出 `mapped pairs 54` / `UNMAPPED` 为空
- [ ] `gen_cloth_bones.py -- <Role>` 生成专属布料骨，`cloth_by_role` 里能看到
- [ ] `rebuild_char.py` 输出 `bones aligned 54/54`、`zero-weight verts 0`
- [ ] `retarget_char.py` 打印的 `world frame fix` 与角色实际朝向一致（Nero 0°，Dante 90°）
- [ ] `verify_rig_anim.py` 五项全绿，且报告落盘
- [ ] 渲染对比：GT 与重定向两栏必须高度重合；不重合先查坐标系再查权重
- [ ] UE 导入 `Max Bones Per Vertex = 8`
