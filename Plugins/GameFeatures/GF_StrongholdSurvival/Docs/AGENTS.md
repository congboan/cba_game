# GF_StrongholdSurvival

据点生存（Stronghold Survival）Match 侧内容：采集资源 → 建造/升级防线 → 抗波次守核心。

路径：`Plugins/GameFeatures/GF_StrongholdSurvival`
性质：content-only GameFeature（无 C++ 模块；玩法逻辑走 AngelScript，`Script/` 根由 Angelscript 插件对已启用插件自动扫描）

框架决定（LS+DS、局内/局外两 Experience、Lobby、存档按人）见 `specs/survival-game.md` 的「总框架」。

## Content（骨架）

| 资产 | 用途 |
|---|---|
| `GF_StrongholdSurvival.uasset` | GameFeatureData |
| `Experiences/B_Experience_StrongholdSurvival` | Match Experience（PawnClass → `B_CommandPawn`，InputConfig → `DA_InputConfig_Survival`） |
| `Maps/L_Stronghold_Whitebox` | 白盒地图（地面 / 核心位 / 出怪口） |
| `Pawns/B_CommandPawn` | `ACBACommandPawn` 蓝图子类（不可见指挥壳；`bReplicateMovement=false`；挂 `UGameplayCameraComponent` → `CA_SurvivalCamera`、`CBASelectionComponent` 选中名单、`CBAPawnComponent_Hero` 输入） |
| `Abilities/AS_Control` | 控制能力集：`GA_Select_AS`（InputTag.Select；LocalOnly；左键点选 + 拖拽框选，写 `UCBASelectionComponent`）/ `GA_ContextCommand_AS`（InputTag.ContextAction；LocalPredicted，继承 `UCBAGameplayAbility_Command`；右键读选区 + 拾取 → `IssueCommand` 走 GAS TargetData RPC）/ `GA_CameraZoom` / `GA_CameraEdgeScroll`（AS 脚本在项目层 `Script/Gameplay/{Control,Camera,AbilityTask}/*_AS.as`；边缘推屏用 `AbilityTask_Tick_AS` 转发 tick）。命令链路见 `specs/command-pawn.md` |
| `Camera/` | `VC_SurvivalCamera`（`CV_BoomOffset`）、`CR_SurvivalFollow`、`CST_SurvivalCamera`、`CA_SurvivalCamera` |
| `Input/` | `IMC_Survival` / `DA_InputConfig_Survival` / `IA_Select`（左键→InputTag.Select）/ `IA_ContextAction`（右键→InputTag.ContextAction）/ `IA_CameraZoom` |

> 本 GF 暂无自己的 `Script/`：当前控制能力是项目层通用 AS（`Script/Gameplay/...`）。以后据点玩法专属脚本放 `Plugins/GameFeatures/GF_StrongholdSurvival/Script/Stronghold/<域>/`（加 `_AS` 后缀），模块名前缀 `Stronghold`。
>
> 细节见 `specs/command-pawn.md`。

## 子主题（按被问到的顺序补）

- [ ] 待补
