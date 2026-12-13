# cba_game

UE 5.9 Lyra-style 篮球游戏。C++ 主项目 + 插件化框架层 + GameFeature 内容层。

模块与文档导航见 [AGENTS.md](AGENTS.md)。

## 环境

| 项 | 值 |
|---|---|
| 引擎 | UE 5.9，源码构建，`E:\UnrealEngine` |
| 平台 | Windows 11 + VS2022 / Rider |
| 项目文件 | `cba_game.uproject`（`EngineAssociation` 指向本机注册的 5.9 构建） |
| Editor Target | `cba_gameEditor` |

引擎路径不要凭记忆填 —— 源码引擎重装会换注册 GUID，以 `.uproject` 的 `EngineAssociation` 与注册表 `HKCU\Software\Epic Games\Unreal Engine\Builds` 为准。

## 构建

**改完 C++ 必须先让编辑器退出再编译。** 禁止 Live Coding —— 类重载会让组件与接口状态异常。

| 方式 | 做法 |
|---|---|
| Rider（推荐） | Build solution，或直接跑 run configuration（带正确的 UBT 参数） |
| VS2022 | 打开 `cba_game.sln`，Build `cba_gameEditor` |
| 命令行 | 见下 |

```
"E:\UnrealEngine\Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.exe" cba_gameEditor Win64 Development -Project="E:\Unreal Projects\cba_game\cba_game.uproject" -WaitMutex
```

UBT 偶发在成功时返回非 0；判定成功以产物时间戳（`Binaries/Win64/UnrealEditor-cba_game.dll`）与编译日志为准，不要只看退出码。

## 运行

**先停掉旧编辑器实例，再启动新的。** 在旧实例仍运行时再跑 run configuration 会开出第二个编辑器，两个实例同时打开同一项目会导致资产锁与保存冲突。

判定是否误走热重载：编辑器日志出现 `HotReload took ...` 或 `Re-instancing ... after reload` 即说明路径错误，必须停掉重来。

## 目录

| 路径 | 内容 |
|---|---|
| `Source/` | 项目 C++：Pawn / Movement / GameModes / AbilitySystem / UI 策略 |
| `Plugins/` | 14 个框架插件 + 2 个纯内容插件 |
| `Plugins/GameFeatures/` | 3 个可热插拔的 GameFeature |
| `Content/` | 资产（Perforce 管理） |
| `specs/` | 需求文档（21 个） |
| `docs/` | 外部资料与笔记 |

## 版本控制

双系统分工，两边各提交一次：

| 内容 | 系统 |
|---|---|
| 资产：`Content/`、`Plugins/**/Content` | **Perforce 独占**（depot `//cba_game/main`，文件只读，`p4 edit` 后才能改） |
| 代码与文档：`Source/`、`Plugins/**/Source`、`Config/`、`specs/`、`docs/` | **git + Perforce 双管** |

| 项 | 值 |
|---|---|
| Perforce 服务器 | `localhost:1666` |
| Workspace | `cba_game_main`（stream client on `//cba_game/main`） |
| P4 忽略规则 | `.p4ignore` |
| git 忽略规则 | `.gitignore`（`Content/` 与各插件 `Content/` 已排除） |

资产改动流程：在 UE 编辑器里 checkout（Source Control 已接 Perforce）→ 改 → submit。命令行等价操作是 `p4 edit <path>` 后再 `p4 submit`。

改代码、加新文件、只读陷阱、漂移检查与常见故障的完整流程见 [docs/version-control.md](docs/version-control.md)。

## 已知约束

1. **DMC 骨架不可再生**：三个 Skeleton（Nero / Dante / Vergil）视为固定资产。换网格只换 mesh，导入时必须显式传 `skeleton=<现有骨架>`；重建骨架会让 1,777 段动画断绑。
2. **编辑器启停纪律**：见「构建」与「运行」两节。
3. **schema 变更要同步 `Config/DefaultGameplayTags.ini`**：新增 GameplayTag 通过 ini 声明后用编辑器 `Import Tags from Config` 导入。

## 许可

（待补：第三方插件 ALS 等各自带 LICENSE，见对应插件目录）
