---
status: done
created: "2026-10-02"
---

# AAF 效果驱动路由（GE → 路由）

> 2026-12-26 校准：2026-12-20 重构移除了技能数据行 / DataRegistry / Fragment / 执行策略层。
> 本文的效果路由本体仍在现行实现里（`UGETriggerComponent_Assembly::StaticEffectRoutes`、
> `EffectRouteTable`、`UGA_AssemblyEventRouter` 双委托 + 周期委托、`bTriggerOnce`），引用行号可能漂移；
> 涉及 `FAssemblyAbilityTrigger`「与行一比一数据化」（`specs/aaf-named-slots.md`）的段落已随行体系作废。
> 现行插件总览见 `Plugins/AssemblyAbilityFramework/Docs/AGENTS.md`。

## 做什么

让「GE 被应用」成为 `UGA_AssemblyEventRouter` 的触发源，与现有的 `Event → Event` 路由并列：

- 新增规则类型 `FAssemblyEffectRoute`，条件集按引擎
  `UAbilityTask_WaitGameplayEffectApplied` 的过滤方式对齐。
- **两个观察入口都挂**：`OnActiveGameplayEffectAddedDelegateToSelf`（GE 应用到我）与
  `OnGameplayEffectAppliedDelegateToTarget`（我施加给他人），两条路径复用同一套规则求值。
- 路由载体仍是挂在 GE 资产上的 `UGETriggerComponent_Assembly`；**授予载体 GE 即启用其
  规则批次，移除即停用**，规则不需要运行时增删 API。
- 载体 GE 只承载规则，**既不是触发源也不是被触发者**。

### 附：统一两条路由的容器形态（2026-10-03 追加）

**动机 —— 按调用频率重新评估，发现优化投反了**：

| 触发源 | 典型频率 |
|---|---|
| `GameplayEvent` | 离散事件（技能命中、状态切换），中低频 |
| GE 应用（Instant）| 每次伤害 / buff 结算 |
| **GE 应用（Periodic）** | **每个 period tick** —— `period=0.1s` 的 DoT 即每秒 10 次；10 个 DoT 单位 = 100 次/秒 |

即**最热的路径（效果路由）在 O(N) 遍历，最冷的路径（Event 路由）却享受着 O(1)**。

**单次匹配成本也不对等**：Event 路由只需 N 次 `FGameplayTag` 相等比较（FName 级，纳秒）；
效果路由需 4 组 `RequirementsMet`（`HasAll` / `HasAny` + 可能的 `TagQuery` 表达式树求值）。

**改动**：

- `TMap<FGameplayTag, TArray<FAssemblyTriggerSpec>> DispatchTable` →
  `TArray<FAssemblyTriggerSpec> TriggerTable`
- **删除** `TMap<FActiveGameplayEffectHandle, TArray<FTriggerLocation>> GEHandleIndex` 与
  `struct FTriggerLocation` —— 二者存在的唯一理由是"从 map 按 tag 反查再删"，数组化后中间层消失
- 注册 / 注销 / 派发 / DebugDump 四处逻辑与效果路由同构

**关于顺序（审查纠正）**：数组化的顺序收益**仅限全表遍历路径**（`DebugDumpTable`、`EndAbility`
清理），那里由不确定变为确定。**派发顺序不受影响** —— 一次 `DispatchEvent` 只命中
`ListenTag == EventTag` 的条目，而旧实现 `DispatchTable.Find(EventTag)` 返回的是**单个 tag 下的
数组**，其顺序本就是注册序，与 TMap 的 tag 间迭代顺序无关。

**保留的代价**：Event 路由 O(1) → O(N)，N 为 trigger 规则数。若将来 trigger 规则数达千级，
两条路应一起上索引（届时是同一套方案）。

### 引擎依据（UE 5.9，已对源码逐条确认）

> 引擎根目录不写入本文件，由 `harness/scripts/resolve_engine.py` 解析。以下引用
> GameplayAbilities 模块内相对路径与行号。

**过滤条件全集**（`AbilityTask_WaitGameplayEffectApplied.cpp:23-107`，按引擎求值顺序）：

| # | 条件 | 取值来源 |
|---|---|---|
| 1 | `Filter.FilterPassesForActor(AvatarActor)` | `Target->GetAvatarActor_Direct()` |
| 2 | `SourceTagRequirements.RequirementsMet(CapturedSourceTags)` | 源 tag 快照 |
| 3 | `TargetTagRequirements.RequirementsMet(CapturedTargetTags)` | 目标 tag 快照 |
| 4 | `AssetTagRequirements.RequirementsMet(AllAssetTags)` | `SpecApplied.GetAllAssetTags()` |
| 5 | `GrantedTagRequirements.RequirementsMet(AllGrantedTags)` | `SpecApplied.GetAllGrantedTags()` |
| 6 | 四组 `*TagQuery.Matches()` | 同 2~5 的容器 |

**5.9 实际签名**（`AbilityTask_WaitGameplayEffectApplied_Self.h:37,54`）已含
`AssetTagRequirements` / `GrantedTagRequirements` 两组 —— 因此**无需另设「按 GE 身份过滤」
维度**，该语义由 AssetTags 条件覆盖。

**单结构体即双轨**：`FGameplayTagRequirements` 含
`RequireTags` / `IgnoreTags` / `TagQuery`（`GameplayEffectTypes.h:1523-1553`），
且 `RequirementsMet` 一并求值三者（`GameplayEffectTypes.cpp:1165-1172`）：

```cpp
const bool bHasRequired = Container.HasAll(RequireTags);
const bool bHasIgnored  = Container.HasAny(IgnoreTags);
const bool bMatchQuery  = TagQuery.IsEmpty() || TagQuery.Matches(Container);
return bHasRequired && !bHasIgnored && bMatchQuery;
```

所以无需像引擎那样开 `_Query` 双函数，一个 `FGameplayTagRequirements` 同时承载快路径与
强路径。

**观察入口**（`AbilityTask_WaitGameplayEffectApplied_Self.cpp:53-57` 等）：

```cpp
OnGameplayEffectAppliedDelegateToSelf           // GE 被应用（Self 视角）
OnGameplayEffectAppliedDelegateToTarget         // 我施加给他人（Target 视角）
OnPeriodicGameplayEffectExecuteDelegateOnSelf   // 周期效果被执行（受 ListenForPeriodicEffects 开关）
```

注：`FActiveGameplayEffectEvents`（`GameplayEffectTypes.h:996-1002`）只有
`OnEffectRemoved` / `OnStackChanged` / `OnTimeChanged` / `OnInhibitionChanged`，
**无 Executed 委托** —— 「执行」只能走 ASC 的周期执行委托。

**引擎的同类防递归 —— 本项目明确不采用**（`AbilityTask_WaitGameplayEffectApplied.h:68-69`、
`.cpp:88-107`）：

> If we are **in the process of broadcasting**, we do not allow a GameplayEffect class to
> trigger application of another instance of the same class.

引擎用 `TArray<TSubclassOf<UGameplayEffect>> BroadcastingEffectStack` 在 `BroadcastDelegate`
前后压栈/弹栈，拦截"同一 GE 类在同步调用栈上重复出现"。

**决定：不照搬该限制。** 它按 **GE 类**硬拦，会挡掉合法语义 —— 概率性触发（如"命中时 X%
概率再次触发同类效果"）下，同名 GE 的递归正是期望行为。防环改由配置纪律 +
`MaxEventsPerFrame` / `TryConsumeEventSlot()` 的帧事件预算兜底；需要显式链深限制时使用
`FAssemblyChainContext::ChainDepth`。

### 设计要点

- **规则不设「监听哪个 GE」字段**：条件即全部语义，`AssetTagRequirements` 已可表达
  「效果自身是什么」。
- **双观察入口**：Self 与 Target 两条委托都挂，共用同一份 `EffectRouteTable` 与求值函数。
  规则表不区分来源视角 —— 条件集（含 `SourceActorClass` 与四组 tag 条件）本身已能表达
  「谁对谁」。
- **角色互斥**：`OnAnyGEAdded` 查得 `UGETriggerComponent_Assembly` 即走注册分支并 return，
  故载体 GE 不进入匹配分支，自指递归在结构上不可能。
- **规则表无 key**：`EffectRouteTable` 为数组，每次 GE 应用全量求值（O(N)），接受该代价；
  **同批派发无顺序契约**。
- **重入安全**：派发会触发新 GE → 重入并可能向表中**追加**规则 → 数组重分配会使遍历中的引用
  失效。解法：求值阶段只收集命中规则的**拷贝**，派发阶段遍历拷贝执行（快照语义 —— 派发期间
  规则被注销不影响本批次）。
- **周期委托按需挂载**：仅当表内存在 `bListenForPeriodicEffects == true` 的规则时才挂
  周期执行委托，不再需要时解绑。
- **注销**：按 `GEHandle` 遍历 `EffectRouteTable` 删除（O(N)，N 小），不扩展
  `GEHandleIndex`（现有 `FTriggerLocation` 保持只管 Event 路由）。

## 已核实的引擎行为（2026-10-02，UE 5.9）

### 自施加会双触发 —— 确认存在，须去重

`AbilitySystemComponent.cpp:1193-1202`：

```cpp
UAbilitySystemComponent* InstigatorASC = Spec.GetContext().GetInstigatorAbilitySystemComponent();

// Send ourselves a callback
OnGameplayEffectAppliedToSelf(InstigatorASC, *OurCopyOfSpec, MyHandle);

// Send the instigator a callback
if (InstigatorASC)
{
    InstigatorASC->OnGameplayEffectAppliedToTarget(this, *OurCopyOfSpec, MyHandle);
}
```

目标侧走 Self、源侧走 Target。当 `InstigatorASC == this`（自己施加给自己，且 EffectContext 里
设了 instigator）时，**同一个 ASC 的 Self 与 Target 两个委托都会触发** → 规则被求值两次。
头文件注释（`AbilitySystemComponent.h:520`）写的是 "applied to someone else"，但实现中
**没有** `this != InstigatorASC` 的排除。

**去重要求**：Target 路径须跳过 `Target == this`，或在求值层按
`FActiveGameplayEffectHandle + 规则索引` 去重。

### 周期执行结构完全对称（`GameplayEffect.cpp:4724-4730`）

```cpp
UAbilitySystemComponent* SourceASC = ActiveEffect.Spec.GetContext().GetInstigatorAbilitySystemComponent();
Owner->OnPeriodicGameplayEffectExecuteOnSelf(SourceASC, ActiveEffect.Spec, ActiveEffect.Handle);
if (SourceASC)
{
    SourceASC->OnPeriodicGameplayEffectExecuteOnTarget(Owner, ActiveEffect.Spec, ActiveEffect.Handle);
}
```

同一套去重逻辑必须**同时覆盖周期路径**。另注：周期委托只对 Duration + Period 的 GE 触发，
Instant GE 不走此路径。

### 周期委托 Self / Target 均存在（`AbilitySystemComponent.h:526-530`）

```cpp
/** Called on server whenever a periodic GE executes on self */
FOnGameplayEffectAppliedDelegate OnPeriodicGameplayEffectExecuteDelegateOnSelf;
/** Called on server whenever a periodic GE executes on target */
FOnGameplayEffectAppliedDelegate OnPeriodicGameplayEffectExecuteDelegateOnTarget;
```

### `IsDataValid` 可用于组件级校验（`GameplayEffectComponent.h:73-79`）

```cpp
#if WITH_EDITOR
	UE_API virtual EDataValidationResult IsDataValid(class FDataValidationContext& Context) const override;
#endif
```

空条件校验放**组件级**；覆写时调用 `Super::IsDataValid(Context)` 以保留"同类组件唯一"的
默认检查。

### 执行只在服务器

`GameplayEffectComponent.h:57`："GE's can only Execute on ROLE_Authority" —— 与 Router 的
`NetExecutionPolicy = ServerOnly`（`UGA_AssemblyEventRouter.cpp:13`）一致，无需额外的
authority 分支。

### 5.8 / 5.9 双版本核实（行号对照）

本机可用的两个引擎（5.8 Launcher 安装、5.9 源码构建，路径均由 `resolve_engine.py` 解析）
逐条比对，**该套 API 在两版完全一致**：

| API | UE 5.8 | UE 5.9 |
|---|---|---|
| `OnGameplayEffectAppliedDelegateToTarget` | `AbilitySystemComponent.h:521` | `:521` |
| `OnPeriodicGameplayEffectExecuteDelegateOnSelf` | `:527` | `:527` |
| `OnPeriodicGameplayEffectExecuteDelegateOnTarget` | `:530` | `:530` |
| `AssetTagRequirements` / `GrantedTagRequirements` | `AbilityTask_WaitGameplayEffectApplied.h:32,34` | 同 |
| `BroadcastingEffectStack`（存在但**不采用**，见上文）| 同文件 `:69` | 同 |
| `FGameplayTagRequirements::TagQuery` | `GameplayEffectTypes.h:1537` | `:1537` |

UE 5.7 未安装在本机，未实测；但 `BroadcastingEffectStack` 的注释声明该能力 "as of UE 5.7"，
可推断 5.7 已具备同一套机制。

### 三个委托的第一参数语义各不相同（易踩）

| 委托 | 第一参数 | 触发条件 | 广播点 |
|---|---|---|---|
| `OnActiveGameplayEffectAddedDelegateToSelf` | **Owner**（自己）| **只 duration GE** | `GameplayEffect.cpp:4678` |
| `OnGameplayEffectAppliedDelegateToSelf` | **Source**（源）| 含 Instant | `AbilitySystemComponent.cpp:2186` |
| `OnGameplayEffectAppliedDelegateToTarget` | **Target**（目标）| 含 Instant | 同文件 `:2178` |

**推论**：载体注册只能走 Added 委托（只对 duration GE 触发，"载体必须持续"由委托语义天然保证，
无需额外检查）；效果路由匹配必须走两个 Applied 委托（含 Instant）。自施加重触发也源于此 ——
自施加时 `:2186` 与 `:2178` 都会广播，故 Target 路径需跳过 `Target == 本 ASC`。

### 引擎 `Filter` 参数不适合做资产配置

`FGameplayTargetDataFilterHandle` 的内部成员是裸
`TSharedPtr<FGameplayTargetDataFilter> Filter`（`GameplayAbilityTargetDataFilter.h:89`），
**不是 `UPROPERTY`、不参与序列化** —— 配在 GE 资产上存不下来。引擎自身也只把它当运行时参数
（`AbilityTask_WaitGameplayEffectApplied.h:26` 的非 `UPROPERTY` 成员）。

因此本实现改用可序列化的 `SourceActorClass`，并在 `RouteMatches` 中以
`Spec.GetContext().GetInstigator()` 取源 Actor（与引擎"以 Source ASC 的 Avatar 过滤"语义一致）。

## 不做什么（边界）

- **出口动作类型扩展**：本期出口维持 `TriggerTag + Modifiers`；「直接施加 GE」等动作类型
  维度后置。
- **载体 GE 可被监听**：以组件存在性做角色互斥，不支持载体被效果路由捕获；载体自身的生效/
  失效由其他通道处理（GA 侧主动派发、Cue 等）。
- **GE 移除（Removed）作为触发源**：`OnEffectRemoved` 存在，但本轮不做。
- **按属性/自定义匹配**：引擎 `FGameplayEffectQuery` 的 `ModifyingAttribute` 等维度不纳入。
- **改动 `FAssemblyAbilityTrigger`**：其定位是与引擎 `FAbilityTriggerData` 一比一数据化
  （见 `specs/aaf-named-slots.md` B2 终稿），不得混入效果路由字段。

## 涉及工作流

- `agent-parallel-work`：Coder/Reviewer 分离实现，Reviewer 只读，审查清单 = 本 spec 全部
  验收项 + root skill 机械约束。
- 本需求属于治理开发（新增 spec 与路由契约），构建阶段已通过受保护 state 选择
  `governance-authoring` 完成 spec 编写；实现阶段按 `required_skills` 切回
  `agent-parallel-work`。

## 验收标准（机器可判优先）

### 已实测通过

- [x] **编译 0 error** —— `build_editor.py` 两次通过：
  - `sha256:804d9cb3…`（313 files）· 2m33s
  - `sha256:775fcc72…`（313 files，清理冗余后重编）· 57s
  - 凭证已写入 `Saved/harness_last_build.json`（`status: success`）

### 静态审查通过（两轮独立 Explore agent 全文件覆盖），运行时行为待实测

> 以下条目已由两轮独立只读审查逐条勾稽（累计 9 项发现全部修复），但**尚未在编辑器/游戏内做运行时验证**。
> 勾选前需实测。

- [ ] Self 与 Target 两个观察入口均可触发规则
- [ ] 载体 GE 上的 `StaticEffectRoutes` 在授予后生效、移除后清理，`bTriggerOnce` 状态随条目
      一并回收
- [ ] 四组 tag 条件与 `SourceActorClass` 各自可独立生效；`TagQuery` 字段填值时参与求值
- [ ] `bListenForPeriodicEffects` 为 true 时周期效果每次执行都参与求值；为 false 时仅应用时
      求值一次
- [ ] 规则命中后事件派发给 Router 所属 ASC 的 Avatar，与现有 Event 路由一致
- [ ] 自施加（target == source）时规则只被求值一次，不重复派发（应用路径与周期路径均如此）
- [ ] 派发过程中新注册的规则不导致遍历失效（重入安全）
- [ ] **不做 GE 类级防递归**：同名 GE 的递归应用可正常派发、不被拦截
- [ ] 挂路由组件的 GE 不进入匹配分支
- [x] **现有 Event 路由行为零变化（回归）** —— 已由独立 Explore agent 专项复核，**8 项全部通过**：
      同一 GE 注册多条 trigger、多条规则共享同一 `ListenTag`（绑定唯一 + 仅在该 tag 无规则时解绑）、
      按 handle 精确注销（`AffectedTags` 收集先于 `RemoveAll`）、`MaxFanOutCount` 限额、
      快照语义、补扫与清理覆盖、数组化顺序差异、无遗留符号
- [ ] 空条件规则（`SourceActorClass` 与四组 tag 条件全空）被 Validator 判 Invalid

## 实现状态

- 实现文件：`FAssemblyEffectRoute.h`（新建）、`UGETriggerComponent_Assembly.{h,cpp}`、
  `UGA_AssemblyEventRouter.{h,cpp}`、`Docs/AGENTS.md`
- 审查：两轮独立 Explore agent，累计 **9 项发现全部修复、无 defer**
  （首轮 F1–F5；次轮 1 中危 —— `EndAbility` 未解绑周期 Target 委托 —— + 3 低危）
- 采纳的用户决策：**不做 GE 类级防递归**（概率性触发下同名 GE 递归是合法语义）
- 编译：✅ 通过（见上）
- 运行时验证：⏳ 未做

### 容器统一（2026-10-03 追加，已完成）

- `DispatchTable`（`TMap<ListenTag, TArray<Spec>>`）→ `TriggerTable`（`TArray<Spec>`），与
  `EffectRouteTable` 同构
- **删除** `GEHandleIndex` + `struct FTriggerLocation`（反查索引不再需要）
- 编译：✅ 三轮通过（`sha256:ade6f155…` 1m2s、`sha256:0798eeb3…` 41s）
- 审查：独立 Explore agent 专项复核 Event 路由回归，**8 项全部通过，无回归**
- 顺带修正：`DispatchEvent` 的 `EventTarget` 解析提到循环外（与 `MatchEffectRoutes` 一致）
- 审查纠正了 spec 初稿的一处错误表述：派发顺序在旧实现里**本就是注册序**，数组化的顺序收益
  仅限全表遍历路径

## 爆炸半径

- 允许改动：`Plugins/AssemblyAbilityFramework/**`（含 Docs、Config、Source）
- 禁止改动：`Source/cba_game/**`、其它 `Plugins/*`、`harness/**`、其它 specs、
  `Config/Default*.ini`、`Content/**`

## 契约（需同步写入 `Docs/AGENTS.md`）

1. **路由组件互斥**：挂了 `UGETriggerComponent_Assembly` 的 GE 是规则载体，不可作为效果
   路由的触发源。
2. **载体必须持续**：Instant GE 不能承载路由规则（无监听窗口），沿用现有拒绝逻辑并 Warning。
   被匹配的 GE 可以是 Instant。
3. **Router 只路由，不决定去向**：规则命中后事件**固定派发给 Router 所属 ASC 的 Avatar**；
   事件被谁消费、效果最终施加给谁，全部由响应该事件的 GA 决定。规则**不得表达「把效果给谁」**。
4. **同批派发无顺序保证**：一次 GE 应用命中多条规则时，派发先后不构成契约，规则不得依赖
   与其他规则的先后关系。
5. **条件不可全空**：全空规则等价于「任何 GE 生效都触发」，视为配置错误。
6. **不做引擎机制事件**：效果的对外表达使用领域事实命名（如 `Event.Damage.BurnTick`），
   不得使用 `Event.Effect.Executed.*` 之类暴露 GE 资产的命名。
7. **不做 GE 类级防递归**：Router 不按 GE 类拦截递归 —— 概率性触发（"命中时 X% 概率再次触发
   同类效果"）等同名 GE 递归是合法语义，硬限制会挡掉它们。防环靠配置纪律与
   `MaxEventsPerFrame` 事件预算兜底；需要显式链深限制时用 `FAssemblyChainContext::ChainDepth`。

## 开放问题（进入 build 前须关闭）

- **UE 5.7 的 API 可用性**：5.8 与 5.9 已逐条核实通过（见上文对照表），本机未安装 5.7，
  未实测。实现前建议在 5.7 环境编译验证一次（若项目实际有 5.7 目标）。
（无未闭合项 —— 原「规则全空的判定方式」已随 `SourceFilter` 改为 `SourceActorClass` 而闭合：
`SourceActorClass != nullptr` 或四组 tag 条件任一非空即视为有条件，全空判 Invalid。）
