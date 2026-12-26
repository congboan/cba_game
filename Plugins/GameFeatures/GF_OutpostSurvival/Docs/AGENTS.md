# GF_OutpostSurvival

前哨生存（Outpost Survival）Match 侧内容：采集资源 → 建造/升级防线 → 抗波次守核心。

路径：`Plugins/GameFeatures/GF_OutpostSurvival`
性质：content-only GameFeature（无 C++ 模块；玩法逻辑走 AngelScript，`Script/` 根由 Angelscript 插件对已启用插件自动扫描）

框架决定（LS+DS、局内/局外两 Experience、Lobby、存档按人）见 `specs/survival-game.md` 的「总框架」。

## Content（骨架）

| 资产 | 用途 |
|---|---|
| `GF_OutpostSurvival.uasset` | GameFeatureData |
| `Experiences/B_Experience_OutpostSurvival` | Match Experience |
| `Maps/L_Outpost_Whitebox` | 白盒地图（地面 / 核心位 / 出怪口） |

## 子主题（按被问到的顺序补）

- [ ] 待补
