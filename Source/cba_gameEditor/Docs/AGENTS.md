# Source/cba_gameEditor

编辑器专用模块。动画处理与开发者工具。

路径：`Source/cba_gameEditor`
类型：`Editor` / `UncookedOnly`

## 内容

| 项 | 作用 |
|---|---|
| `CBAAnimModifier_BakePhaseCurve` | 动画修饰器：把步态相位烘进曲线，供运动匹配使用 |
| `CBADevToolset` | 开发者工具集（编辑器内批量操作入口） |
| `cba_gameEditor` | 模块入口 |

## 子主题（按被问到的顺序补）

- [ ] Phase Curve 烘焙的输入约定（哪段动画、哪个曲线名、相位归一化规则）
- [ ] `CBADevToolset` 暴露的操作清单与调用方式

## 依赖

- 运行时逻辑在 [cba_game](../cba_game/Docs/AGENTS.md)
- Toolset 相关插件依赖需在 `cba_game.uproject` 显式声明（UE 5.9 移除了 `WidgetAnimationToolset`，保留 `WidgetStaticAnalysisToolset`）
