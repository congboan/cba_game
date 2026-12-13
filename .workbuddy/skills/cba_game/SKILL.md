---
name: cba_game
description: cba_game 项目根技能。会话第一件事：读 .workbuddy/index/root.md 定位工作上下文（域/模块/层）后再动手
---

# cba_game

UE5 Lyra-style basketball game project.

## 工作上下文入口（会话第一件事）

会话第一条用户消息之后、在**读代码或写文件之前**，先定位这次做的是哪一块。

入口是分层索引 `.workbuddy/index/root.md`（根层固定 5 个域）。生成器
`harness/scripts/index_builder.py`，需求见 `specs/knowledge-index.md`。

```
读当前层索引 → 用用户原话匹配条目
   ├─ 命中  → 直接读子节点的 md 往下，不打扰用户
   └─ 未命中 → 抛 2–4 个选项（客户端自带自由输入框，选项里没有就让用户自己写）
到能回答问题的粒度就停：develop 必须落到具体文件，understand 停在能解释问题的层
```

| 情形 | 动作 |
|---|---|
| 用户零信息（「你好」「开始吧」） | 从根层抛域选项 |
| 用户已说到文件级 | 直接开工，跳过索引 |
| 纯命令 / 纯治理任务（跑审计、改 spec、重建索引） | 跳过，没有「模块坐标」可言 |
| 索引里没有这个坐标（新模块、未建目录） | 记缺口并问是否新建，**不编一个最接近的坐标** |
| 目录变了（新增插件、删模块） | 重跑 `index_builder.py`，索引跟着目录长，不改任何规则文件 |
| 中途拐到别的模块 | 重新把坐标与载荷摊开确认一次，**不静默换坐标** |

读索引**不需要**用户同意；加载 `.workbuddy/kb/**`（知识库）才需要，且只确认一次 ——
摊开将要用到的约束、知识库、参考实现给用户看，而不是空问一句「对吗」。

索引只是导航 + 载荷，**不能代替读源码**：它告诉你该看哪，不告诉你那里怎么写的。

**这是认知约束，不是门禁。** 没有任何机制拦「不读索引就动手」；跳过的代价是后面对不上
blast radius、编译才发现方向错，而不是被拒绝。

## 命令行执行规范（所有 Bash/PowerShell 命令）

harness 的 `operation_normalizer.py` 只能静态解析**纯命令**。复合命令（含 `cd ... && ...`、`;`、`|`、`2>&1`、`&&`、`||`、变量赋值、`echo $?` 后缀等）无法被静态解析，会被判定为 `unresolved` 并拒绝执行（`HARNESS_OPERATION_UNRESOLVED`）。

**AI 在会话内执行任何命令必须遵循：**

1. **单条命令，不加 shell 组合**。禁止 `cd && cmd`、`cmd; echo $?`、`cmd | head`、`cmd 2>&1` 等复合形式。
2. **程序与参数都用绝对路径**（python 解释器、脚本、文件路径）。避免依赖 `cwd` 或 PATH 解析。
3. **需要切换目录时**：不写 `cd ... && ...`，而是用绝对路径直接调用目标（如 `python E:/project/harness/scripts/build_editor.py`），工具的 `cwd` 由工作区上下文提供。
4. **需要查看输出时**：直接执行命令读取完整输出，不用 `| head` / `2>&1` 截断或重定向（这些是 normalizer 无法解析的复合形式）。
5. **受信脚本**：`harness/scripts/` 下的 `build_editor.py`、`launch_editor.py`、`scope_guard.py`、`resolve_engine.py`、`init_root_skill.py`、`run_readonly.py`、`run_editor_job.py` 是 normalizer 内置的 `trusted_harness_wrapper`，**必须用纯命令形式调用**（绝对路径 python + 绝对路径脚本）。这样 AI 可以自己重新编译并刷新 `Saved/harness_last_build.json`，无需人工在外部执行。
   其中 `run_readonly.py` 是**运行任意只读分析脚本的唯一合法入口**：`python <venv>/python.exe harness/scripts/run_readonly.py <script.py>`。写副作用由脚本内的 `sys.addaudithook` 在运行时拒绝（详见 `harness/README.md`「受信只读执行器」）。直接 `python <script>.py` 或 `python -c` 一律被判 `python_script_effects_unresolved` 拒绝，**不要因此判定环境不可用**，改走本入口。
   `run_editor_job.py` 是**无人值守执行编辑器内任务**的入口：`--watch <完成标记文件> --timeout <秒>`，编辑器启动后一直存活到标记文件出现，随后自动终止。用于资产导入、批量重导等必须走编辑器进程内 API 的操作；`launch_editor.py` 只做启动烟雾测试，检测到初始化即关闭，不能承载任务。同目录的 `run_readonly.py` 也是受信 wrapper，用法见第 7 条。
6. **被拒后先读 `evidence`**：`HARNESS_OPERATION_UNRESOLVED` 的 `evidence` 字段直接指出失败的程序或语法（形如 `command_effects_unresolved:sed`、`command_effects_unresolved:compound, redirected, or dynamically expanded command`、`python_script_effects_unresolved`）。按它改写**这一条**命令即可；不要在原写法上反复微调重试，也不要换未适配入口绕过。
7. **只读分析脚本**：需要扫描目录、解析 `Saved/*.json` 这类聚合分析时，不要直接 `python <script>.py`（`python_script_effects_unresolved`），改用受信只读执行器：
   `"<绝对路径 python>" "E:/Unreal Projects/cba_game/harness/scripts/run_readonly.py" "<绝对路径 script>"`
   它在运行时用审计钩子（PEP 578）强制只读：写入型 `open`、删除/改名/建目录、`subprocess` / `os.system`、`ctypes` 调用一律抛 `PermissionError`，脚本无法摘除已装钩子。**只给纯只读脚本用**；脚本自身报错仍返回非零，不等于被放行。

**为什么**：`build_freshness` 门禁（`project.build.stop` / `project.build.pre-commit`）在 Stop / commit 时比对当前源码指纹与上次成功编译指纹。AI 源码变更后需要自行调用 `build_editor.py` 刷新指纹；若调用形式无法被 normalizer 静态识别，harness 无法证明副作用，会拒绝调用，导致门禁无法解除。

**Rider / IDE 集成说明**：Rider 加载项目时若检测到源码晚于上次成功编译（`Saved/harness_last_build.json` 指纹不匹配），会提示需要 build——这是 `build_freshness` 的同一保护逻辑在 IDE 侧生效，属正常行为。源码变更后重新编译即可消除。

## .workbuddy 工作区保护（2026-08-07 事故教训）

- `.workbuddy/`（memory/skills）在 git add/commit 后曾整体消失，靠 `git restore` 救回，根因已确认：用户误删（2026-08-13 用户确认），非 junction 问题。
- **禁止**对 `.workbuddy/` 执行破坏性 git 操作：`git clean`、`git checkout -- .workbuddy`（除非明确要恢复）、`git reset --hard` 等；优先用 `git restore <具体文件>` 精确恢复。
- 涉及 `.workbuddy/` 的 `git add -A` / commit 前，先 `git status --short` 审查改动清单，确认没有意外删除/替换。
- **`git status` 只显示文件名**：`git add <目录>` 前必须 `git diff` 确认 hunk 归属。
  否则会连同他人未提交改动一起提交（2026-09-10 亲历：另一会话的 stdin 修复被卷进提交）。
- 若 root skill 再次 missing，按 `harness/README.md` 恢复协议：`git ls-files .workbuddy/` 确认索引完整 → `git restore .workbuddy/` 恢复 → `scope_guard.py --context` 验证。

## 编辑载荷（2026-09-10 后）

- 曾记录的「较大载荷偶发截断」（`hook_payload.invalid_json` / gate input 截断）已查明为
  harness 侧 stdin 解码缺陷并已修复，见下方「载荷编码」章节；原分段小写入的规避规范作废。
- 改文件按常规 Edit/Write 粒度即可；`harness/scripts/**`、`.codebuddy/**` 等控制面仍逐次人工确认。

## 编辑器启动验证

`build_editor.py` 只验证 C++ 编译通过（UBT 无错误）。编译成功后编辑器仍可能因以下原因启动失败：

- 模块初始化崩溃（`StartupModule()` 空指针等）
- 插件加载失败（依赖缺失、版本冲突）
- 配置错误（`DefaultEngine.ini` 格式问题）
- 缺少运行时 DLL

`launch_editor.py` 在编译通过后做编辑器烟雾测试：

```bash
python harness/scripts/launch_editor.py
```

行为：
- 以 `-unattended -nullrhi` 模式启动 UnrealEditor.exe（无渲染、无交互，快速验证）
- 监控 stdout 等待 `LogInit: Engine is initialized` 标志
- 检测 10 类启动错误（FatalError、ModuleLoadFailed、PluginLoadFailed 等）
- 300 秒超时防止挂起
- 成功/失败记录到 `Saved/harness_last_launch.json`

**AI 在源码变更后的完整构建流程**：

1. `python harness/scripts/build_editor.py`  → 编译（指纹未变且上次成功时秒级跳过 UBT；`--force` 强制全量）
2. `python harness/scripts/launch_editor.py` → 启动验证

需要更便宜的分级验证（只改 `.Build.cs` / 单个 `.cpp` / 单个模块，想避开全量重链）时，
分级判据见引擎自带的 `Engine/Extras/AgentTools/Skills/unreal-build-diagnosis/SKILL.md`：
`JsonExport` → `-SingleFile` → `-Module <M> -NoLink` → 全量，逐级上升。本节不重复维护这份通用知识，
只保留项目特有的三件事：编译输入指纹、`--force` 语义、以及 `launch_editor.py` 的启动烟雾测试。

## 载荷编码（认知约束，2026-09-10 重写）

hook 通道与 gate 通道的载荷编码已修复；历史「长载荷截断」归因是误判，不再成立。

- 真实根因：`scope_guard.py` 用 `sys.stdin.read()` 按进程 ANSI 编码（zh-CN 下 cp936）
  解码客户端发来的 **UTF-8** 字节。3 字节 UTF-8 与 2 字节 GBK 节奏错位后，会静默吞掉
  `\` 之类的结构字符，使 JSON 从中间断裂。因此与载荷长度无关——约 11KB 纯 ASCII 载荷
  当时即可通过，中文载荷才会失败。
- 已修复：hook 侧改读 `sys.stdin.buffer` 并按 UTF-8 显式解码（失败 fail-closed）；gate
  侧 ctx JSON 改发 ASCII-safe 文档。详见 `harness/decisions.md` 2026-09-10 ADR。

**执行规范**：

1. 按正常粒度读写文件即可，**不再需要**「每段 ≤150 字符」或「避免长中文参数」的分段规避。
2. 若仍遇 `hook_payload.invalid_json`：属序列化层 abort，可自行以更小载荷重试同一动作；
   但应先怀疑编码通道而非长度，保留失败样本后再动机制，禁止降级放行或换未适配入口绕过。

**为什么**：hook stdin 与 gate stdin 都是治理门禁的信任边界，解码必须显式，不得依赖进程 locale。

## spec/state 激活规范（认知约束）

`harness/state/harness_state.json` 的 `active_spec` 与 spec 文件有严格格式要求，
不规范会产生 `activation.*` 诊断并 `HARNESS_TASK_ABORT`。本规范已在实践中踩坑
（2026-08-06），AI 写入前必须遵守：

1. **`active_spec` 必须是规范引用 `specs/<id>.md`**，不允许 basename 简写
   （如 `settings-framework` 是错的，`specs/settings-framework.md` 才对）。
2. **spec 的 `status` 只能是 `draft | confirmed | done`**（见
   `harness/templates/spec.md` 注释）。新写 spec 默认 `draft`；只有
   `status: confirmed` 才能被 `active_spec` 激活，`draft/done/缺失/非法值`
   激活时都会终止任务。
3. 激活顺序：先写 spec（`status: draft`）→ 预检
   `scope_guard.py --preview-skills`（无依赖时用不带名称形式）→ 修改
   `status: confirmed` → 写 `active_spec: "specs/<id>.md"` → 重新
   `--context` 验证。
4. 写 `specs/**` **不要求** `governance-authoring`（2026-10-28 修复）：spec 草稿属于
   governance plane 的 abstain 面，active spec 的每次修改由 governance plane 逐次
   ask。治理任务要进入 authoring workflow 时，把 `governance-authoring` 写进当前
   active spec 的 `required_skills`——该写入本身就是逐次 ask——然后重跑 `--context`。
   **不要**再靠清空 `active_spec` 绕路：那条路会把 spec 驱动的 blast radius 一并
   卸掉，属于历史上死锁的临时出口，现已不需要。
5. **开工前置：`active_spec` 非空时，先读它的 `required_skills` 并实际加载**
   （2026-11-22 事故）。`active_spec` 是 spec 驱动的唯一 task selector，但
   **`required_skills` 目前只是声明，不是门禁**——没有任何机制会拦住「不加载就直接动手」。
   事故实例：`active_spec: specs/dmc-retarget-pipeline.md` 明确要求 `dmc-retarget`，
   而 `active_skills` 为空，于是整场用错流水线（把 330 骨 rig 的动画套到 91 骨骨架上），
   直到从已验收资产反查来源才发现。开工三步：
   - 读 `harness/state/harness_state.json` 的 `active_spec`
   - 读该 spec 的 `required_skills`，用 Skill 工具逐个加载，并把它们写进 `active_skills`
     （与 `required_skills` 保持一致）
   - 任务结束后按既有约定清回 `active_skills: []`
   **这是认知约束，不是门禁**：`require_active_skill` 只覆盖 `.workbuddy/skills/**`
   等治理路径的**写入**，不覆盖 `Saved/**`、`E:/GitHub/**` 或 UE 内的操作。
   漏加载不会被拦，只会做错事。
6. **复用「已跑通的管线」前，先证明它确实是产出已验收资产的那条**（2026-11-22）。
   判据只认 provenance，不认 docstring 自述、不认目录相邻、不认文件时间、不认自己的旧笔记。
   做法是从**已验收的成品反查来源**：UE 资产用
   `asset_import_data.script_get_first_filename()`；其他场景用产物内嵌的来源字段或报告。
   反例：拿同一个错误脚本自己产出的 `bake_report.json` 去比对它的新输出，属于循环论证，
   越比对越确信，方向全错。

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

**凡是发生在 UE 编辑器进程里的行为，入口只能是 `ue-editor` / `ue-editor-2` MCP provider**
（`mcp__ue-editor__*` / `mcp__ue-editor-2__*`）。rider 的 `mcp__rider__ue_*` 与 shell 的
`run_editor_job.py` 都不再是合法代理，即使它们跑得通。

为什么不靠两条 capability 约束兜住：`project.asset.uasset-editor-capability` 是 `pre_write`
时机，靠 payload 里的**路径**匹配 `**/*.uasset`。`ue_execute_python` 的 payload 是
`{script, timeoutMs}`，路径在 Python 源码字符串里 → 提取不到 → 约束不触发。
实测代价：2026-11-22 用该通道删除 566 个动画资产，全程零门禁。

所以这条按**入口**判，不按路径判：

| 入口 | 裁决 | 首选工具 |
|---|---|---|
| `mcp__ue-editor__*` / `mcp__ue-editor-2__*` | 放行 | 资产 `EditorToolset.AssetToolset.Delete`；磁盘文件 `FileSystemToolset.DeleteFile` |
| `mcp__rider__ue_*` | **deny** | 改用上表 |
| shell 命令含 `run_editor_job.py` | **deny** | 改用上表 |
| `mcp__rider__` 的 IDE 侧工具（`xdebug_*` / `get_file_problems` / `build_solution_*`） | 放行 | 它们不碰编辑器进程 |

约束 id `project.editor.operations-via-ue-mcp`，实现 `checks/check_editor_tool_origin.py`，
判据是 `ctx.source_tool` 前缀与 `ctx.command` 标记，不依赖任何路径证据。

**当前是 `action: warn`，不是 deny**，两个原因都已实测：

1. **机制冲突**：`_unresolved_event_blockers`（`harness/scripts/scope_guard.py:3733`）把任何
   `action:deny` 且 when 匹配的非豁免 evaluator 记为 blocker。`ue-editor` 的 provider 只声明
   `pre_tool: partial`，其 pre_tool 永远 unresolved —— 这条 deny 会连坐拒绝**唯一合法入口**。
   手工喂 payload 验证过：`mcp__ue-editor__list_toolsets` 被判
   `HARNESS_OPERATION_UNRESOLVED`。升回 deny 前必须先让 harness 对 `script` 约束做精确求值
   （脚本只依赖 source_tool / command，不依赖未知副作用），属机制变更，单独决策。
2. **客户端 hook 未执行**：本会话真调 `mcp__rider__ue_execute_python` 直接跑通、没有 deny；
   而把同一 shape 的 payload 直接喂给 `scope_guard --hook-stdin`，脚本能正确命中
   （`editor operations must go through the ue-editor MCP provider`）。规则与脚本都正常，
   缺的是客户端加载 hook。

已知边界（不得描述成已强制）：

- `ue-editor` 自己的 `PythonScriptingTools` 同样是任意 Python。这条规则统一的是**归属**，
  不是"只许调受控工具"；资产变更仍应优先走 `AssetToolset` / `FileSystemToolset`。
- 在 `warn` + hook 未执行的双重前提下，这条目前**只是认知约束**。

## 故障排查路由（症状 → 先查哪里）

遇到下列症状时**先按表查，不要从头猜**。root skill 始终生效，这张表是兜底入口——
否则「已固化的排查流程写在某个 workflow skill 正文里，但没有触发词」= 等于没写
（2026-11-22 实际踩到：编辑器卡在断点上，agent 反复重试 MCP 而不去查 xdebug）。

| 症状 | 第一步 | 依据 / 工具 |
|---|---|---|
| UE 编辑器无响应、MCP 全部超时、`fetch failed` | 查是否被断点暂停 | `mcp__rider__xdebug_get_debugger_status` → `xdebug_get_threads` → `xdebug_get_stack` → `xdebug_control_session(RESUME)`。**不要静音断点**，静音只藏问题。详见 `rider` skill 的「调试会话暂停 → 编辑器冻结」 |
| 同上，但表现是「`mcp__ue-editor__*` 返回 `internal_error`」「进程活着但内存连续 20 s 一个字节都不变」「某个进度数字长时间不动」 | **同一个答案：先查断点**（`xdebug_get_debugger_status`） | 这些是断点暂停的**另一种长相**，不是死锁、不是 OOM。实测（2026-11-22 第二次踩）：MCP 报 `Streamable HTTP error: internal_error`、任务列表停在 64、内存 2,074,416 K 连续 20 s 完全不变——三项加起来被我判成 Slate 重入死锁，实际栈顶是 `InterchangeAnimSequenceFactory.cpp:632`，命中的是启用的 `CMakeExceptionBreakpoint`。**「内存不变」不能用来区分死锁和断点**：断点暂停时进程被调试器冻住，内存当然一个字节都不变。判据只有一个，就是 `xdebug_get_debugger_status` 返回 `paused`。**任何情况下都不要先杀编辑器进程**——杀完 Rider 会话变成僵尸（`RESUME` 仍回 `running` 但进程已不存在），还会丢掉本可 resume 继续的现场 |
| `mcp__<server>__*` 全部「not found in the deferred tools index」，但该 server 的端口仍在监听 | 客户端连接没重建，**不是 server 挂了** | 目标进程被替换（Rider 前端重启、UE 编辑器重启）后 WorkBuddy 这一侧可能不重建连接，`ToolSearch` 也找不到。先 raw socket 探端口（**不能走代理**，见下），端口活着就用 `Saved/ue_mcp.py` / `Saved/rider_mcp.py` 直连 JSON-RPC。要点：① `initialize` 响应头里拿 `Mcp-Session-Id`，后续每次调用都要回带，否则 400；② `notifications/initialized` 会被 Rider 判 400，可忽略；③ `urllib` 必须 `build_opener(ProxyHandler({}))`，本机注入的 `HTTP(S)_PROXY` 连 127.0.0.1 也拦，否则表现为 502 而非连接失败 |
| `mcp__ue-editor__*` 报 `Script arguments are invalid: … would be ignored: no such field on CodeBlock: 'script.mode'` | 多传了 schema 之外的字段 | `execute_python` 的 `script` 只能是 `{content, language}`，任何多余 key 都会被整体拒绝，不是"忽略后继续" |
| `mcp__ue-editor__*` 全部返回 `showing a modal dialog` | 编辑器有模态窗口（导入/保存对话框） | 这是适配层 fail-closed，不是权限或断连。让用户关窗；期间可用 `mcp__rider__take_screenshot` 截图、`mcp__rider__ue_execute_python` 执行只读代码 |
| 导入的动画尺寸差 100 倍（人物 1.7 cm 高） | 量单位，别改参数 | 烘焙产物是米制数值，导入端必须 `import_uniform_scale=100`。走 FbxFactory 动画专用路，配方见 `dmc-retarget`「第五步」。`DiagnoseRigScale` 可看 `VERDICT`。`ImportAnimationOnly` / Interchange 动画专用**必然丢 ×100** |
| 动画播放时腿成细棍、躯干压扁 | 骨骼 roll 不匹配（用错流水线） | 见 `dmc-retarget` skill；判据是 `comp.get_num_bones()` + 从已验收资产反查 `asset_import_data.script_get_first_filename()` |
| MCP 工具报 `no_effective_provider` | 对应 workflow skill 没激活 | 检查 `scope_guard.py --context` 的 `active_skills`；provider 只在 skill effective 时进表 |

**MCP 与编译的关系**（原「互斥」结论按改动类型拆分，2026-11-11 校准）：

| 改了什么 | 是否需要关编辑器 | 依据 |
|---|---|---|
| 仅 `.uproject` / `.uplugin` / `.ini` | 不需要。UBT 判 up-to-date 约 39s，不触发重链 | 2026-09-29 实测；指纹仍会因描述符变更而过期 |
| 项目 C++ 需重链 | 必须完全退出编辑器：`UnrealEditor-cba_game.dll` 被锁 → `LNK1104` | 2026-10-28 实测 |
| 编辑器窗口消失但进程仍在（僵尸） | `taskkill //F //PID`；优雅结束无效 | 2026-10-28 实测 |
| Live Coding 活着 | UBT 直接拒编（HotReload 全局 mutex）。`build_editor.py` 已加 `-NoHotReloadFromIDE` 短路；该参数只暴露链接错误，**不解决 dll 锁** | 2026-10-28 实测 |

结论：触发编译是否安全，取决于改的是描述符还是 C++，而不是「用没用 MCP」。
不得把 Live Coding 当作「编辑器可一直开着」的依据。

### MCP 工具参数命名转换（2026-09-10 源码校准）

C++ toolset 的 `UFUNCTION` 参数暴露给 AI 时会经 `FJsonObjectConverter::StandardizeCase`
转换：**PascalCase → camelCase**。

- 源码写 `const FString& AssetPath` → AI 侧 schema 是 `assetPath`（同理 `CollectionName` → `collectionName`）
- Python toolset（`@toolset_registry.tool_call`）不经过该转换，保持 snake_case（`asset_path` / `file_path`）
- 工具调用参数是 `{"toolset_name", "tool_name", "arguments": {...}}` 结构：C++ toolset 的资产路径参数是
  `arguments.assetPath`，Python toolset 是 `arguments.asset_path`
- 上述字段路径是 `tool_providers` 中 `pre_write.path_field` 的写法依据
- 依据：`Engine/Plugins/Experimental/ToolsetRegistry/Source/ToolsetRegistry/Private/Tests/ToolsetJsonConverterTest.cpp`（StandardizeCase）；
  `Engine/Plugins/Experimental/ModelContextProtocol/Source/ModelContextProtocolEditor/Private/ModelContextProtocolToolSearch.cpp`（call_tool schema）

### provider 与客户端 server key 的绑定（2026-10-23 修复）

`tool_providers[].tool_glob` 必须按客户端 `~/.workbuddy/mcp.json` 的 **server key** 拼装：
`mcp__<server-key>__*`。匹配走 `tool_governance.tool_matches`（`fnmatch.fnmatchcase`，区分大小写，
不认别名）。

server 改名后若不同步改 glob，provider 会整体失效——症状是 MCP 从「受信写入口」退化成「未知工具」：

| 维度 | glob 命中 | glob 不命中 |
|---|---|---|
| `unresolved_events` | `[pre_tool]` | `[pre_tool, pre_write, pre_command, pre_commit]` |
| 裁决 | abstain 放行 | `HARNESS_OPERATION_UNRESOLVED` 拒绝本次调用 |

### MCP provider 分类（2026-10-25 补全）

`.workbuddy/skills/cba_game/SKILL.md` frontmatter 的 `tool_providers` 现在按**作用对象在哪**分类，
不按「能不能跑通」分类：

| provider | `tool_glob` | effects | unresolved | 定位 |
|---|---|---|---|---|
| `ue-editor-mcp` | `mcp__ue-editor__*` | `pre_tool` partial | `[pre_tool]` | 本机编辑通道；capability `ue.asset.edit` |
| `blender-mcp` | `mcp__blender__*` | `pre_tool` partial | `[pre_tool]` | 本机编辑通道；无 capability 声明 |
| `github-mcp` | `mcp__github__*` | `[]` | `[]` | 远端仓库 |
| `baidu-netdisk-mcp` | `mcp__baidu-netdisk__*` | `[]` | `[]` | 远端网盘 |
| `agent-mail-mcp` | `mcp__agent-mail__*` | `[]` | `[]` | 远端邮箱 |
| `space-library-mcp` | `mcp__space-library__*` | `[]` | `[]` | 远端云资料库 |
| `genie-baas-mcp` | `mcp__genie-baas__*` | `[]` | `[]` | 远端云数据库 |

三条必须同时读的边界，缺一条就会把这张表读成假的：

1. **provider 声明不是授权**（`harness/README.md` 不变量 8）。它只把工具从「未知工具」变成
   「已分类工具」，权限仍交回 WorkBuddy 原生系统。补 provider 不扩大任何写入范围。
2. **远端类的 `unresolved_events: []` 含义是**「不产生本地仓库 `pre_write` / `pre_command` /
   `pre_commit` 证据」，**不是「无害」**。`push_files`、发信、`exec_sql` 这些远端起作用的动作
   在 harness 求值域之外，没有任何门禁守着它们。
3. **`blender` / `ue-editor` 的 `unresolved: [pre_tool]` 是已知覆盖缺口**：
   `execute_blender_code`、`call_tool` 都能写任意本机路径，harness 拿不到路径证据。这与 2026-10-23
   ADR 记录的 ue-editor 缺口同源，**不得描述成已强制**。

**故意没补的两个**（不是遗漏）：

| server | 为什么不补 |
|---|---|
| `mcp__sheetagent__*` | `set_cell_range` / `fill_formula` / `run_command` 写**本地**文件，路径来自参数。要补必须按真实字段名声明 `pre_write.path_field` + `operation`；未建模前保持默认拒绝——这里 fail-closed 是正确方向，不是待办噪声 |
| `mcp__weixinpay__*` | 资金操作，与本项目无关。保留默认拒绝；确需使用时由用户在当前会话内明确授权 |

新增 MCP server 时按同一判据归类：**先问它写的是本地仓库、本机文件，还是远端**，再决定
`effects` / `unresolved_events`。写不出证据就别声明成 `exact`——「永不命中的虚假精确」比
unresolved 更难发现。

### 编辑器重启会断开 MCP 连接（2026-10-25）

UE 的 MCP server 跑在**编辑器进程内**（本项目 `ue-editor` → `http://localhost:8000/mcp`）。
编辑器一关、端点就消失；WorkBuddy **不会自动重连**，于是本会话里
`ToolSearch "mcp__ue-editor__*"` 查不到任何工具，`ListMcpResources` 也列不到。

必须区分三件事：

- provider 声明 `effective: true` 只证明**治理映射存在**，不证明工具已安装或已连接；
- 端口可用性不代表客户端已注册。要判端口用 raw socket（`127.0.0.1` 与 `::1` 都测），
  不要用 urllib——本机注入的代理会把 localhost 请求吞成 502；
- 工具查不到 ≠ 环境不可用。

**处置顺序**：

1. 会话开始、以及每次重启编辑器后，先用 `ToolSearch` 确认 `mcp__ue-editor__*` 是否存在。
2. 不存在 → 明确告诉用户在 WorkBuddy 连接器面板重新启用 `ue-editor`；AI 不能自行注册或重连。
3. 在 MCP 恢复前，**不得**改用替代通道操作编辑器。`Saved/dmc_job.json` +
   `init_unreal.py` ticker 与 `harness/scripts/run_editor_job.py` 都能在活着的编辑器进程里
   跑任意 Python —— 它们绕开 `ue-editor` 的工具面，因此**不是**等价通道。2026-11-22 之前这条
   写成"等价"，代价是 566 个资产经 `ue_execute_python` 删除、`AssetToolset` 全程未参与。
   现在由 `project.editor.operations-via-ue-mcp`（`checks/check_editor_tool_origin.py`）拒绝。
4. 连不上 MCP 时：明确报告阻塞并等用户恢复连接。不得让用户手点代劳，也不得换任何能进编辑器进程的入口。

因此**报错里一旦四个事件齐全，就是没匹配到任何 provider**，与 provider 内部字段写错无关。
`DeferExecuteTool` 代理路径同样依赖该前缀：还原内层名后重新过 provider 匹配，前缀写死会让
provider 失效而报错信息看起来像字段问题。

历史：2026-09-10 记录时 server key 为 `ue5`；当前 `~/.workbuddy/mcp.json` 为 `ue-editor`，
glob 未同步，2026-10-23 暴露。

**为什么 MCP provider 不声明 `pre_write`**：统一入口是 `call_tool`（`bEnableToolSearch` 默认
`true`），载荷是 `{toolset_name, tool_name, arguments}`，内层字段还会被 `StandardizeCase` 转
camelCase，且不同 toolset 的路径参数名不统一（C++ toolset 是 `assetPath`，Python toolset 是
`asset_path`）。单一 `path_field` 覆盖不了全部写资产工具，声明 `exact` 只会制造**永不命中的
虚假精确**。因此 provider 只声明 `pre_tool`（`partial`），MCP 写入走 `pre_tool` 放行，不做
路径级审计。

**已知覆盖缺口（不得描述成已强制）**：`project.asset.uasset-editor-capability` 与
`project.asset.umap-editor-capability` 的 `when` 是 `pre_write`，没有 `pre_write` 证据就不会
触发。它们的实际作用域是**非 MCP 入口**——用 `Write` / `Bash` / `cp` 直接改 `.uasset` 会被拒，
因为普通写入工具不提供 `ue.asset.edit`。MCP 写入靠 UE 编辑器自身的资产权限加 `pre_tool` 放行，
不是被能力门禁证明过的合规入口。

### MCP 不可用时不得降级到 ticker（2026-10-25 用户裁定）

`Content/Python` 的 ticker（`Saved/dmc_job.json`）和 `harness/scripts/run_editor_job.py`
同样能在编辑器进程内改资产，`pre_write` 观测不到，**属于上文那个覆盖缺口**。
缺口只说明"门禁没有覆盖这条路径"，**绝不构成授权**。

编辑器资产操作（导入、改删、重命名、产出 `.uasset`）的正规入口是 MCP
（`ue-editor`，capability `ue.asset.edit`）。MCP 不可用时：

1. 先用 `ToolSearch` 确认 `mcp__ue-editor__*` 是否存在；
2. 不存在 → 明确告知用户需在 WorkBuddy 连接器面板重新启用 `ue-editor`，然后**停下等**；
   重连只能由用户操作，AI 没有这条通道（`ue-editor` 是 `~/.workbuddy/mcp.json`
   的本地 server，不在 `list_installed_plugins` 的 connector 列表里）；
3. 不得用 ticker / `run_editor_job.py` / 直接写盘 / 手工改 `.uasset` 代替，
   **即使它能跑通**；
4. 只有用户在本轮对话里明确授权"本次降级用 ticker"，才可以执行，
   并且必须在回复里写明"这是已授权的降级"，不得静默。

**不要把"能跑通"当成"被允许"。** 这条是认知约束，无法机械化：
ticker 的写入发生在编辑器进程内，`pre_write` 类 evaluator 拿不到证据；
把它描述成硬门禁就是虚假精确。

2026-10-25 实例：DMC_V 资产导入全程走 ticker，虽然产物全部有效，
但绕过了 `project.asset.uasset-editor-capability` 想守的入口约束，属违规执行。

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
