---
name: rider
description: JetBrains Rider MCP 通道（Rider 2026.3，streamable-http）。用于「改完源码 → 关编辑器 → 编译 → 启动 → 查 C++ 文件问题」的闭环。**不承载 UE 编辑器内操作**：`mcp__rider__ue_*`（ue_execute_python / ue_play / ue_import_blueprint_nodes …）不是编辑器操作入口（见根技能「编辑器操作入口唯一性」），编辑器行为一律走 ue-editor MCP。
---

# Rider MCP

Rider 2026.2 起内置 MCP Server。本通道为 **streamable-http**，由 IDE 维持（不是客户端拉起的
stdio 子进程），Rider 重启后端口不变。

## 连接

```
transport: streamable-http
url:       http://127.0.0.1:64482/stream
headers:   IJ_MCP_SERVER_PROJECT_PATH = <项目绝对路径>
```

- 126 个工具，设置里全部勾了「仅限路由器」→ 直连看不到，必须经 **`execute_tool`** 路由。
- **SSE 通道 `/sse` 不可用**（实测 `initialize` 200 但 `tools/list` 无响应）。不要改回
  `type: sse`，会变成「连上了但一个工具都没有」。
- 端口变化时回 `Settings | AI | MCP Server` → Copy HTTP Stream Config 重新取。
- Rider 重启后 WorkBuddy 这一侧可能不重建连接，`mcp__rider__*` 会从工具索引消失（端口还在）——见根技能「编辑器重启会断开 MCP 连接」。

## 不承载 UE 编辑器内操作（2026-11-22）

本通道只管 IDE 侧：编译、诊断、调试、进程启停、读 C++ 问题。**凡是 UE 编辑器进程内的行为
—— 改资产、跑编辑器脚本、播 PIE、导蓝图节点 —— 一律走 `ue-editor` MCP**，
即使 `mcp__rider__ue_*` 技术上跑得通。

原因：`mcp__rider__ue_execute_python` 在活着的编辑器进程里执行任意 Python，payload 只有源码
字符串，拦不住资产变更。2026-11-22 之前用这个通道删过 566 个动画资产，`AssetToolset` 全程未参与。

现在由根技能「编辑器操作入口唯一性」禁掉（2026-12-13 起只是认知约束，无 hook）。
需要编辑器操作时：`mcp__ue-editor__call_tool` → 对应 toolset。

## 标准闭环（改完源码之后）

```text
1. 关编辑器（必须是 debug 启动的才能用原生 STOP 关，见下面「关键因果」）
   xdebug_control_session(action=STOP, sessionId=<上次的 sessionId>)

2. 用调试模式启动：Rider 编译 + 拉起编辑器，并把进程纳入 debug session
   xdebug_start_debugger_session(configurationName="cba_game", timeout=600000, graceWaitMs=3000)
   timeout 别给 3 分钟，冷启动不够；见下面「调试启动慢 ≠ 卡死」

3. 等编辑器**加载完**（不是等 exe 出现）：判活看 Saved/Logs/cba_game.log 是否还在增长
   exe 出现只证明二进制可加载；MCP server 是最后才 listen 8000 的

4. 干完活要关编辑器：xdebug_control_session(action=STOP, sessionId=<sessionId>)
```

（原 `record_build_proof.py begin/end` 与 `Saved/harness_last_build.json` 已随 2026-12-13 治理层移除，不再存在。）

## 关键因果：调试启动才能被 Rider 关闭

| 启动方式 | 进程归属 | 关闭方式 |
|---|---|---|
| `execute_run_configuration`（▶ 运行） | Rider 拉起后即放手 | 只能 `execute_terminal_command("taskkill /F /IM UnrealEditor.exe")` |
| `xdebug_start_debugger_session`（🐞 调试） | debug session 的 child | `xdebug_control_session(STOP)`，**原生** |

要「大模型自己通过 Rider 关编辑器」，就必须用调试启动。普通 run 启动的编辑器 Rider 管不住。

调试启动不需要设断点：不设断点时程序正常运行（不暂停），这正是编译+启动需要的行为。

## 调试启动慢 ≠ 卡死（2026-11-12 实测纠正）

`xdebug_start_debugger_session` 在 UE 项目上**能正常用**，代价只是启动慢：native 调试器
逐个 DLL 加载符号，冷启动 5-10 分钟属于正常。这期间各项读数都像"卡住"，逐条对照：

| 观察项 | 正常表现 | 能否用来判定卡死 |
|---|---|---|
| `xdebug_get_debugger_status` | 一直 `running`，无中间态 | 不能 |
| `xdebug_get_process_output` | 立即返回 `exitCode: 0` | 不能，这是"暂无输出"的默认值，不是退出 |
| `Saved/Logs/cba_game.log` 大小 | **持续增长** | 这才是判活依据 |
| MCP 8000 端口 | 最后才 listen | 不能，起来前连不上是正常的 |

判活方法：隔半分钟看一眼日志大小，还在涨就是在加载。**日志连续 3 分钟不涨**才值得怀疑。
2026-11-12 曾因日志停在 `UnrealEditor-AnimationBlueprintEditor.dll` 就判定卡死并改用普通
运行，属误判——再等几分钟就能起来。

## Rider 自己没就绪 ≠ 配置坏了（2026-11-21 实证）

Rider 冷启动时界面会长时间点不动（Run/Debug 按钮灰着或点了没反应），但 **MCP 通道已经能响应**。
这时调启动会**立刻**返回失败，而不是等 timeout：

```
{"state":"failed_to_start","output":"执行失败: 进程未启动。运行程序未提供失败原因。"}
```

`execute_run_configuration` 报同一句。**这不是编译失败、不是配置损坏、也不是编辑器启动慢。**

对照表（按这个顺序排除，别凭感觉判断）：

| 观察 | 结论 |
|---|---|
| Rider 界面点不了 Run/Debug | **就是没就绪**——最直接的判据，比任何 MCP 返回值都可靠 |
| `get_run_configurations` 能列出全部配置 | 只能证明 MCP server 活着，**不代表项目模型已加载** |
| `tasklist //FI "IMAGENAME eq UnrealEditor.exe"` 为空 | 排除旧实例占端口 / 残留会话 |
| `Binaries/Win64/UnrealEditor-*.dll` 时间戳未变 | 排除源码需要重编（rider 判 up-to-date 会跳过编译直接启动） |

处置：**等 Rider 界面可交互后用原参数重试一次**。不要重启 Rider，不要改用普通运行，
不要怀疑 run configuration 被 `build_solution_start` 毒化（那需要你确实调过它）。

2026-11-21 实测：首次 `xdebug_start_debugger_session(configurationName="cba_game",
timeout=600000, graceWaitMs=3000)` 立即 `failed_to_start`，当时 `tasklist` 确认无编辑器进程；
Rider 就绪后用同一参数重试即成功（session 150，编辑器 110s 后 MCP 就绪）。两次参数唯一差别是
`graceWaitMs` 3000→5000，属巧合，不构成经验。

关联事实：Rider 判定二进制 up-to-date 时会**跳过编译直接启动**。所以不要因为「没有编译输出」
就认为启动失败；核对 `Binaries/Win64/UnrealEditor-<Module>.dll` 时间戳是否变化即可确认。

## 调试会话暂停 → 编辑器冻结（2026-11-21 实证）

**编辑器和 debug session 是同一个进程。** 调试器一暂停，UE 主线程停住，编辑器 UI 冻结、
MCP 8000 端口停止响应，外部表现就是所有工具 `fetch failed`。这不是编辑器崩溃，进程还活着。

### 不要用「静音断点」解决

`xdebug_set_breakpoints_muted(true)` 只是把问题藏起来，而且：

- 静音只对**当前 session** 生效，`xdebug_start_debugger_session` 重启后又恢复
- 静音后你永远不知道刚才停在哪，下次同类暂停依然没有信息

正确做法是**读栈 → 定位 → RESUME**，既能知道原因，又不丢状态。

### 暂停处置流程

```
1. xdebug_get_debugger_status            → sessionId + state
2. xdebug_get_threads (sessionId)        → 哪个线程挂住；未暂停会明确返回
                                           "Session 'cba_game' is not suspended"
3. xdebug_get_stack (threadId)           → 栈顶几帧就是断点/异常位置（file + line）
4. xdebug_get_frame_values / \
   xdebug_get_value_by_path              → 需要时读局部变量判断命中原因
5. xdebug_control_session(action=RESUME,
   sessionId)                            → 继续，编辑器立刻恢复响应
```

读栈失败说明会话没暂停，此时要换方向排查（见下面的判据表）。

### 判据表

| 观察 | 结论 |
|---|---|
| `get_threads` 返回 `is not suspended` | **没暂停**，问题在长计算或主线程死锁，不是断点 |
| `xdebug_get_process_output` 返回 `0..0`（0 行） | **正常**。UE 日志走 `Saved/Logs/`，不经 Rider stdout，不能用来判断暂停 |
| `get_debugger_status` 里多个 session `exitCode 0` | 正常退出（含被 STOP 的）；`exitCode 1` 通常是 `taskkill /F` |
| 进程已消失 + 之前 `fetch failed` | 栈已随之销毁，**不可追**。只有进程还活着时才抓得到栈 |
| 进程还在 + `fetch failed` | 优先怀疑调试暂停，其次 `compile_blueprint` / Interchange 这类主线程长任务死锁 |

### Rider 默认带的是异常断点，不是源码断点

新建调试会话时 `xdebug_list_breakpoints` 的典型结果：**源码行断点 0 个**，
5 个启用中的**异常断点**（4× `DotNet_Exception_Breakpoints` + 1× `CMakeExceptionBreakpoint`）。

这些异常断点在**蓝图编译**（`BlueprintDslToolset.Write` + `compile_blueprint`）、
**Interchange 导入**这类路径上很容易命中，一命中就把整个编辑器挂住。
所以「调参/写图时莫名卡死」要先怀疑它，而不是怀疑资产或脚本。

### ensure 在调试会话下也会冻结编辑器（2026-12-27 实证）

`ensure` 失败时，UE 只要检测到调试器附着就会 `PLATFORM_BREAK()`：
`UE_ENSURE_IMPL`（`AssertionMacros.h:431-460`）里 `CheckEnsureFailed` 返回 `bResult && GEnsureBreakEnabled`
（`AssertionMacros.cpp:942-975`），为真就走 `UE_BREAK_AND_RETURN_FALSE()`。**这和源码断点是同一表现**：
一个断点都没设，编辑器也会停住、ue-editor MCP 全部无响应、`Saved/Logs/cba_game.log` 停在 ensure 输出前。

- 判定：`xdebug_get_debugger_status` / `xdebug_get_threads` 为 suspended → `xdebug_get_stack` 栈顶应是
  `StaticFailDebugV` / `EnsureFailedV` / `CheckEnsureFailed`（不是源码行）→ `RESUME` 即可继续。
  **MCP 调用挂起时先查 debugger 状态**，不要干等或连发重试。
- 2026-12-27 那次：PIE 首次绑 Pawn 撞 `ExperiencePawnExtensionComponent::InitializeAbilitySystem` 的
  `ensure(!ExistingAvatar->HasAuthority())`（根因：PlayerState ASC 的 avatar 默认=PlayerState 自己，
  已在 `ACBAPlayerState::PostInitializeComponents` 照 Lyra 补 `InitAbilityActorInfo(this, GetPawn())` 修掉）。
- 项目已配 `Config/DefaultEngine.ini` → `[ConsoleVariables] core.EnsureBreakEnabled=0`：ensure 仍按 Error 写日志，
  但不再进调试器（临时要抓 ensure：运行时把该 CVar 改回 1）。

### 选择启动方式

| 场景 | 启动方式 | 理由 |
|---|---|---|
| 只调资产参数、跑 Python | `execute_run_configuration`（普通 Run） | 没有调试器就不会因异常暂停 |
| 需要自主 STOP 编辑器 | `xdebug_start_debugger_session` | 只有 debug 启动的进程能被 `control_session(STOP)` 原生关闭 |
| 要抓崩溃/异常栈 | `xdebug_start_debugger_session` | 但必须准备好上面的暂停处置流程 |

后者与前者的取舍见上一节「关键因果」：可关闭性与被挂住的风险是同一枚硬币的两面。

## 可用工具（挑常用的）

| 工具 | 用途 | 备注 |
|---|---|---|
| `xdebug_start_debugger_session` | 调试模式编译+启动 | 返回 `sessionId`，后续用它 STOP；**冷启动 5-10 分钟是正常的** |
| `xdebug_control_session` | STOP / RESUME / PAUSE / 单步 | `STOP` 能关掉编辑器；**暂停后必须用 `RESUME` 恢复，别静音断点** |
| `xdebug_get_threads` | 列线程、判断是否暂停 | 未暂停时明确返回 `is not suspended`，是最好的判据 |
| `xdebug_get_stack` | 读暂停处的调用栈 | 栈顶几帧即断点/异常位置，带 file + line |
| `xdebug_get_frame_values` | 读暂停帧的局部变量 | 判断异常命中原因（哪个指针/状态为空之类） |
| `xdebug_get_process_output` | 读 session 的 stdout/stderr | UE 返回空（0 行）是**正常**的，日志在 `Saved/Logs/` |
| `xdebug_list_breakpoints` | 列断点（含异常断点） | 默认是 5 个异常断点、0 个源码断点 |
| `execute_run_configuration` | 普通模式编译+启动 | `waitForExit=false` 只等启动 |
| `get_run_configurations` | 列出配置 | `cba_game` 就是截图里的 `Development Editor \| Win64` |
| `get_file_problems` | 单文件 ReSharper C++ 检查 | 比等 UBT 快，但**不等于**编译通过 |
| `execute_tool` | 路由到其余 120+ 工具 | `command` 字段写工具名 + 参数 |

## 禁用

1. **`build_solution_start` —— 禁止使用。** 对 UE 项目它会创建 session 但不驱动 UBT，且
   **永不结束**（`build_solution_state` 永远 `Running`）。它还会毒化后续所有构建：之后
   `execute_run_configuration` 会报「进程未启动」。2026-11-11 实测踩过，只能重启 Rider 才能清。
2. **`create_new_file` / `apply_patch` / `reformat_file`** —— 写文件一律用 Write / Edit，不用 IDE 侧写工具。
3. 不要把 `execute_terminal_command` 当作绕过其他约束的通道（见下面的缺口）。

## 已知覆盖缺口（不得描述成"已强制"）

- **`execute_terminal_command` 可执行任意 shell 命令**，且走 MCP 工具通道，不受 shell 层约束。
  它只能靠本 skill 的认知约束，不是机械门禁。
- `build_solution_state` 对 Uproject run configuration **恒为 `NotFound`**：Rider 的 Uproject
  启动走临时 UBT 调用，不进入 solution 构建系统。所以拿不到 `buildIsSuccess` 这类可靠信号，
  「编译成功」只能由**编辑器进程成功启动**间接证明。
- 通道对 `IJ_MCP_SERVER_PROJECT_PATH` 指定的项目有效，切项目要改 mcp.json 的 header。
