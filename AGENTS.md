# cba_game

UE 5.9 Lyra-style 篮球游戏。C++ 主项目 + 插件化框架层 + GameFeature 内容层。

## 这份文件怎么用

用户说"做 X"时，在下面找到 X，读它的 `Docs/AGENTS.md`（那里有子主题与源码结构），需要更深再往下钻。

**每层只给一句话 + 指针，细节不在这一层堆。** 缺的内容按被问到的顺序补，不要一次铺满。

## 分层

| 层 | 位置 | 数量 | 作用 |
|---|---|---|---|
| 项目基础 | `Source/cba_game/` | 1 | 项目自有 C++：Pawn、Movement、GameMode、UI 策略、Player |
| 框架插件 | `Plugins/<X>/` | 14 | 可复用机制（Lyra 提取 + 自研） |
| 内容插件 | `Plugins/<X>/` | 2 | 纯资产，无模块 |
| GameFeature | `Plugins/GameFeatures/<X>/` | 3 | 可热插拔的游戏内容 |

## 框架插件

| 插件 | 一句话 | 入口 |
|---|---|---|
| **AssemblyAbilityFramework** | 数据驱动技能系统：GAS + DataRegistry，一行一技能，Fragment 组合执行策略 | [Docs](Plugins/AssemblyAbilityFramework/Docs/AGENTS.md) |
| **ExperienceFramework** | Experience / GameMode 框架（Lyra 架构提取） | [Docs](Plugins/ExperienceFramework/Docs/AGENTS.md) |
| **SettingsFramework** | MVVM 驱动的设置系统，零项目依赖 | [Docs](Plugins/SettingsFramework/Docs/AGENTS.md) |
| **InteractionFramework** | 交互查询 / 目标 / 选项框架 | [Docs](Plugins/InteractionFramework/Docs/AGENTS.md) |
| **InventoryFramework** | 物品定义 / 实例 / 复制容器框架 | [Docs](Plugins/InventoryFramework/Docs/AGENTS.md) |
| **PickupFramework** | 世界拾取层，连接 Interaction 与 Inventory | [Docs](Plugins/PickupFramework/Docs/AGENTS.md) |
| **IndicatorSystem** | 屏幕空间 HUD 指示器（追踪 Actor） | [Docs](Plugins/IndicatorSystem/Docs/AGENTS.md) |
| **GameplayTagStack** | 可复制、可叠加的 GameplayTag 容器 | [Docs](Plugins/GameplayTagStack/Docs/AGENTS.md) |
| **UIExtension** | 以模块化方式扩展 UI 元素的子系统 | [Docs](Plugins/UIExtension/Docs/AGENTS.md) |
| **CommonGame** | 依赖 Common 系列插件的通用游戏类 | [Docs](Plugins/CommonGame/Docs/AGENTS.md) |
| **CommonUser** | 在线 / 平台操作的玩法代码与蓝图封装 | [Docs](Plugins/CommonUser/Docs/AGENTS.md) |
| **ModularGameplayActors** | 配合 ModularGameplay 的基类 | [Docs](Plugins/ModularGameplayActors/Docs/AGENTS.md) |
| **ALS** | Advanced Locomotion System 重构版（第三方，C++ 迁移） | [Docs](Plugins/ALS/Docs/AGENTS.md) |
| **AsyncMixin** | 异步操作（加载等）的 C++ 工具类 | [Docs](Plugins/AsyncMixin/Docs/AGENTS.md) |

## 内容插件

| 插件 | 一句话 | 入口 |
|---|---|---|
| **DMC_V_Assets** | 鬼泣5 解包资产：Nero / Dante / Vergil 骨架、动画、材质、武器 | [Docs](Plugins/DMC_V_Assets/Docs/AGENTS.md) |
| **QuSha** | 《驱煞》课程资产：场景、特效、敌人、蓝图 | [Docs](Plugins/QuSha/Docs/AGENTS.md) |

## GameFeature

| 插件 | 一句话 | 入口 |
|---|---|---|
| **GF_ActionGameTest** | 动作游戏测试内容（Pawn / Camera / PawnMover 蓝图） | [Docs](Plugins/GameFeatures/GF_ActionGameTest/Docs/AGENTS.md) |
| **GFTests** | GameFeature 机制验证样例 | [Docs](Plugins/GameFeatures/GFTests/Docs/AGENTS.md) |
| **GF_pcg_test** | PCG 程序化生成测试 | [Docs](Plugins/GameFeatures/GF_pcg_test/Docs/AGENTS.md) |

## 项目基础

| 模块 | 一句话 | 入口 |
|---|---|---|
| `Source/cba_game` | 项目自有：Pawn 基类、Mover 移动、GameMode/GameState、GameUIPolicy、Player | [Docs](Source/cba_game/Docs/AGENTS.md) |
| `Source/cba_gameEditor` | 编辑器扩展：动画相曲线烘焙、Dev Toolset | [Docs](Source/cba_gameEditor/Docs/AGENTS.md) |

## 三条硬事实（认知层，不是门禁）

1. **DMC 骨架不可再生**：三个 Skeleton 视为固定资产，换网格只换 mesh 并显式传 `skeleton=<现有骨架>`；重建骨架会让 1,777 段动画断绑。
2. **编辑器启停纪律**：改完 C++ 必须先停编辑器再启动，禁止 Live Coding（类重载会让组件/接口状态异常）。
3. **版本控制分工**：代码（`Source/`、`Plugins/**/Source`、`Config/`、`specs/`、`docs/`）双管于 git + Perforce；资产（`Content/`、`Plugins/**/Content`）只在 Perforce。改代码后两边各提交一次。

## 其他入口

- 需求文档：`specs/<id>.md`（21 个，按主题命名）
- 历史决策与踩坑：`.workbuddy/memory/YYYY-MM-DD.md`、`.workbuddy/MEMORY.md`
- 机制设计史（已停用的 harness）：`harness/README.md`、`harness/decisions.md`
