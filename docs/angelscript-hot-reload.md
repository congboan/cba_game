# AngelScript 热重载（改 AS 不用重启编辑器）

2026-12-27 实证：**修改 `.as` 脚本不需要重启编辑器**。编辑器空闲时保存脚本后约 1–3 秒自动完成 `FullReload`（本次 `GA_CameraZoom_AS` 实测 3.07 s）；重启只用于少数例外。

## 机制（引擎源码）

| 事实 | 位置 |
|---|---|
| 编辑器（`bScriptDevelopmentMode`）每 0.1 s 轮询脚本文件变更 | `Engine/Plugins/Angelscript/Source/AngelscriptCode/Private/AngelscriptManager.cpp:1565-1601` |
| 编辑器空闲（无 game world / 非 PIE）→ `CheckForHotReload(ECompileType::FullReload)`；有 game world（PIE 中）→ 只允许 `SoftReloadOnly` | 同上 `:1582-1600` |
| 新增/修改 `UPROPERTY` / `UFUNCTION` 属 `FullReloadRequired`：空闲时可 `PerformFullReload()`；若当时是 `SoftReloadOnly` 则报 Error 并保留旧代码（`Full Reload is required due to UPROPERTY() or UFUNCTION() changes...`） | 同上 `:2651-2707`；`FullReloadSuggested` 在 PIE 下提示新属性不出现并排队 PIE 后全量重载 `:2651-2674` |
| 编译失败时不 swap 模块，旧代码继续生效 | 同上 `:2587-2591`（`Hot reload failed` 日志） |

热重载成功的日志标志：

```
Angelscript: Compiling (structural): <Module>.<ClassName>
Angelscript: Full Reload: U<ClassName>
Angelscript: ==script reload total == took <n> ms
```

## 操作流程（改 AS 标准步骤）

1. **若正在 PIE：先停 PIE**。PIE 期间只能 SoftReload，`UPROPERTY`/`UFUNCTION` 变更不生效并报 Error。
2. 编辑并保存 `.as`。
3. 等 1–3 秒，看 `Saved/Logs/cba_game.log` 出现 `Full Reload: U<Class>` / `==script reload total ==`，且没有 `Angelscript: Error`、`Hot reload failed`、`Keeping old angelscript code`。
4. 再操作依赖该 UClass 的资产（创建蓝图子类、在类默认值调参、改 `AS_Control` 引用等）。

## 仍必须重启编辑器的情况

| 情形 | 原因 |
|---|---|
| 新增插件的 `Script/` 根目录（首次出现 `Script/`） | 脚本根在启动时由 `MakeAllScriptRoots` 固定，需重启才被扫描（已有根下改名/移动/新增文件可热重载） |
| 启动时初始 AS 编译失败（弹出重试框） | 需修复脚本后重启 / 重新初始编译 |
| 修改 C++（含 `UCBAGameplayAbility` 等基类） | 走 Rider 编译 + 停旧编辑器再启动，禁止 Live Coding |

## 本次实证

- 2026-12-27 03:37 保存 `Script/Gameplay/Camera/GA_CameraZoom_AS.as`（`StepDistance0..5` → `MaxDistance`/`MinDistance`，UPROPERTY 布局变更）后，编辑器自动重载完成：
  `Saved/Logs/cba_game-backup-2026.12.26-19.37.38.log:3667-3682`

  ```
  3667 [19:37:34:248] Angelscript: Compiling (structural): Gameplay.Camera.GA_CameraZoom_AS
  3673 [19:37:34:256] Angelscript: Full Reload: UGA_CameraZoom_AS
  3682 [19:37:37:316] Angelscript: ==script reload total == took 3069.293 ms
  ```

- 事后（19:37:38）用 Rider STOP 关掉编辑器再冷启动（约 105 s）属多余操作；本次记录用于避免重复。
