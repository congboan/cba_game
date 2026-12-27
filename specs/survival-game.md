---
status: draft
created: "2026-12-26"
active: true
focus: true
---

# 据点生存 · 合作生存（Stronghold Survival）

## 做什么

在 cba_game 内以 GameFeature 落地「据点生存」类合作生存玩法（以塔防生存类玩法为参照，不搬其资产与脚本）：

- **核心循环**：准备期砍树/采金 → 造墙、箭塔、伐木场、成长塔 → 波次怪进攻基地核心 → 塔/玩家反击 → 结算。
- **人数**：1–4 人联机；主机模式见下「总框架」。
- **首版资产**：白盒占位（引擎基础体 + 占位材质）。

### 总框架（2026-12-26 敲定，不再默认重开）

| 项 | 决定 |
|---|---|
| 主机模式 | **LS 与 DS 都支持**。权威只在服务器，玩法代码一套（不写只对房主成立的捷径）；新增 `cba_gameServer` 目标 |
| 会话 / 大厅 | 接 `CommonUser` 的 `UCommonSessionSubsystem`；**FrontEnd 地图一图两态**：未开房 = 主菜单，建/入会话后 = Lobby 房间（可加入、看到彼此、准备） |
| 局外 / 局内 | **两个 Experience + 两张图**，切局走 `ServerTravel`；结算挂在 Match Experience 末阶段，确认后 `ServerTravel` 回 FrontEnd |
| 存档 | **按人**（个人档案）；**A 起步**（客户端本地 `SaveGame`，服务器下发结算收益）+ 接口按 **C** 留（账号云端可替换） |
| 界面 / 输入 | 只在有本地玩家的进程创建；DS 下 `IsDedicatedServerInstance()` 跳过 |
| 验收矩阵 | 两种 PIE 模式都跑：Listen Server（主机 + 非房主客户端）、Run Dedicated Server + 2 客户端 |
| 机制归属 | 暂不锁定；制作中按「是否跨地图复用」决定放 `GF_Survival` 还是新建 Framework 插件 |

### 技术基座（对照 2026-12-20 重构后的现状）

- **技能 / 效果**：GAS + AAF 重构版。GA 继承 `UGA_AssemblyBase`（工程侧 `UCBAGameplayAbility`，带 `ActivationGroup`），
  技能定义 = GA 类本身（C++ / 蓝图 / AngelScript 子类），**没有技能数据行 / DataRegistry / Fragment / 执行策略对象**。
- **事件路由**：`UGETriggerComponent_Assembly` 挂在载体 GE 上（`StaticTriggers` Event→Event、`StaticEffectRoutes` GE→Event），
  `UGA_AssemblyEventRouter::EnsureOnASC` 在 ASC 上拉起 Router；链上下文 `FAssemblyChainContext` 随 GameplayEvent 传递。
- **输入**：`UCBAAbilitySet` 按 `InputTag_WithValue` 分流入 `DynamicAbilityTriggers`（带值）或 `DynamicSpecSourceTags`（按钮）；
  带值输入用 `UCBAGameplayAbility_EventRoutedInput` 子类承接。
- **体验 / 流程**：ExperienceFramework（`ExperienceDefinition` + `ExperienceGameFeatureAction_*`）；GameFeature 由 Experience 激活。
- **交互 / UI / 相机**：InteractionFramework（采集/建造交互点）、CommonUI + UIExtension + MVVM、GameplayCameras（项目既定选型）。

### 玩家控制（2026-12-26 敲定）

- 俯视镜头（可旋转 / 缩放），右键点地移动；输入全部转 GA：`Input → InputTag → ASC → GA` 就是命令层，不另设命令对象 / 队列。
- 受控对象统一为 `ACBACommandPawn`：**ASC 在 PlayerState 上（Lyra 模型）**，CommandPawn 不自持 ASC；
  `UGameplayCameraComponent` 挂在 CommandPawn 上，GA 只改相机变量（不写相机 C++）。
- `PDA_Survival->AbilitySets` = 共享控制集 `AS_Control`（`GA_Select_AS` / `GA_ContextCommand_AS` / 相机 GA），
  由 `CBAPlayerState::SetPawnData` 授予 PlayerState ASC。详见 [command-pawn.md](command-pawn.md)。

### 里程碑（首版垂直切片）

| 阶段 | 内容 | 出口条件 |
|---|---|---|
| M0 立项 | 本 spec + `GF_Survival` 插件骨架 + GameFeatureData + `Experience_Survival` + 白盒关卡 | 能进入 Survival Experience |
| M1 采集 | 树/矿 + 砍伐/采金（交互 + AAF GA + GE）+ 资源组件（PlayerState）+ HUD | 砍树 → 木头在客户端 HUD 同步 |
| M2 建造/防御 | 建造模式 + 墙/箭塔 + 怪物 + 1 波 | 造塔、守 1 波、进入结算 |
| M3 联机 | LS（主机+1 客户端）与 DS（Run Dedicated Server + 2 客户端）双模式验证 | 两种 PIE 都过：放置校验 / 资源 / 波次 / 伤害全走服务器 |
| M4 内容化 | 波次表 / 升级树 / BOSS / 结算 / 存档 | 一局完整闭环 |

### 局内系统与落点（待重新讨论）

> 2026-12-26 标注：下表是首轮提案，**待「局内细节」逐项重新讨论后替换**，当前仅存档。

| 系统 | 关键类 / 资产 | 落点 |
|---|---|---|
| 流程 / 阶段 | `Experience_Survival` + GameState 复制（阶段 / 波次 / 倒计时） | GF_Survival |
| 波次导演 | `USurvivalDirectorSubsystem`（WorldSubsystem，仅服务器）+ `UWaveTableDataAsset` | GF_Survival |
| 资源经济 | `USurvivalEconomyComponent`（挂 PlayerState）+ `FResourceCost` | GF_Survival |
| 采集物 | `AHarvestableActor` + `UHarvestableComponent` + InteractionFramework 交互点 | GF_Survival |
| 采集能力 | `GA_Harvest` / `GA_Mine`（`UCBAGameplayAbility` 子类）+ GE 加资源 | GF + AAF |
| 建造 | 建造组件 + `ABuildableActorBase` + `UBuildingDef` | GF_Survival |
| 建筑 | 墙 / 箭塔（AAF 攻击 GA）/ 伐木场 / 成长塔（DataAsset 驱动等级） | GF + AAF |
| 怪物 | `ASurvivalEnemyPawn` + AIController（导航到墙/塔/核心）+ 攻击 GA | GF + AAF |
| 生命 / 伤害 | `USurvivalHealthAttributeSet`（上限/当前/护甲）+ GE 伤害结算 | GF + GAS |
| HUD | 资源条、波次倒计时、血条、建造 / 升级面板（CommonUI + UIExtension + MVVM） | GF |
| 相机 | GameplayCameras | GF |
| 存档 | 个人档案：客户端本地 `SaveGame`（A 起步，接口按 C 留）；结算收益由服务器下发 | 待定 |

## 不做什么（边界）

- 不搬第三方地图的资产或脚本（只做玩法参照）
- 不改 `Plugins/AssemblyAbilityFramework/**` 与其它框架插件源码（若发现阻断缺陷另开 spec）
- 不做 PvP、专用服务器部署运维、移动端
- 首版不接正式美术资源

## 涉及工作流

- 无

## 验收标准（机器可判优先）

- [ ] `Plugins/GameFeatures/GF_Survival/GF_Survival.uplugin` 存在，模块 `GF_SurvivalRuntime` 编译 0 error（Editor 目标）
- [ ] `Source/cba_gameServer.Target.cs` 存在，Server 目标可编译
- [ ] `Content/GF_Survival.uasset`（GameFeatureData）与 `Content/Experiences/Experience_Survival` 存在
- [ ] 局外链路：FrontEnd 一图两态（主菜单 / Lobby）；Lobby 全员就绪后 `ServerTravel` 进 Match Experience
- [ ] M0：进入 Survival Experience 后白盒关卡加载成功，玩家可移动
- [ ] M1：服务器砍树后，客户端 HUD 木头数同步变化
- [ ] M3：Listen Server（主机 + 1 客户端）与 Run Dedicated Server（服务器 + 2 客户端）两种 PIE 下，建造校验 / 资源 / 波次状态一致
- [ ] 改动不越出爆炸半径（逐项列明外围改动）

## 爆炸半径

- 允许改动：`Plugins/GameFeatures/GF_Survival/**`、`specs/survival-game.md`、新增 `Source/cba_gameServer.Target.cs`
- 可能的外围改动（逐项在提交说明里写明）：`cba_game.uproject`（启用 GF_Survival）、`Config/DefaultGame.ini`（Experience / 资产扫描注册）、`Config/DefaultEngine.ini`、`Source/cba_game/**`（全局宿主 / 会话 / FrontEnd 接线，逐文件列出）
- 禁止改动：`Plugins/AssemblyAbilityFramework/**`、其它框架插件源码

## 待核对（开工前逐项确认，确认前不写对应代码）

1. **组件注入路径**：ExperienceFramework 现成 GameFeatureAction 仅见 AddAbilities / AddWidgets / AddInputContextMapping / AddGameplayCuePath / SplitscreenConfig，
   没有 AddComponents —— PlayerState 上的资源组件、Pawn 上的生存组件如何挂载要定（用引擎 GameFeatures 的 `UGameFeatureAction_AddComponents`，还是另立项）。
2. **EventRouter 接线**：工程里 `EnsureOnASC` 目前唯一调用方是 `CBAInventoryAbilityBridgeSubsystem`；玩法内要路由 GE→Event 的 ASC（怪、塔、玩家）需自行确保 Router 在运行。
3. **伤害结算归属**：GAS 原生 AttributeSet+Execution 还是在 GE 的 AssetTags 上叠加 AAF 效果路由，二选一后写死进方案。

## 开放问题

1. 插件名：`GF_StrongholdSurvival`（已定，2026-12-26）
2. 资源归属：个人资源 + 共享基地/波次（提案）还是全队共享账本？
3. 视角：**俯视（可旋转 / 缩放），右键点地移动**（已定，2026-12-26；见 [command-pawn.md](command-pawn.md)）
4. 白盒规模：64m×64m 平地 + 1 核心 + 4 出怪口（提案）？
