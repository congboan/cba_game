---
status: draft
created: "2026-12-26"
active: true
---

# 据点生存 · 系统拆分（Stronghold Survival）

按「整个 cba_game」看板的系统维度拆分：11 个模块 / 47 条系统清单。`- [ ]` 未完成、`- [x]` 已完成。
看板 `tools/project_status` 直接解析本文件的复选框；状态变化由人或 agent 直接编辑本文件。

## M01 局流程 MatchFlow

- [ ] 阶段状态机（准备 / 波次 / 波间 / 结算）
- [ ] 阶段计时器（倒计时 / 剩余怪数）
- [ ] 胜负判定（核心血量 / 最后一波）
- [ ] 结算（奖励下发 / 结果广播）

## M02 波次 Wave

- [ ] 波次导演（服务器推进波次）
- [ ] 波次表（WaveTable 数据资产）
- [ ] 刷怪（出怪口生成）
- [ ] 难度递增（波次倍率 / 精英）

## M03 资源经济 Economy

- [ ] 资源账本（木材 / 金币）
- [ ] 人口上限
- [ ] 花费校验（建造 / 升级扣费）
- [ ] 掉落入账（怪物 / 资源点产出）

## M04 采集 Harvest

- [ ] 采集物（树 / 矿）
- [ ] 采集交互 / 采集能力（GA_Harvest）
- [ ] 采集物重生

## M05 建造 Build

- [ ] 建筑定义（BuildingDef 数据资产）
- [ ] 建造模式与放置预览（客户端 Ghost）
- [ ] 放置校验（服务器权威）
- [ ] 升级 / 出售

## M06 建筑实体 Buildings

- [ ] 基地核心（Core）
- [ ] 墙（阻挡）
- [ ] 箭塔（索敌 / 攻击 GA）
- [ ] 成长塔
- [ ] 伐木场

## M07 战斗 Combat

- [ ] 属性 / 生命 / 护甲
- [ ] 伤害 / 治疗结算
- [ ] 攻击能力（GA）
- [ ] 目标搜索 / 索敌
- [ ] Buff / Debuff / 光环（GE / 路由）

## M08 敌人 AI EnemyAI

- [ ] 敌人定义（EnemyDef）
- [ ] 寻路 / 移动（Navigation / Mover）
- [ ] 目标优先级（墙 > 塔 > 玩家 > 核心）
- [ ] 精英 / BOSS

## M09 玩家 Player

- [ ] 角色 / 移动（ACBACommandPawn + 右键点地 MoveTo）
- [ ] 相机（GameplayCameras 变量：旋转 / 缩放）
- [ ] 输入 / 技能（CBAAbilitySet 输入路由）
- [ ] 交互（InteractionFramework）

## M10 界面 HUD/UI

- [ ] HUD（资源 / 核心血量 / 波次倒计时）
- [ ] 建造 / 升级面板
- [ ] 交互提示
- [ ] 结算面板
- [ ] 屏幕指示器（IndicatorSystem）

## M11 局外 Meta

- [ ] 主菜单 FrontEnd（一图两态）
- [ ] 会话（开房 / 加入，CommonUser Session）
- [ ] Lobby（玩家列表 / 准备 / 切局）
- [ ] 档案 / 存档（按人，本地 SaveGame，接口按云端留）
- [ ] 设置（复用 SettingsFramework）

## 横切（不作为勾选项，由框架/流程保证）

- 网络权威与复制：LS / DS 同一套玩法代码，服务器唯一写入
- 输入：EnhancedInput + CBAAbilitySet 分流
- 数据定义层：EnemyDef / BuildingDef / HarvestDef / WaveTable / SurvivalConfig
- 调试：控制台命令（加资源 / 跳波次）+ 调试 HUD
