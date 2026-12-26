---
name: cba_game
description: cba_game 项目根技能。工具选路（MCP 优先）、MCP 工具集能力、编辑器启停纪律与踩坑；工作上下文用 AGENTS.md 的分层表定位。
---

# cba_game

UE5 Lyra-style basketball game project.

## 工作上下文入口

用户说到哪个插件 / 模块 / 目录，从根 `AGENTS.md` 的分层表找到对应 `Docs/AGENTS.md` 往下读，
到能回答问题的粒度就停（develop 落到具体文件，understand 停在能解释问题的层）。
历史决策与踩坑在 `.workbuddy/memory/`。

（原分层索引 `.workbuddy/index/root.md` 与生成器 `harness/scripts/index_builder.py` 已随
2026-12-13 治理层移除，不再存在。）

## 命令行执行习惯

1. **一次一条命令**，不写 `cd ... && ...`、`cmd; cmd`、`cmd | head`、`cmd 2>&1` 这类复合形式（用户要求，便于 harness 词法化）。
2. **绝对路径**：python 解释器、脚本、文件路径都写绝对路径，不依赖 `cwd` / PATH。
3. **要看完整输出**就直接执行，不加 `| head` 截断。
4. python 用 `C:/Users/congb/.workbuddy/binaries/python/envs/default/Scripts/python.exe`（带 PyYAML）；裸 `python` 缺 PyYAML。

## .workbuddy 工作区保护（2026-08-07 事故教训）

- `.workbuddy/`（memory/skills）在 git add/commit 后曾整体消失，靠 `git restore` 救回，根因已确认：用户误删（2026-08-13 用户确认），非 junction 问题。
- **禁止**对 `.workbuddy/` 执行破坏性 git 操作：`git clean`、`git checkout -- .workbuddy`（除非明确要恢复）、`git reset --hard` 等；优先用 `git restore <具体文件>` 精确恢复。
- 涉及 `.workbuddy/` 的 `git add -A` / commit 前，先 `git status --short` 审查改动清单，确认没有意外删除/替换。
- **`git status` 只显示文件名**：`git add <目录>` 前必须 `git diff` 确认 hunk 归属。
  否则会连同他人未提交改动一起提交（2026-09-10 亲历：另一会话的 stdin 修复被卷进提交）。
- 若 root skill 再次 missing：`git ls-files .workbuddy/` 确认索引完整 → `git restore .workbuddy/` 恢复 → `git status --short` 确认干净。

## 编辑器启动验证

编译 / 启动编辑器统一走 `rider` MCP（步骤见 `rider` skill「标准闭环」）：

1. 关编辑器：`mcp__rider__xdebug_control_session(action=STOP, sessionId=…)`
2. 编译 + 启动：`mcp__rider__xdebug_start_debugger_session(configurationName="cba_game", timeout=600000, graceWaitMs=3000)`
3. 判活看 `Saved/Logs/cba_game.log` 是否持续增长（不是看 exe 出现）

- `harness/scripts/build_editor.py` / `launch_editor.py` 已随治理层移除，不再存在，不要调。
- 在 Bash 里直接跑 UBT 会被沙箱拒（`exit 5` / UBT Exit 6，无 cl 诊断），不要反复重试。
- 编译失败按下面「编译失败重试纪律」处理。

分级验证（只改单个模块、想避开全量重链）判据见引擎自带的
`Engine/Extras/AgentTools/Skills/unreal-build-diagnosis/SKILL.md`：
`JsonExport` → `-SingleFile` → `-Module <M> -NoLink` → 全量。

## 先证明来源，再复用管线（2026-11-22）

复用「已跑通的管线」前，先证明它确实是产出已验收资产的那条。判据只认 provenance，不认 docstring 自述、
不认目录相邻、不认文件时间、不认自己的旧笔记。做法是从**已验收的成品反查来源**：UE 资产用
`asset_import_data.script_get_first_filename()`；其他场景用产物内嵌的来源字段或报告。
反例：拿同一个错误脚本自己产出的 `bake_report.json` 去比对它的新输出，属于循环论证，越比对越确信，方向全错。

## 编译失败重试纪律（2026-08-10 治理修复）

同一环境性编译失败（UBA 残留锁、编辑器占用引擎 dll 致 LNK1104 等）连续 2 次后，AI 必须停止自动重试/探测，明确报告根因并等待人工处理；禁止反复重试或换工具绕过。

## MCP 工具集能力

toolset 清单与具体能力**以 `list_toolsets` / `describe_toolsets` 实时为准**。本节只记稳定边界，
不缓存静态能力表——任何手抄清单都会过期。

**规模基线（2026-11-22 实测，server `unreal-mcp` 5.9.0-0，MCP 协议 2025-06-18）**：

| 层 | 数量 | 怎么查 |
|---|---|---|
| 顶层工具（不属于任何 toolset） | **70** | `tools/list`；`ToolSearch` 按名检索 |
| toolset | **120** | `list_toolsets` |
| toolset 内工具 | **1991** | `describe_toolsets`（不带 schemas） |
| 可调用总数 | **2061** | — |

两层结构要分清：**顶层工具**直接调用（`mcp__ue-editor__ImportAsset` 之类），**toolset 工具**
必须经 `call_tool` 带 `toolset_name`。只看 `list_toolsets` 会漏掉那 70 个顶层工具。
按关键词检索不到时不要断言"工具不存在"——用 `tool_names` 显式取 schema 再真调一次
（2026-11-22 就因此误判过 ue-editor「未注册」）。

稳定边界：

- `SettingsFrameworkToolset`：只创建/填充 `USettingCollection` 资产，不提供 WBP 创建能力。
  这是**该 toolset 的边界**，不是整个 MCP 通道的边界。
- 建/改/编译 WBP 走 `UMGEditor.WidgetBlueprintEditorSubsystem`；`UMGToolSet` 在 5.9 已不存在，
  其工具并入 UMGEditor（判据：`Engine/Plugins/Experimental/Toolsets/UE59-DISABLED.md:32`）。
- `MVVMToolset`：配置 WidgetBlueprint 的 MVVM（ViewModel / 属性 / 事件绑定）
- `EditorToolset.ObjectToolset`：list/get/set_properties 设置任意对象属性
- `EditorToolset.AssetToolset`：资产增删改查 + `FixUpRedirectors` + `ValidateAssets`，
  是删/移 `.uasset` 的正解（24 个工具，含 `Delete` / `Move` / `FindAssets`）

### FBX 动画导入：唯一正确路径（2026-11-22 实测定案）

**走 FbxFactory 动画专用路 + `import_uniform_scale=100`**。它只产 1 个 AnimSequence，
名字等于 `destination_name`，单位与手动 Import 逐位一致。完整配方、命名规则和门禁在
`dmc-retarget` 技能「第五步：导入 UE」——**不要在这里重新推导**。

四条路横向对照（同一 FBX、同一骨架，`head` 世界 Z）：

| 路径 | 产出 | 名字 | 单位 |
|---|---|---|---|
| **FbxFactory `FBXIT_ANIMATION` + scale=100** | **1 个动画** | **= `destination_name`** | **169.33 ✅** |
| `SkeletalMeshToolset.ImportFile`（Interchange 克隆项目栈） | 网格 + 动画 | `<name>` / `_Anim` | 169.33 ✅ |
| `ImportAnimationOnly` / Interchange 动画专用 | 1 个动画 | `<name>` / `_Anim` | **1.69 ❌ 丢 ×100** |
| FbxFactory 动画专用但 scale=1 | 1 个动画 | — | 1.69 ❌ |

两个必须记住的反直觉点：

- **单位差在 FBX，不在导入库**。烘焙产物是「米制数值 + 声明 `UnitScaleFactor=1.0`（厘米）」，
  所以导入端必须补 ×100；换任何「看起来更原生」的导入 API 都不会自动补。
- **Python 属性名没有 `b_` 前缀**（`convert_scene_unit` / `import_uniform_scale`）。
  `Content/Python/dmc_importer.py:120` 写的 `b_convert_scene_unit` 一直在 try/except 里
  AttributeError，那两行从未生效。

### 编辑器操作入口唯一性（2026-11-22）

**凡是发生在 UE 编辑器进程里的行为（改资产、跑编辑器脚本、播 PIE、导蓝图节点），入口只能是
`ue-editor` MCP**（`mcp__ue-editor__*`，经 `call_tool` 调 toolset）。`mcp__rider__ue_*`、
`Saved/ue_mcp.py` 直连脚本都不是合法代理，即使它们跑得通。

按**入口**判，不按路径判：

| 入口 | 裁决 | 首选工具 |
|---|---|---|
| `mcp__ue-editor__*`（`ue-editor-2` 为第二实例备用） | 放行 | 资产 `EditorToolset.AssetToolset.*`（含 `Delete` / `Move`）；磁盘文件 `FileSystemToolset.*` |
| `mcp__rider__ue_*`（`ue_execute_python` / `ue_play` / `ue_import_blueprint_nodes` 等） | 不可用 | 仅用户当轮明确授权降级时可用 |
| `Saved/ue_mcp.py` / `Saved/rider_mcp.py` 直连 | 不可用（同上） | 仅用户当轮明确授权降级时可用 |
| `mcp__rider__` 的 IDE 侧工具（`xdebug_*` / `get_file_problems` / `execute_run_configuration`） | 放行 | 它们不碰编辑器进程 |

为什么按入口不按路径：`ue_execute_python` 的 payload 是 `{script}`，路径在 Python 源码字符串里，
靠路径匹配 `**/*.uasset` 的拦截永远触发不了。实测代价：2026-11-22 经该通道删除 566 个动画资产。

已知边界（不得描述成已强制）：

- `ue-editor` 自己的 `PythonScriptingTools` 同样是任意 Python。这条规则统一的是**归属**，
  不是"只许调受控工具"；资产变更仍应优先走 `AssetToolset` / `FileSystemToolset`。
- 2026-12-13 治理层移除后，`project.editor.operations-via-ue-mcp` 之类 evaluator 已不存在，
  这条**只是认知约束**。

## 故障排查路由（症状 → 先查哪里）

遇到下列症状时**先按表查，不要从头猜**。root skill 始终生效，这张表是兜底入口——
否则「已固化的排查流程写在某个 workflow skill 正文里，但没有触发词」= 等于没写
（2026-11-22 实际踩到：编辑器卡在断点上，agent 反复重试 MCP 而不去查 xdebug）。

| 症状 | 第一步 | 依据 / 工具 |
|---|---|---|
| UE 编辑器无响应、MCP 全部超时、`fetch failed` | 查是否被断点暂停 | `mcp__rider__xdebug_get_debugger_status` → `xdebug_get_threads` → `xdebug_get_stack` → `xdebug_control_session(RESUME)`。**不要静音断点**，静音只藏问题。详见 `rider` skill 的「调试会话暂停 → 编辑器冻结」 |
| 同上，但表现是「`mcp__ue-editor__*` 返回 `internal_error`」「进程活着但内存连续 20 s 一个字节都不变」「某个进度数字长时间不动」 | **同一个答案：先查断点**（`xdebug_get_debugger_status`） | 这些是断点暂停的**另一种长相**，不是死锁、不是 OOM。实测（2026-11-22 第二次踩）：MCP 报 `Streamable HTTP error: internal_error`、任务列表停在 64、内存 2,074,416 K 连续 20 s 完全不变——三项加起来被我判成 Slate 重入死锁，实际栈顶是 `InterchangeAnimSequenceFactory.cpp:632`，命中的是启用的 `CMakeExceptionBreakpoint`。**「内存不变」不能用来区分死锁和断点**：断点暂停时进程被调试器冻住，内存当然一个字节都不变。判据只有一个，就是 `xdebug_get_debugger_status` 返回 `paused`。**任何情况下都不要先杀编辑器进程**——杀完 Rider 会话变成僵尸（`RESUME` 仍回 `running` 但进程已不存在），还会丢掉本可 resume 继续的现场 |
| `mcp__<server>__*` 全部「not found in the deferred tools index」，但该 server 的端口仍在监听 | 客户端连接没重建，**不是 server 挂了** | 目标进程被替换（Rider 前端重启、UE 编辑器重启）后 WorkBuddy 这一侧可能不重建连接，`ToolSearch` 也找不到。先 raw socket 探端口（**不能走代理**，见下）。端口活着**就报告用户去连接器面板重新启用 / 重开会话，停下等**；仅用户当轮明确授权降级时，才用 `Saved/ue_mcp.py` / `Saved/rider_mcp.py` 直连 JSON-RPC 兜底。要点：① `initialize` 响应头里拿 `Mcp-Session-Id`，后续每次调用都要回带，否则 400；② `notifications/initialized` 会被 Rider 判 400，可忽略；③ `urllib` 必须 `build_opener(ProxyHandler({}))`，本机注入的 `HTTP(S)_PROXY` 连 127.0.0.1 也拦，否则表现为 502 而非连接失败 |
| `mcp__ue-editor__*` 报 `Script arguments are invalid: … would be ignored: no such field on CodeBlock: 'script.mode'` | 多传了 schema 之外的字段 | `execute_python` 的 `script` 只能是 `{content, language}`，任何多余 key 都会被整体拒绝，不是"忽略后继续" |
| `mcp__ue-editor__*` 全部返回 `showing a modal dialog` | 编辑器有模态窗口（导入/保存对话框） | 这是适配层 fail-closed，不是权限或断连。让用户关窗；期间可用 `mcp__rider__take_screenshot` 截图、`mcp__rider__ue_execute_python` 执行只读代码 |
| 导入的动画尺寸差 100 倍（人物 1.7 cm 高） | 量单位，别改参数 | 烘焙产物是米制数值，导入端必须 `import_uniform_scale=100`。走 FbxFactory 动画专用路，配方见 `dmc-retarget`「第五步」。`DiagnoseRigScale` 可看 `VERDICT`。`ImportAnimationOnly` / Interchange 动画专用**必然丢 ×100** |
| 动画播放时腿成细棍、躯干压扁 | 骨骼 roll 不匹配（用错流水线） | 见 `dmc-retarget` skill；判据是 `comp.get_num_bones()` + 从已验收资产反查 `asset_import_data.script_get_first_filename()` |
**MCP 与编译的关系**（原「互斥」结论按改动类型拆分，2026-11-11 校准）：

| 改了什么 | 是否需要关编辑器 | 依据 |
|---|---|---|
| 仅 `.uproject` / `.uplugin` / `.ini` | 不需要。UBT 判 up-to-date 约 39s，不触发重链 | 2026-09-29 实测；指纹仍会因描述符变更而过期 |
| 项目 C++ 需重链 | 必须完全退出编辑器：`UnrealEditor-cba_game.dll` 被锁 → `LNK1104` | 2026-10-28 实测 |
| 编辑器窗口消失但进程仍在（僵尸） | `taskkill //F //PID`；优雅结束无效 | 2026-10-28 实测 |
| Live Coding 活着 | UBT 直接拒编（HotReload 全局 mutex）。UBT 命令行带 `-NoHotReloadFromIDE` 短路；该参数只暴露链接错误，**不解决 dll 锁** | 2026-10-28 实测 |

结论：触发编译是否安全，取决于改的是描述符还是 C++，而不是「用没用 MCP」。
不得把 Live Coding 当作「编辑器可一直开着」的依据。

### MCP 工具参数命名转换（2026-09-10 源码校准）

C++ toolset 的 `UFUNCTION` 参数暴露给 AI 时会经 `FJsonObjectConverter::StandardizeCase`
转换：**PascalCase → camelCase**。

- 源码写 `const FString& AssetPath` → AI 侧 schema 是 `assetPath`（同理 `CollectionName` → `collectionName`）
- Python toolset（`@toolset_registry.tool_call`）不经过该转换，保持 snake_case（`asset_path` / `file_path`）
- 工具调用参数是 `{"toolset_name", "tool_name", "arguments": {...}}` 结构：C++ toolset 的资产路径参数是
  `arguments.assetPath`，Python toolset 是 `arguments.asset_path`
- 依据：`Engine/Plugins/Experimental/ToolsetRegistry/Source/ToolsetRegistry/Private/Tests/ToolsetJsonConverterTest.cpp`（StandardizeCase）；
  `Engine/Plugins/Experimental/ModelContextProtocol/Source/ModelContextProtocolEditor/Private/ModelContextProtocolToolSearch.cpp`（call_tool schema）

### 编辑器重启会断开 MCP 连接（2026-10-25，2026-12-26 复核仍如此）

UE 的 MCP server 跑在**编辑器进程内**（本项目 `ue-editor` → `http://localhost:8000/mcp`）。
编辑器一关、端点就消失；WorkBuddy **不会自动重连**：目标进程被替换（编辑器重启、Rider 前端重启）后
`mcp__ue-editor__*` 会从工具索引里消失，`ToolSearch` 也找不到（`Saved/ue_mcp.py` 第一段记录了同一现象）。

必须区分三件事：

- 端口可用性不代表客户端已注册。要判端口用 raw socket（`127.0.0.1` 与 `::1` 都测），
  不要用 urllib——本机注入的代理会把 localhost 请求吞成 502；
- 工具查不到 ≠ 环境不可用；端口 OPEN + `ToolSearch` 无工具 = 客户端连接没重建；
- provider 之类治理映射在 2026-12-13 已随治理层移除，不存在了。

**处置顺序**：

1. 会话开始、以及每次重启编辑器后，先用 `ToolSearch` 确认 `mcp__ue-editor__*` 是否存在。
2. 不存在 → 明确告诉用户在 WorkBuddy 连接器面板重新启用 `ue-editor` / 重开会话；AI 不能自行注册或重连。
3. 在 MCP 恢复前，**不得**改用替代通道操作编辑器：`mcp__rider__ue_*`、`Saved/ue_mcp.py`、
   `Content/Python` ticker、直接写盘都绕开 `ue-editor` 的工具面，**不是**等价通道。
   2026-11-22 之前这条写成"等价"，代价是 566 个资产经 `ue_execute_python` 删除、`AssetToolset` 全程未参与。
4. 只有用户在本轮对话里明确授权降级，才可以执行，并且必须在回复里写明"这是已授权的降级"，不得静默。
5. 连不上 MCP 时：明确报告阻塞并等用户恢复连接。不得让用户手点代劳，也不得换任何能进编辑器进程的入口。

**不要把"能跑通"当成"被允许"。** 这条是认知约束，2026-12-13 之后没有任何 hook/evaluator 守着它。

## 架构约束（用户确认 2026-08-10）

`UGameUIManagerSubsystem` / `UCommonGameInstance` 等全局宿主不进 GameFeature 插件，放 `Source/cba_game/**`。

## GameFeature 认知模型（2026-08-12 校准）

GameFeature 是"可插拔加载单元"，不存在固定组成模板：核心 = GameFeatureData 资产 + 生命周期状态机；内容、代码模块、GameFeatureAction 均为可选组成，不是必需。
- GameFeatureAction = 激活/停用时的行为钩子（挂组件/注输入/弹 UI）；无 Action 的 GameFeature 完全合法
- 验证 GameFeature = 加载/激活状态，不依赖 Actor/控制台命令等样板
- 测试插件（如 GFTests）是通用测试宿主：内容按被测对象决定，禁止套用"Actor + Action + 命令"模板

## 相机系统选型（用户确认 2026-09-07）

本项目相机系统统一使用 UE5 GameplayCameras 插件，不采用 Lyra 式 CameraComponent + CameraMode 栈。

- 涉及相机的一切操作（视角驱动、CameraRig/BoomArm、评估数据消费）都以 GameplayCameras 为唯一相机系统。
- 当前落点：插件尚未在 cba_game.uproject 启用、项目内无相机代码；首次做相机功能时先启用插件。
- HeroComponent 暂不实现；后续需要时按本选型重新界定其职责边界。
