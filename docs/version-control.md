# 版本控制策略

两个系统并存：**Perforce** 是整个项目的唯一主仓（含资产），**git** 提供代码与文档的轻量历史。

## 分工

| 路径 | git | Perforce | 谁唯一 |
|---|---|---|---|
| `Content/`、`Plugins/**/Content/` | 排除 | ✅ | **P4** |
| `Source/`、`Plugins/**/Source/` | ✅ | ✅ | 两边（双提交） |
| `Config/`、`specs/`、`docs/`、`AGENTS.md`、`README.md` | ✅ | ✅ | 两边 |
| `.workbuddy/`（memory + skills） | ✅ | ✅ | 两边 |
| `Binaries/` `Intermediate/` `Saved/` `DerivedDataCache/` | 排除 | 排除 | 都不管 |
| `.codebuddy/settings.json` | ✅ | ❌ | git（客户端会锁定它） |

忽略规则分别在 `.gitignore` 与 `.p4ignore`，两边要保持语义一致。

## 改资产（只在 P4）

```
p4 sync                  # 拿最新
p4 edit <path>           # 必须签出，否则文件只读改不了
# 改完
p4 submit -d "..."
```

在 UE 编辑器里：双击资产改属性 → Source Control 自动 checkout → Source Control 面板 submit。这套已经接通 Perforce。

## 改代码（两边都提交）

编译通过后：

```
git add -A
git commit -m "..."      # 1. git 先走（快，留下 diff）

p4 reconcile -n          # 2. 预演，看它会动哪些文件
p4 reconcile             # 检出 + 标记改动
p4 submit -d "..."       # 3. P4 后走（慢，要锁文件写存档）
```

`p4 reconcile` 对比工作区与 depot 哈希，自动完成「`p4 edit` + 标记修改」，不用手逐个 checkout。

**git 先、P4 后**的理由：git commit 是本地操作，秒级；P4 submit 要锁文件、写 22 GB 存档，慢。先 git 可以在 P4 出问题时保留一份代码历史。

## 加新文件

新文件（代码、文档、插件）两边都要加：

```
p4 add <path>
git add <path>
```

漏 P4 → 别的机器 sync 不到；漏 git → 没有历史。资产不需要手动加，UE 保存时自动 add。

**P4 的 `*` 不是文件通配符**（只有 `...` 是目录通配）。`p4 add "Plugins/*/Docs/AGENTS.md"` 会报 wildcard 错误，要么用 shell 展开（不加引号），要么显式列路径。

## P4 只读陷阱

被 P4 管的文件是只读的（client Options 里 `noallwrite`）。任何编辑前：

```
p4 edit <path>
```

否则报 `EPERM: operation not permitted`（Write / Edit 工具都会撞）。

批量改：`p4 edit "specs/..."` 支持目录通配。

## 漂移检查

```
git status --short      # git 侧未提交的
p4 reconcile -n         # P4 侧未提交的
p4 opened               # P4 侧当前打开的文件
```

三者都空 = 对齐。有任何输出说明两边不一致，按「改代码」流程补提交。

## 常见故障

| 现象 | 原因 | 处理 |
|---|---|---|
| 改文件报 `EPERM` | P4 只读 | `p4 edit <path>` |
| `p4 submit` 整批失败，change 卡在 pending | 某文件被其他进程锁（如 `.codebuddy/settings.json` 被 WorkBuddy 占用）→ `chmod` 失败 | `p4 revert <该文件>` 后 `p4 submit -c <change>` |
| Rider 里资产一片红 | IDE 的 git 索引缓存是旧的（`.gitignore` 已生效但未重读） | Project 视图右键 Reload from Disk，或重启 Rider |
| 提交后文件变只读 | `noallwrite` 的正常行为 | 改前 `p4 edit` |
| `p4 add` 报 wildcards | P4 的 `*` 不是文件通配 | 用 shell 展开或显式列路径 |
| `p4 move` 报 not opened | 源文件未签出 | 先 `p4 edit <src>` 再 `p4 move` |

## 为什么这么分

1. **资产进 git 会撑爆**：2026-10-27 的 DMC 三角色资产（2,081 个 uasset / 5.1 GB）打成单个提交后，`git push` 两次在 18–20 分钟被 GitHub 主动断开（`send-pack: unexpected disconnect`），拆 11 批才推上去。现在全项目资产 22.51 GB，推 GitHub 不现实。
2. **二进制需要独占锁**：`.uasset` 合并无意义，P4 用 `binary+l` 强制「同一时刻只有一人能签出」。git 没有这个语义。
3. **代码保留双管**：P4 是完整备份（资产 + 代码一起，一次 sync 就齐），git 提供便宜的 diff / blame / 分支实验。

## 历史

- **2026-12-13**：资产 13,888 文件 / 22.51 GB 迁入 P4（change 126–132）；git 索引移出 5,343 个资产条目（`975c8c76`），`.git` 从 20 GB 降到 1.33 GiB。
- **2026-12-13**：治理层（harness 求值引擎 9,113 行 + 约束声明）移除（change 136）。
