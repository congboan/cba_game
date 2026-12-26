# AssemblyAbilityFramework — Tag Namespace 规范

本文件是 `Config/DefaultAssemblyAbilityTags.ini` 的命名空间规范说明（ini 第 5 行引用处）。
所有标签由 ini 声明，供项目侧通过 Project Settings → GameplayTags → Import Tags from Config
导入 `DefaultGameplayTags.ini` 后使用。

## 命名空间一览

| 命名空间 | 用途 | 例子 |
|---|---|---|
| `Event.*` | 链事件域：EventRouter 监听源 + GA 触发监听目标 | `Event.Attack.Hit`、`Event.Ability.Cast` |
| `Emit.*` | 技能发射身份；写在 GA 的 AssetTags 上随出向 GE Spec 注入，下游据此识别 GE 来自哪个技能（不再组成 DataRegistry Id） | `Emit.Fireball` |
| `Origin.*` | 资源/出处标识符 | `Origin.FrostArrow` |
| `State.*` | 控制状态类长效 GE 标签；配 Row.ActivationBlockedTags 或引擎 block/immunity 使用 | `State.Stunned`、`State.Silenced` |
| `Proc.*` | 被动概率触发身份（TriggerTag 侧） | `Proc.Crit`、`Proc.Bash` |
| `Talent.*` | 天赋树槽位 | `Talent.Ogre.S1` |
| `Buff.*` / `Debuff.*` | 增益/减益 GE 归属标识 | `Buff.Haste`、`Debuff.Burn` |
| `Cue.*` | GameplayCue 展示域 | `Cue.Fireball.Impact` |

已废弃（2026-12-20 重构移除，勿再登记）：`Fragment.*` meta tag 域；技能数据行（Row）与 DataRegistry 体系。

## 新增规则

1. 先确认归属 namespace 已存在；不存在时在 ini 新增父级声明行再挂子 tag。
2. 子段使用 PascalCase 分层（`Event.Damage.AreaDealt`），父级仅作聚合语义。
3. 需要代码常量时走 NativeGameplayTag（`Source/.../Public/AssemblyAbilityTags.h`
   的 `AssemblyAbilityTags` 命名空间），ini 与 native 二选一，禁止双源。
4. Trigger 配对纪律：TriggerTag 必须来自响应方真实监听的域（GA 的 AbilityTriggers / EventRouter 派发目标），
   ListenTag 必须与上游 SendChainEvent 的 EventTag 同字面量。

## 效果路由纪律（GE → 路由）

`UGETriggerComponent_Assembly` 除 `StaticTriggers`（Event → Event）外，还承载
`StaticEffectRoutes`（GE → Event）。后者条件集对齐引擎 `UAbilityTask_WaitGameplayEffectApplied`：
源 Actor 过滤 + 源/目标 tag 条件 + 被应用效果的 AssetTags / GrantedTags 条件（四组
`FGameplayTagRequirements` 各自内含 `TagQuery`，单结构体即覆盖 Requirements 与 Query 两种形态）。

| 规则字段 | 语义 |
|---|---|
| `SourceActorClass` | 源 Actor 类过滤（空 = 不限）|
| `SourceTagRequirements` | 源的 tag 快照（`Spec.CapturedSourceTags`）|
| `TargetTagRequirements` | 目标的 tag 快照（`Spec.CapturedTargetTags`）|
| `AssetTagRequirements` | 被应用效果**自身**的 tag（GE 资产 'Tags this Effect Has'）|
| `GrantedTagRequirements` | 被应用效果**授予目标**的 tag（'Grant Tags to Target Actor'）|
| `bListenForPeriodicEffects` | 周期效果每次执行是否也参与求值 |
| `bTriggerOnce` | 载体实例存续期内只触发一次 |
| `TriggerTag` / `Modifiers` | 出口：派发的触发身份 + 注入的数值修正 |

> `SourceActorClass` 不用引擎的 `FGameplayTargetDataFilterHandle`：其内部 `Filter` 是裸
> `TSharedPtr` 而非 `UPROPERTY`，不参与序列化，配置在 GE 资产上存不下来（引擎自身也只把它当
> 运行时参数）。故改用可序列化的类过滤。
>
> 三个 ASC 委托的第一参数语义各不相同（易踩）：`OnActiveGameplayEffectAddedDelegateToSelf`
> 给的是 **Owner**（自己）且**只对 duration GE 触发**；`OnGameplayEffectAppliedDelegateToSelf`
> 给的是 **Source**（源）；`OnGameplayEffectAppliedDelegateToTarget` 给的是 **Target**（目标）。
> 载体注册只能走前者，效果路由匹配必须走后两者（含 Instant）。自施加时后两者都会广播，
> 故 Target 路径需跳过 `Target == 本 ASC`。

纪律：

1. **路由组件互斥**：挂了 `UGETriggerComponent_Assembly` 的 GE 是规则载体，**不可作为效果路由
   的触发源**。载体自身的生效/失效需由其他通道处理（GA 侧主动派发、GameplayCue 等）。
2. **载体必须持续**：Instant GE 不能承载路由规则。载体走
   `OnActiveGameplayEffectAddedDelegateToSelf` 被 Router 读取，而该委托只对 duration based GE
   触发，故"载体必须持续"由引擎委托语义天然保证。
3. **Router 只路由，不决定去向**：规则命中后事件**固定派发给 Router 所属 ASC 的 Avatar**；
   事件被谁消费、效果最终施加给谁，全部由响应该事件的 GA 决定 —— 规则**不得表达「把效果给谁」**。
4. **同批派发无顺序保证**：一次 GE 应用命中多条规则时，派发先后不构成契约，规则不得依赖与其他
   规则的先后关系。
5. **条件不可全空**：类过滤与四组 tag 条件全空等价于「任何 GE 生效都触发」，视为配置错误
   （组件 `IsDataValid` 判为 Invalid，编辑器即时报错）。
6. **不做引擎机制事件**：效果的对外表达使用领域事实命名（如 `Event.Damage.BurnTick`），
   不得使用 `Event.Effect.Executed.*` 之类暴露 GE 资产的命名。
7. **不做 GE 类级防递归**：Router **不**按 GE 类拦截递归 —— 概率性触发（如"命中时 X% 概率再次
   触发同类效果"）等场景下，同名 GE 的递归是合法语义，硬限制会挡掉它们。防环靠配置纪律与
   `MaxEventsPerFrame` 事件预算兜底；需要显式链深限制时用
   `FAssemblyChainContext::ChainDepth`。
