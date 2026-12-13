# DMC5 Nero 移动动画对照表

来源：`Devil May Cry 5` 原 pak（`natives/x64/animation/player/pl0000/motlist/pl0000_move.motlist.85`）。

UE 侧资产名格式：`AS_Nero_pl0000_move_motion{index:03d}__id{id}_Anim`，
导入时**丢弃了原始名字**，只保留了 `motionNNN`（列表内序号）和 `id`（游戏内部 motion id）。
本表用 `ReExtractor.Cli motnames` 从原 pak 读回官方名字。

- 帧率：60fps
- 时长 = 帧数 / 60
- 分类：`L`=循环 `S`=起步 `P`=停步 `T`=转身 `W`=横移切换 `X`=不用于 MM

## 对照表

| index | id | 官方名 | 帧 | 时长(s) | 分类 | 备注 |
|---:|---:|---|---:|---:|:--:|---|
| 0 | 0 | `pl0000_Walk_loop` | 63 | 1.05 | L | |
| 1 | 10 | `pl0000_Walk_Start` | 34 | 0.567 | S | |
| 2 | 11 | `pl0000_Walk_start_90_L` | 34 | 0.567 | S | |
| 3 | 12 | `pl0000_Walk_start_180_L` | 34 | 0.567 | S | |
| 4 | 13 | `pl0000_Walk_start_0_R` | 34 | 0.567 | S | |
| 5 | 14 | `pl0000_Walk_start_270_R` | 34 | 0.567 | S | |
| 6 | 15 | `pl0000_Walk_Start_180` | 33 | 0.55 | S | 与 index 10 重复，保留本条 |
| 7 | 20 | `pl0000_Walk_Stop` | 94 | 1.567 | P | 双脚同时着地，无 Phase |
| 8 | 30 | `pl0000_Walk_Turn_180` | 39 | 0.65 | T | |
| 9 | 40 | `pl0000_Walk_Turn_180_L` | 39 | 0.65 | T | |
| 10 | 60 | `pl0000_Walk_Start_180` | 33 | 0.55 | X | 重复 index 6，排除 |
| 11 | 1000 | `pl0000_Run_loop` | 34 | 0.567 | L | |
| 12 | 1010 | `pl0000_Run_Start` | 29 | 0.483 | S | |
| 13 | 1011 | `pl0000_Run_Start_90` | 29 | 0.483 | S | 无 Phase |
| 14 | 1012 | `pl0000_Run_Start_180_L` | 29 | 0.483 | S | |
| 15 | 1013 | `pl0000_Run_Start_0R` | 29 | 0.483 | S | 与 index 19 重复，保留本条 |
| 16 | 1014 | `pl0000_Run_Start_270` | 29 | 0.483 | S | |
| 17 | 1015 | `pl0000_Run_Start_180` | 29 | 0.483 | S | |
| 18 | 1020 | `pl0000_Run_Stop` | 88 | 1.467 | P | |
| 19 | 1021 | `pl0000_Run_Start_0R` | 29 | 0.483 | X | 重复 index 15，排除 |
| 20 | 1030 | `pl0000_Run_Turn_180` | 26 | 0.433 | T | |
| 21 | 1040 | `pl0000_Run_Turn_180_L` | 26 | 0.433 | T | |
| 22 | 1070 | `pl0000_Run_boost_loop` | 0 | 0 | X | **0 帧空动画**，排除 |
| 23 | 1080 | `pl0000_Run_Uphill_loop` | 36 | 0.6 | L | 上坡 |
| 24 | 1090 | `pl0000_Run_Downhill_loop` | 32 | 0.533 | L | 下坡 |
| 25 | 1130 | `pl0000_Run_Bank_Switch_L` | 16 | 0.267 | W | 斜面换边 |
| 26 | 1230 | `pl0000_Run_Bank_Switch_R` | 16 | 0.267 | W | 斜面换边 |
| 27 | 1990 | `pl0000_Walk_Hand_loop` | 63 | 1.05 | L | 持械变体，无 Phase |
| 28 | 1991 | `pl0000_Run_Hand_loop` | 34 | 0.567 | L | 持械变体，无 Phase |
| 29 | 2000 | `pl0000_Dash_loop` | 28 | 0.467 | L | 与 index 30 重复，保留本条 |
| 30 | 2010 | `pl0000_Dash_loop` | 28 | 0.467 | X | 重复 index 29，排除 |
| 31 | 2020 | `pl0000_Dash_Stop` | 160 | 2.667 | P | 最长的一段 |
| 32 | 2030 | `pl0000_Dash_180` | 56 | 0.933 | T | |
| 33 | 2500 | `pl0000_Jog_loop` | 46 | 0.767 | L | |
| 34 | 2520 | `pl0000_Jog_Stop` | 94 | 1.567 | P | |
| 35 | 2530 | `pl0000_Jog_Turn_180` | 35 | 0.583 | T | |
| 36 | 2540 | `pl0000_Jog_Turn_180_L` | 35 | 0.583 | T | |
| 37 | 2560 | `pl0000_Jog_Start_180` | 29 | 0.483 | S | 无 Phase |
| 38 | 3000 | `pl0000_strafe_0_F_loop` | 46 | 0.767 | L | 正前横移 |
| 39 | 3010 | `pl0000_strafe_Switch_0_F` | 14 | 0.233 | W | |
| 40 | 3100 | `pl0000_strafe_90_B_loop` | 41 | 0.683 | L | |
| 41 | 3110 | `pl0000_strafe_Switch_90_B` | 14 | 0.233 | W | |
| 42 | 3200 | `pl0000_strafe_180_B_loop` | 41 | 0.683 | L | |
| 43 | 3210 | `pl0000_strafe_Switch_180_B` | 14 | 0.233 | W | |
| 44 | 3300 | `pl0000_strafe_270_F_loop` | 46 | 0.767 | L | |
| 45 | 3310 | `pl0000_strafe_Switch_270_F` | 14 | 0.233 | W | |
| 46 | 3400 | `pl0000_strafe_180_F_loop` | 46 | 0.767 | L | |
| 47 | 3410 | `pl0000_strafe_Switch_180_F` | 14 | 0.233 | W | |
| 48 | 3500 | `pl0000_strafe_240_B_loop` | 41 | 0.683 | L | |
| 49 | 3510 | `pl0000_strafe_Switch_240_B` | 42 | 0.7 | W | |
| 50 | 3550 | `pl0000_strafe_Switch_240_F` | 14 | 0.233 | W | |
| 51 | 3600 | `pl0000_strafe_60_F_loop` | 46 | 0.767 | L | |
| 52 | 3610 | `pl0000_strafe_Switch_60_F` | 42 | 0.7 | W | |
| 53 | 3650 | `pl0000_strafe_Switch_60_B` | 14 | 0.233 | W | |
| 54 | 3700 | `pl0000_strafe_0_B_loop` | 41 | 0.683 | L | |
| 55 | 3710 | `pl0000_strafe_Switch_0_B` | 14 | 0.233 | W | |
| 56 | 3800 | `pl0000_strafe_150_F_loop` | 46 | 0.767 | L | |
| 57 | 3810 | `pl0000_strafe_Switch_120_B` | 14 | 0.233 | W | 名字与 index 不符（150F vs 120B），疑原数据如此 |
| 58 | 3910 | `pl0000_strafe_Switch_300_F` | 14 | 0.233 | W | |
| 59 | 3990 | `pl0000_strafe_L_stop` | 28 | 0.467 | P | 左脚停步，无 Phase |
| 60 | 3991 | `pl0000_strafe_R_stop` | 50 | 0.833 | P | 右脚停步，无 Phase |
| 61 | 8000 | `pl0000_Turn_Spot_180_L` | 54 | 0.9 | T | 原地转身 |
| 62 | 8010 | `pl0000_Turn_Spot_180_R` | 54 | 0.9 | T | 原地转身 |
| 63 | 8900 | `pl0000_strafe_90_F_loop` | 46 | 0.767 | L | |
| 64 | 9000 | `pl0000_Wall_stop` | 92 | 1.533 | P | 撞墙停步 |
| 65 | 9010 | `pl0000_Cliff_stop` | 130 | 2.167 | P | 悬崖停步 |

## GASP 分类映射（数据库组织方式）

按 GASP（Game Animation Sample）的惯例，locomotion 按动作类型拆成多个 Database，
我们照此分成 8 个库，全部共用 `PSS_Nero`：

| GASP 分类 | 我们的 Database | 段数 | 来源 | 对应 index | 表内标记 |
|---|---|---:|---|---|---|
| Idle | `PSD_Nero_Idle` | 3 | basic | 0,12,13 | — |
| Loops | `PSD_Nero_Loops` | 18 | move | 0,11,23,24,27,28,29,33,38,40,42,44,46,48,51,54,56,63 | L |
| Starts | `PSD_Nero_Starts` | 13 | move | 1,2,3,4,5,6,12,13,14,15,16,17,37 | S |
| Stops | `PSD_Nero_Stops` | 8 | move | 7,18,31,34,59,60,64,65 | P |
| Pivots | `PSD_Nero_Pivots` | 7 | move | 8,9,20,21,32,35,36 | T |
| StandTurn | `PSD_Nero_StandTurn` | 2 | move | 61,62 | T |
| Trans | `PSD_Nero_Trans` | 14 | move | 25,26,39,41,43,45,47,49,50,52,53,55,57,58 | W |
| Jump | `PSD_Nero_Jump` | 20 | basic | 见下表 | — |

## `pl0000_basic` 目录（Idle / Jump）

`basic` 共 66 段，UE 里同样是 `AS_Nero_pl0000_basic_motion{NNN}__id{ID}_Anim` 命名，
所以按 “Idle” 搜不到资产，必须靠 index 映射。

**Idle 库（3 段）**

| index | id | 官方名 | 帧 |
|---:|---:|---|---:|
| 0 | 0 | `pl0000_Idle_Normal` | 150 |
| 12 | 20 | `pl0000_Idle_Narrow` | 150 |
| 13 | 100 | `pl0000_Idle_Battle` | 180 |

**Jump 库（20 段）**

| index | id | 官方名 | 帧 |
|---:|---:|---|---:|
| 14 | 1000 | `Jump_Vertical` | 62 |
| 16 | 1020 | `Jump_Vertical_Landing` | 80 |
| 17 | 1030 | `Jump_Vertical_Landing_Lockon` | 18 |
| 18 | 1040 | `Jump_Narrow_Landing` | 80 |
| 19 | 1050 | `Jump_Vertical_2ndjump` | 56 |
| 20 | 1100 | `Jump_Front` | 66 |
| 21 | 1120 | `Jump_Front_Landing` | 80 |
| 24 | 1150 | `Jump_Front_2ndjump` | 56 |
| 25 | 1200 | `Jump_Back` | 66 |
| 26 | 1250 | `Jump_Back_2ndjump` | 56 |
| 27 | 1320 | `Jump_Stinger` | 72 |
| 28 | 1321 | `Jump_Stinger_loop` | 40 |
| 29 | 1322 | `Jump_Stinger_Landing` | 100 |
| 30 | 1330 | `Glide_Fly` | 100 |
| 31 | 1331 | `Glide_Fly_loop` | 50 |
| 32 | 1340 | `Jump_Enemystep_Fly` | 13 |
| 54 | 3000 | `Jump_L` | 66 |
| 55 | 3050 | `Jump_L_2ndjump` | 62 |
| 56 | 3100 | `Jump_R` | 66 |
| 57 | 3150 | `Jump_R_2ndjump` | 62 |

**basic 中未采用的 43 段及原因**

| index | 名字 | 排除原因 |
|---|---|---|
| 1 | `Switch_Idle_Leg` | 待机切换过渡，非独立状态 |
| 2~11 | `Idle_Leave*` / `Idle_leave_Sit*` | 过场动画（坐下/离场），最长 2085 帧，不属于 locomotion |
| 15 | `Jump_Vertical_Fly_loop` | 仅 2 帧 |
| 22 / 23 | `Jump_Vertical_Landing_U-body` / `_D-body` | 上半身/下半身分层，非完整身体 |
| 33~41 | `Jump_Wall_*` / `Jump_WallBack_*` | 贴墙跳，5~15 帧，属于特殊地形动作 |
| 42~53 | `Evade_*` | 闪避（12 段），DMC 特有机制，暂不纳入 locomotion |
| 58~65 | `DT_jump_*` | 魔人化（Devil Trigger）状态专用，需独立状态机 |

## `pl0000_strafe` 目录：多数是分层动画，不是独立姿势

该目录 85 段里，40+ 条 `motName` 为空、帧数为 -1（引用型/占位条目）。
有名字的多带 `_upper_loop` / `_diff` / `_U-body` / `_D-body` / `_Add` 后缀，
属于**上半身或差异叠加层**，不能单独作为 MM 数据库素材。

真正的 strafe locomotion 在 `pl0000_move` 里（`strafe_*_loop` 9 个方向 + 15 个 switch），
已归入 Loops 和 Trans。

## 统计

| 分类 | 数量 | 说明 |
|---|---:|---|
| L（循环） | 18 | 持续移动素材 |
| S（起步） | 13 | 从静止进入移动 |
| P（停步） | 8 | 从移动回到静止 |
| T（转身） | 9 | 180° 转向 |
| W（横移切换） | 14 | 斜面/方向切换过渡 |
| X（排除） | 4 | 3 组重复 + 1 个 0 帧空动画 |
| **合计** | **66** | |

## 使用注意

1. **Phase 曲线只有 58 段有**。缺 Phase 的 8 段集中在「停步 / 起步瞬间 / 持械变体」，
   这类动作本身没有左右脚交替落地，不影响它们在 Transitions 库中的使用。
2. **三组重复**：`Walk_Start_180`(6/10)、`Run_Start_0R`(15/19)、`Dash_loop`(29/30)。
   已按表中保留较小编号，排除另一条。
3. **`Run_boost_loop`(22) 是 0 帧空动画**，务必不要加进任何数据库。
4. `strafe_150_F_loop`(56) 与 `strafe_Switch_120_B`(57) 命名方向不一致，
   使用时以实际动作为准，不要仅凭名字推断。

## 重新生成此表

```bash
ReExtractor.Cli.exe --game-dir "<DMC5 安装目录>" --list "<pl_nero.list>" \
  motnames natives/x64/animation/player/pl0000/motlist/pl0000_move.motlist.85
```

`motnames` 是本项目为 ReExtractor 追加的命令（`src/ReExtractor.Cli/Program.cs`），
原版只有一次查一个 index 的 `motinspect`。
