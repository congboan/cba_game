---
status: confirmed
created: "2026-10-28"
---

# DMC5 Nero Motion Matching Locomotion 栈

## 做什么

为 Nero 建立一条可玩的 Motion Matching locomotion 管线：Mover 驱动移动 →
`UMoverTrajectoryPredictor` 产出轨迹 → `FAnimNode_MotionMatching` 在
`PSD_Nero_Move` 中匹配 → `ABP_Nero` 输出姿态。只覆盖**非锁定 locomotion**
（idle / walk / run / start / stop / turn）；锁定 strafe 与战斗招式不在本轮。

## 已实测事实（勿重复推导）

| 项 | 值 | 来源 |
|---|---|---|
| 引擎 | UE 5.9 源码构建，路径由 `resolve_engine.py` 解析 | `cba_game.uproject` GUID |
| 动画总量 | 1777 段（Dante 830 / Nero 606 / Vergil 341），60fps | `specs/dmc-v-import.md` |
| Nero locomotion 候选 | `pl0000_move` 66 段、`pl0000_strafe` 若干 | `AssetTools.find_assets` |
| `bEnableRootMotion` | **false**（抽样 motion000 / motion011） | `ObjectTools.get_properties` |
| 单段时长 | motion000 = 1.05s，motion011 = 0.567s | 同上 |
| 动画语义名 | **已丢失**：UE 内只有 `motionNNN__idNNNN`；源 motlist 随 extracted 目录删除，`pl_nero.list` 仅剩 15 条 `.mot` 引用 | 源清单扫描 |
| 插件状态 | `PoseSearch` / `MotionTrajectory` 均 `EnabledByDefault: false`，未在 uproject 启用 | uplugin 文件 |
| Mover 集成 | `UMoverTrajectoryPredictor` 实现 `IPoseSearchTrajectoryPredictorInterface`，`Setup(UMoverComponent*)` 为 BlueprintCallable | `MoverPoseSearchTrajectoryPredictor.h:19,26` |
| 轨迹来源 | History Collector 的 `bGenerateTrajectory` → `FPoseHistory::GenerateTrajectory` → `PoseSearchTrajectoryLibrary` → predictor | `AnimNode_PoseSearchHistoryCollector.cpp:28,117-126` |
| MM 节点 | `FAnimNode_MotionMatching`（继承 `FAnimNode_BlendStack_Standalone`，**无 Trajectory 引脚**）；`Database` 可被 `SetDatabaseToSearch` 运行时覆盖 | `AnimNode_MotionMatching.h:18,24,111` |
| Schema 默认值 | `SampleRate = 30`、`DataPreprocessor = Normalize`、`NumberOfPermutations = 1` | `PoseSearchSchema.h:73,91,100` |
| 项目角色代码 | **零**：`Source/cba_game` 只有 UI / GameInstance | 目录扫描 |

## 关键判断

1. **动画无语义名**是既成事实，但 `pl0000_move` 整组语义明确（RE Engine 的 motion list
   即「移动」组），因此**整组入池**，不做逐段人工分类。MM 的价值就在于从片段池里自选。
2. **root 骨是否有位移未确认**，这是全方案的命门：若移动动画是纯 in-place，
   `Trajectory` / `Velocity` 通道全零，MM 无法区分走与跑。判定手段放在阶段 2，
   用 PoseSearch 数据库的 trajectory 预览直接看曲线，不做额外探测。
3. **`bEnableRootMotion=false` 对 MM 不是问题**：位移由 Mover 驱动，动画应保持
   in-place，二者不冲突；反而若开 root motion 会双重位移。
4. MM 节点没有 trajectory 引脚，轨迹必须由 History Collector 节点生成，predictor
   需在 AnimInstance 初始化时 `Setup(MoverComponent)` —— 因此**需要一个 C++ 的
   `UAnimInstance` 基类**。

## 阶段与验收

### 阶段 0：前置（只读）
- [ ] 记录 Nero Skeleton 骨骼数与关键骨名（用于 Schema 采样集）
- [ ] 记录 `pl0000_move` 66 段的时长分布

### 阶段 1：插件与 Schema
- [ ] `cba_game.uproject` 显式启用 `PoseSearch`、`MotionTrajectory`
- [ ] 编辑器重启后 `PoseSearchSchema` 资产类型可用
- [ ] 产出 `PSS_Nero`：含 Pose 通道（采样骨集）、Trajectory 通道、Velocity 通道

### 阶段 2：数据库与性命判定
- [ ] 产出 `PSD_Nero_Move`，Animations 覆盖 move 组 66 段
- [ ] **trajectory 预览曲线非零**；若全零则本 spec 暂停并回报，不得强行继续
- [ ] 在数据库预览场景里回放，能看出 idle / 走 / 跑的速度区分

### 阶段 3：可玩 Pawn
- [ ] Pawn 使用 `UMoverComponent`
- [ ] `UMoverTrajectoryPredictor` 在 AnimInstance 初始化时完成 Setup
- [ ] 输入 → 期望速度/朝向，PIE 可走

### 阶段 4：AnimBP
- [ ] `ABP_Nero` 含 History Collector（`bGenerateTrajectory=true`）+ MotionMatching 节点
- [ ] 上下半身分层：`Layered blend per bone`，spine 以上留给 Montage
- [ ] PIE 中不出现滑步 / 姿态跳变

### 阶段 5：与 AAF 对接（本轮只验证可行性）
- [ ] 一条测试 Montage 能在 MM 之上播放且下半身不断

- [ ] 全程 `build_editor.py` 0 error（若引入 C++）

## 不做什么（边界）

- 不重建 Skeleton / SkeletalMesh / PhysicsAsset，不改任何动画的骨骼与权重
- 不改 Dante / Vergil 的任何资产
- 不重导动画（源 extracted 已删，物理上也不可能）
- 不做锁定 strafe 库、不做攻击/闪避的 MM 集成
- 不引入 AnimNext / MoverAnimNext 路线的 Motion Matching
- 不引入 Chooser 做复杂决策（本轮只需一套 DB）

## 开放问题（进入 build 前须关闭）

- 阶段 2 若发现 trajectory 全零，是改造动画（加 root 位移曲线）还是退回 BlendSpace？
  —— 届时以实测数据回报，由人决定，不自行降级。
