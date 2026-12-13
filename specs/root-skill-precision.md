---
status: confirmed
created: "2026-11-11"
# 本需求的爆炸半径约束（统一 schema；spec 归档/删除即回收）
# spec 不得使用 script；复杂门禁通过 required_skills 引用 workflow skill。
---

# root skill 三条结论精确化

## 做什么

把 `.workbuddy/skills/cba_game/SKILL.md` 正文里三条会误导执行的结论改成可验证的表述。
净减行数是副产品，不是目标。

| # | 位置 | 现状 | 改成 |
|---|---|---|---|
| 1 | 409 | `UMGToolSet` 可 CreateWidgetBlueprint / AddWidget / CompileWidgetBlueprint | 建 WBP 走 `UMGEditor.WidgetBlueprintEditorSubsystem`；`UMGToolSet` 在 5.9 不存在，见 `Engine/Plugins/Experimental/Toolsets/UE59-DISABLED.md:32`（"Not in this release: ... UMGToolSet. UMGToolSet's tools now live in UMGEditor"）|
| 2 | 408-412 组 | 5 条静态 toolset 能力清单 | 保留能力**边界**（`SettingsFrameworkToolset` 只做 Collection），补一句「toolset 清单与具体能力以 `list_toolsets` / `describe_toolsets` 实时为准，skill 不缓存静态列表」|
| 3 | 412 | 「MCP 工作流与编译门禁互斥：用 MCP 时避免触发编译，编译前先关编辑器」 | 拆成三种情况，见下表 |
| 4 | 333-359 | UBT 通用编译流程 | 项目特有点保留（指纹、`--force`、僵尸进程判定、失败重试纪律）；UBT 分级验证改为引用 `Engine/Extras/AgentTools/Skills/unreal-build-diagnosis/SKILL.md` |

第 3 条要落成的三行（结论方向保持不变，只补分情况）：

```
- 只改 .uproject / .uplugin / .ini：UBT 判 up-to-date 约 39s，不触发重链，编辑器开着可编
  （2026-09-29 实测，指纹会因描述符变更而过期，但不撞锁）
- 改项目 C++ 需重链：UnrealEditor-cba_game.dll 被编辑器锁 → LNK1104，必须完全退出编辑器；
  僵尸编辑器（窗口消失、进程仍在）需 taskkill //F //PID
- Live Coding 活着时 UBT 直接拒编（HotReload 全局 mutex），build_editor.py 已用
  -NoHotReloadFromIDE 短路；该参数只暴露链接错误，不解决 dll 锁
```

## 为什么要做

三条里只有第 1 条是「照做会失败」级别：skill 指向一个在 5.9 上不存在的 toolset。
第 3 条方向正确但过于笼统，容易让人在「只改了 .uplugin」时也去关编辑器，或在真需要
重链时以为 Live Coding 能顶。

**本项目已经在这条结论上错过两次，第三次必须写准**：

| 日期 | 当时的结论 | 实际 |
|---|---|---|
| 2026-08-10 | MCP 与编译门禁互斥（`memory/2026-08-10.md:24`）| 方向对，但没区分模块 |
| 2026-09-29 | 「编辑器开着也不撞 NetCore.dll 锁」（`memory/2026-09-29.md:98`）| 那次 UBT 判 up-to-date、**没真编译**，不是通用结论 |
| 2026-10-28 | 「真正拦路的是 LNK1104: UnrealEditor-cba_game.dll，必须完全退出」（`memory/2026-10-28.md:38`）| 项目模块 dll 锁，成立 |

## 不做什么（边界）

- **不删除** `SKILL.md:412` 的互斥结论，只精确化。
- **不使用 Live Coding 作为替代方案**：Live Coding 活着时 UBT 拒编（`memory/2026-10-28.md:32-35`），
  且 `-NoHotReloadFromIDE` 不解决 dll 锁。任何「改用 LiveCoding 就不必关编辑器」的写法都是错的。
- 不动 414-544（provider 语义依据：参数命名转换、server key 绑定、provider 分类、重启断连、不得降级 ticker）。
- 不动 frontmatter：`name` / `description` / `tool_providers`（11 条）/ `required_tool_capabilities` 全部保持原样。
- 不动 `constraints` 段（19 条，含 7 条 `script` evaluator）。
- 不改 `.workbuddy/memory/`：它是历史时间线，改它会销毁「为什么曾经这么写」的证据。
- 不做 README 分层（P2），不做 skill 镜像到 `<Project>/Skills/`。

## 涉及工作流

`governance-authoring`（改 root skill 属于治理任务）。

## 验收标准（机器可判优先）

- [ ] `grep -n "UMGToolSet" .workbuddy/skills/cba_game/SKILL.md` 不再出现「可 CreateWidgetBlueprint」类陈述
- [ ] `grep -c "WidgetBlueprintEditorSubsystem"` ≥ 1
- [ ] `grep -c "unreal-build-diagnosis"` ≥ 1
- [ ] `grep -c -- "-NoHotReloadFromIDE"` ≥ 1
- [ ] `grep -c "LNK1104"` ≥ 1（护栏未被删）
- [ ] `grep -c "taskkill //F"` ≥ 1（僵尸进程判定保留）
- [ ] `grep -c "up-to-date"` ≥ 1（39s 那条分情况保留）
- [ ] frontmatter 完整性：`tool_providers` 条目数 = 11，`constraints` 条目数 = 19，`name: cba_game` 未变
- [ ] `python harness/scripts/scope_guard.py --context` 返回 `"root_skill_status": "loaded"`（**硬性**）
- [ ] `python harness/scripts/scope_guard.py --context` 的 `constraints_discovered` 仍为 33、
      `providers_effective` 仍为 11
- [ ] `python harness/scripts/scope_guard.py --explain` 退出码为 0

## 爆炸半径

- 允许改动：`.workbuddy/skills/cba_game/SKILL.md`，仅正文 333-412 区间
- 禁止改动：`harness/**`、其余 skills、`specs/**`、`AGENTS.md`、`.codebuddy/**`、`.workbuddy/memory/**`

## 开放问题（已全部关闭）

- [x] `SKILL.md:408`「不能创建 WBP」的边界归属 —— **2026-11-11 用户裁定：这是该 toolset 的边界，
      不是整个 MCP 通道的边界**。已按「`SettingsFrameworkToolset` 只做 `USettingCollection`；
      建/改/编译 WBP 走 `UMGEditor.WidgetBlueprintEditorSubsystem`」写入。

## 执行记录

- 2026-11-11 落地。改后 `--context` 验证：`root_skill_status: loaded`、root 约束 19 条不变、
  provider 11 条不变、`diagnostics` 为空。
- **本 spec 未设为 `active_spec`**：`specs/dmc-retarget-pipeline.md` 仍在执行，切换会卸掉它的
  blast radius。本次执行依据为会话中已激活的 `governance-authoring`（由 dmc spec 选择），
  走「无独立 active spec 的治理任务」路径。代价是本 spec 的
  `spec.root-skill.single-target` 机械保护未生效，只剩 root skill 的
  `project.governance.authoring-required` 与 governance plane 逐次确认两层。
- dmc 收尾后若要把本 spec 设为 active，`status` 已是 `confirmed`，无需再改文件。
