# AssemblyAbilityFramework

GAS 之上的轻量能力框架：GA 基类（激活策略/失败提示/取消日志）+ 事件路由（GE→Event / Event→Event）+ 链上下文（FAssemblyChainContext）+ 物品授予桥接契约。

技能定义即 GA 类本身（C++ / 蓝图 / AngelScript 子类）：不再有技能数据行、共享定义对象、绑定对象、执行策略或行为片段。

路径：`Plugins/AssemblyAbilityFramework`
模块：`AssemblyAbilityFrameworkRuntime`

## 模块

| 模块 | Public 子目录 | Private 子目录 |
|---|---|---|
| `AssemblyAbilityFrameworkRuntime` | `AbilityData`, `AbilitySystem` | `AbilityData`, `AbilitySystem` |

## 核心内容

- `AbilitySystem/UGA_AssemblyBase`：GA 主基类（ActivationPolicy / FailureTagToUserFacingMessages / bLogCancelation）
- `AbilitySystem/UGA_AssemblyEventRouter`：事件路由器 GA（`EnsureOnASC` 负责启动）
- `AbilitySystem/UGETriggerComponent_Assembly`：GE 资产侧配置容器（StaticTriggers / StaticEffectRoutes）
- `AbilityData/FAssemblyEffectRoute` / `FAssemblyAbilityTrigger`：路由规则与触发器数据
- `AbilityData/FAssemblyChainContext` / `FAssemblyChainTargetData`：链事件上下文与跨版本载荷适配

## 子主题（按被问到的顺序补）

- [ ] AbilityData
- [ ] AbilitySystem

## 已有文档

- [tags.md](tags.md)
