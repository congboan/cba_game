# 项目长期约定

## 编辑器启停纪律（2026-12-06 用户明确要求）

- **改完 C++ 必须先停编辑器、再启动**，两步都走 Rider 的 run configuration。
  直接在旧实例仍运行时再 run，会启动**第二个编辑器实例**（两个编辑器同时打开同一项目）。
- **热重载（Live Coding）完全禁止**。编译前必须让编辑器退出，走完整编译 + 重启。
  Live Coding 的类重载会让组件/接口状态异常。
- 判定是否误走热重载：编辑器日志出现 `HotReload took ...` 或 `Re-instancing ... after reload`
  即说明路径错误，必须停掉重来。

## Git 提交惯例
- Commit message 使用中文或中英双语，不用纯英文。

## UI 框架架构决策（2026-08-06）
- 方向：通用插件 SettingsFramework（MVVM 重写 GameSettings，功能 1:1 保留），不引入 GameSettings 插件
- 分层：DataAsset 定义 → USettingViewModelBase 树 → ListView 条目绑定（W_SettingsEntry_*）
- 值存储注入式（反射路径 BindingPath），插件不依赖项目类型
- Spec 2 待定：UI 骨架（CBAActivatableWidget 等）

## AAF 技术方向（2026-08-27 审阅）
- Fragment 全虚函数镜像架构否决（违反 ISP、语义冲突无裁决）；转具名插槽组合（Type Object+Strategy）
- Row 即运行时唯一真相源；不做编辑器 bake；预载缓存放授予期（runtime bake at grant time）
- OnSpawn 补 Lyra 四重守卫；NetSecurityPolicy 默认 ClientOrServer
- 暂缓项：激活组、失败消息总线、EventRouter queue-flush 化

## AAF 动态创建（2026-08-27 定案）
- 目的：JSON 等格式动态创建 GA；GA 类只承载机制；绑 CDO 的机制=冲突项
- Fragments 单数组(TInstancedStruct<FAssemblyFragmentBase>)，成本/冷却皆片；ExecutionStrategy 单槽不并入
- 引擎事实：四冷却函数漏斗于 GetCooldownGameplayEffect()；覆写 getter 即收敛，无双结算
- HandleGameplayEvent 双通道(触发表父链上溯+委托广播)；缺口=Row 无法声明触发 → B 方案必做(RespondToTags+Router 反查直激去重)
- N5 AssetTags 同批必做；N7 选双端对称 Give 契约(Spec.SourceObject 不复制)
- 队列：X-1 更名迁移 / X-2' 冷却片 getter 收敛(顺带灭 A1 平行容器) / B1 / B2；待拍板：B3 ToJson、A2 尾奏上浮
- Agent spawn 真因=客户端 stdin 截断(column 430)→abort，非「无 adapter」；已补入
  no-modeled-effects，子 agent 调用实测受全局 PreToolUse 约束（2026-09-10 探针实证）
- build_editor 成功态偶发误抛 exit6

## DMC5 资产：骨架不可再生（2026-10-27 实证）

- **Skeleton 一旦重导就可能漂移**：同一份 Nero FBX，Blender 读到 **660 骨**，
  UE 只落 **647 骨**（差 13 根 = `__part0_root` 孤儿子树：Chest / 左右肩 / 肩甲）。
  已核实这 647 根共有的骨的**父关系 0 处不同**，主形变链
  `root→Hip→Waist→Stomach→Chest→Neck→Neck_Middle→Head` 完全忠实。
- 因此：**三个 Skeleton 视为固定资产，永不再生成**。以后换网格只换 mesh，
  导入时必须显式传 `skeleton=<现有骨架>`；重建骨架会让 1777 段动画断绑。
- 重建 Materials 目录是安全的；重建 Skeleton **不安全**，两者不要混为一谈。
- 唯一会造成骨集变化的是换源 FBX 或换导入管线参数（`offset_rotation`、
  `CombineSkeletalMeshesBehavior` 等）。改这些参数前先想清楚骨架会不会跟着变。

## ue-editor MCP 规模基线（2026-11-22 实测，替换 5.8 时期「只有 3 个工具」的记忆）
- server `unreal-mcp` **5.9.0-0**：**70 个顶层工具** + **120 个 toolset / 1991 个工具**，合计 2061
- 两层结构：顶层工具靠 `tools/list`（或 `ToolSearch` 按名），`list_toolsets` **只列 toolset**
  → 「list_toolsets 里没有」不等于「MCP 没有」。检索不到时用 `tool_names` 取 schema 再真调一次
- FBX 导入选路（2026-11-22 实测四路径，head 世界 Z 为准）：
  **FbxFactory 动画专用路 = 正确解**：`FbxImportUI` + `mesh_type_to_import=FBXIT_ANIMATION`
  + `import_mesh=False` + `import_animations=True` + `ui.skeleton=<现有骨架>`
  + `anim_sequence_import_data.import_uniform_scale=100` → 只产 1 个 AnimSequence、
  名字等于 `destination_name`、单位正确（169.33）、约 2 s/个
  - `SkeletalMeshToolset.ImportFile`（Interchange，克隆项目管线栈）单位也对，但每个都多产一个
    SkeletalMesh（`bImportOnlyAnimations` 硬编码 false），要删
  - `ImportAnimationOnly` / Interchange 动画专用 / FbxFactory 不设 scale → 全部 1.69（**丢 ×100**）
  - 烘焙产物是「米制数值 + 声明 UnitScaleFactor=1.0(cm)」，所以导入端必须补 ×100
- 动作命名：`AS_Nero_` + 动作名去掉角色前缀（`pl0000_BR_Reload`→`AS_Nero_BR_Reload`）。
  动作名靠 CLI `motnames <motlist>`（输出 `index|motNumber|name|frames|fps`），
  `motionNNN` 就是 index；映射存在 `Saved/motion_names.json`
- Python 里 Interchange 属性名**没有 `b_` 前缀**（`convert_scene_unit` / `import_uniform_scale`）；
  `Content/Python/dmc_importer.py:120` 写的是 `b_convert_scene_unit`，一直静默 AttributeError
- 证据：`EditorToolsetHelpers.cpp:361/402`、`SkeletalMeshToolset.cpp:39-56`；详见当日日志

## 环境事实（2026-10-25 实证）
- **裸 `python` 缺 PyYAML**（系统 3.13.1）。用它跑 `scope_guard.py --context` 会让全部 frontmatter
  解析失败，假报 `root_skill.invalid` + 一批 `source.frontmatter_invalid`，退出码 2、15 个 error。
  正确解释器：`C:/Users/congb/.workbuddy/binaries/python/envs/default/Scripts/python.exe`。
  看到 root skill / spec 集体"frontmatter 缺失"时先查解释器，不要真去修治理源。
- `.codebuddy/settings.json` 的 hook 命令写的是裸 `python`，由客户端用自己的 PATH 解析；
  手动复现 hook 行为时必须显式指定上面那个解释器，否则结论会相反。

## 引擎升级 / 重新生成项目（2026-12-12 实证）
- **源码引擎重新注册会换 GUID**：同一 `E:\UnrealEngine`（5.9.0）历史上出现过
  `{18279027-…}`、`{21868A7F-…}`、`{9A6F213A-4B58-062A-4D3D-C0A3E6110678}` 三个 GUID。
  `.uproject` 的 `EngineAssociation` 不同步 → `resolve_engine.py` 报
  `association_not_registered`，`build_editor.py` 直接找不到引擎。
  当前真值只有一处：HKCU `Software\Epic Games\Unreal Engine\Builds`，
  用 `harness/scripts/resolve_engine.py --list --json` 读，不要凭记忆填。
- **build_editor.py / launch_editor.py 必须在沙箱外跑**（`dangerouslyDisableSandbox: true`）。
  沙箱内 UBT 的原生执行器 spawn `cl.exe` 被拒（exit 5），表现成
  `UBT Exit Code: 6` + 日志只有 `Compile [x64] X.cpp [NoUba]: Exited with error code 5`、
  **没有任何 cl 诊断文本**。这不是代码错、也不是代理变量问题（剥 `https_proxy` 后仍失败）。
  直接跑 `UnrealBuildTool.exe`（不传 `-NoUBA`）会走 UBA 内嵌执行从而成功，容易误判成
  「build_editor 有 bug」。
- `UBT -ProjectFiles` 后 `.sln` / `.slnx` 若 mtime 没变，是内容等价未重写，不代表生成失败。
  5.9 把 game/editor target 的源文件合进同一个 `cba_game.vcxproj`，
  `.sln` 里**不会**出现独立的 `cba_gameEditor` 项目；判据是
  `grep cba_gameEditor Intermediate/ProjectFiles/cba_game.vcxproj` 有命中。
- 5.9 移除了 `WidgetAnimationToolset`（只剩 `WidgetStaticAnalysisToolset`）；
  `cba_gameEditor` 模块依赖 `ToolsetRegistry`，uproject 需显式声明该插件否则 UBT 警告。
- 引擎升级后首次 `launch_editor` 会卡在 `Content/Python` venv 重建
  （`Engine python 3.13.17 incompatible with venv 3.11.8`），表现为 300 s 超时 + 空 stdout 日志；
  此时 `Saved/Logs/cba_game.log` 已跑到 MCP server 监听 8000，工程本身没问题。
- **StructUtils 已在 CoreUObject 里**，不是插件：头文件在
  `Engine/Source/Runtime/CoreUObject/Public/StructUtils/`；`Engine/Plugins/Experimental/StructUtils`
  只剩两个空模块（`DeprecatedEngineVersion: 5.5`、`EnabledByDefault: false`、给 LiveLinkHub 用）。
  项目侧正确写法：Build.cs 不写 `"StructUtils"` 模块依赖（有 CoreUObject 就够），
  uplugin 不写 `StructUtils` 插件依赖；`#include "StructUtils/InstancedStruct.h"` 不用改。

## CommandPawn 俯视控制（2026-12-27 定案）
- `ACBACommandPawn` = 玩家侧**不可见指挥壳**（选中单位 → 下指令的载体），不是局内单位；**ASC 走 PlayerState（Lyra 模型，不自持；12-27 下午从自持改回）** + `UGameplayCameraComponent`，**无移动组件**；`bReplicateMovement=false`（位置纯客户端本地，用于推屏）。建筑工/塔等是独立 Actor 各自持 ASC。`AS_Control` 由 `PDA_Survival->AbilitySets` 授予 PlayerState ASC。
- 相机走 GameplayCameras、不写相机 C++：**WC3 固定朝向**（`CR_SurvivalFollow` = `SetRotationCameraNode(-55.5,0,0)` + `OffsetCameraNode(CameraPose)`；跟随取组件世界变换 = CommandPawn）。`CV_BoomOffset`（Vector3d）存半值 `-Distance/2` 补偿 StateTreeCameraDirector 下 2× 偏移（根因未定位，修后改回全值）；`GA_CameraZoom_AS` 硬编码变量对象路径是已知债务。
- 输入 → InputTag → ASC → GA 即命令层（**InputAction 绑定只把 handle 入队，真正 TryActivate 在 `ProcessAbilityInput`，Lyra 由 `ALyraPlayerController::PostProcessInput` 驱动**）；控制集 `AS_Control` = `GA_Select_AS`（**LocalOnly**，只做左键选中：点选 + 拖拽框选，按下记点 → `UAbilityTask_WaitInputRelease` 等松手，位移 < 6 px 点选（`PickCursorTarget`）否则屏幕矩形框选（`CBACommand::PickUnitsInScreenRect`）→ 写 CommandPawn 的 `UCBASelectionComponent`，本地状态不复制）+ `GA_ContextCommand_AS`（**LocalPredicted**，继承 `UCBAGameplayAbility_Command`：右键输入 → 拾取 + 读组件选区 → `IssueCommand`：远程客户端走 GAS TargetData RPC `CallServerSetReplicatedTargetData`，房主/单机即时 `DispatchCommandTargetData`；服务器实例 `BeginWaitCommandTargetData` 等 `AbilityTargetDataSetDelegate` 回调分发 `SendStateTreeEvent`）+ `GA_CameraZoom`（MaxDistance=1650/MinDistance=1100 线性六档）+ `GA_CameraEdgeScroll`（EdgeMargin/PanSpeed）。命令 RPC 胶水在 `UCBAGameplayAbility_Command`（通用 `UCBAGameplayAbility` 不含命令逻辑）；客户端不再有 `Command.Context` 内部事件（`SendContextCommand`/`ReadCommandEvent`/`bTriggerOnCommandContext` 已删），`Command.Context` 仅作单位 StateTree 事件 tag。`FCBACommandTargetData` 含 `Units` 并有 `NetSerialize` + `WithNetSerializer`。命令链路见 `specs/command-pawn.md`。
- **PlayerState ASC 的 ensure 坑**：`UAbilitySystemComponent::InitializeComponent` 会 `InitAbilityActorInfo(Owner, Owner)`（avatar 默认=PlayerState 自己, AbilitySystemComponent_Abilities.cpp:79-85）；`ACBAPlayerState::PostInitializeComponents` 必须照 Lyra（LyraPlayerState.cpp:167-172）补 `AbilitySystemComponent->InitAbilityActorInfo(this, GetPawn())`，否则首次绑 Pawn 时 `PawnExtension::InitializeAbilitySystem` 撞 `ensure(!ExistingAvatar->HasAuthority())`（ExistingAvatar=PlayerState）。
- **调试冻结**：Rider debug session 下 ensure 会 `PLATFORM_BREAK()` 冻住编辑器（`CheckEnsureFailed` → `bResult && GEnsureBreakEnabled`，AssertionMacros.cpp:942-975；表现同断点，MCP 挂死）。项目已在 `Config/DefaultEngine.ini` `[ConsoleVariables] core.EnsureBreakEnabled=0`（ensure 仍写 Error 日志，不中断）。MCP 挂起先查 `xdebug_get_debugger_status`/`get_threads` → suspended 读栈 → `RESUME`。
- 边缘推屏 = `GA_CameraEdgeScroll_AS`（OnSpawn 常驻 LocalOnly，业务逻辑在 `UFUNCTION() OnEdgeScrollTick`）+ 通用 `UAbilityTask_Tick_AS`（`Script/Gameplay/AbilityTask/`，只做 `SetIsTickingTask(true)` + `TickTask` 广播顶层 `event FOnAbilityTaskTick(float)`，GA 侧 `OnTick.AddUFunction(this, FName("..."))`）；AS 顶层 `event`/`delegate` 由预处理器生成多播/单播结构（`AddUFunction`/`Broadcast`/`ExecuteIfBound`）；依赖启用 `AngelscriptGAS` 插件 + `UCBAGameplayAbility::OnGiveAbility` 补 `OnSpawn` 自动激活。
- **命名规范**（`specs/asset-naming.md`，2026-12-27 定案）：`[前缀]_[Name][_Descriptor][_Variant]`；单个资产只允许一个类型前缀（禁止 `BP_GA_`）；Epic 通用表（BP_/WBP_/ABP_/SM_/SK_/T_/AS_=Animation Sequence…）+ Lyra 玩法域（B_/GA_/GE_/GCN_/AbilitySet_/IA_/InputTag…）+ 项目补充（CA_/CR_/CST_/VC_/IMC_/DA_/PDA_）；C++ = U/A/F/E + CBA；**AS 脚本文件名/类名 = 对应名字加 `_AS` 后缀**（`GA_CameraZoom_AS.as` ↔ `UGA_CameraZoom_AS`）；蓝图调参子类去掉 `_AS` 同名（`GA_CameraZoom`，父类 `UGA_CameraZoom_AS`）。遗留：`AS_Control`/`AS_Nero` 是 AbilitySet 却占用 `AS_`（与官方 Animation Sequence + DMC `AS_Nero_*` 冲突，Lyra 应 `AbilitySet_*`）。
- **AS 目录约定**：域优先 `Script/Gameplay/<域>/`（`Control`、`Camera`、`AbilityTask`、…），GF 专属 `<GF>/Script/<玩法名>/`；文件名/类名一律 `_AS` 后缀；新增插件 `Script` 根要重启编辑器（`MakeAllScriptRoots` 启动时固定）。
- **AS 改脚本不需要重启编辑器**（2026-12-27 实证）：编辑器脚本开发模式每 0.1s 轮询磁盘（`AngelscriptManager.cpp:1565-1601`），空闲编辑器走 `FullReload`（含 UPROPERTY 布局变更，约 3.07s，日志 `Full Reload: UGA_...`）；PIE/有 game world 时只允许 `SoftReloadOnly`（新 UPROPERTY/UFUNCTION 不生效并报 Error 保留旧代码，2651-2707）→ 改 AS 前先停 PIE，保存后等日志 reload 完成再动蓝图；只有**新增插件 Script 根**（`MakeAllScriptRoots` 启动固定）或初始编译失败才需重启。
- **Rider** 的 “AngelScript UE” 插件走 LSP（连编辑器 27099 类型库）；Rider 原生 Solution 视图/`search_symbol`/`get_file_problems` 不认 `.as`（用“文件”视图或 AngelScript Files 工具窗 + `angelscript_*` MCP）；改名/移动后重启 Rider 刷新 LSP 符号表；不用写 indexLayout。
- **严禁用编辑器 MCP 发 `QUIT_EDITOR`**（响应随进程退出丢失，调用挂死到用户中断；12-27 挂 29m38s → 任务计时 34m48s）；关编辑器走 Rider `xdebug_control_session(action=STOP, sessionId=…)`。


