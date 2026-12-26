# cba_game 项目状态看板

只读本地看板：实时扫描仓库（`specs/*.md`、`git`、`p4`、memory 日志、插件、构建产物），
在浏览器里看整个 cba_game 的工作状态。**不写任何文件、没有写接口。**

## 启动

- 双击 `start.bat`（自动开浏览器），或：
  `python tools/project_status/server.py [--port 8765] [--open]`
- 打开 http://127.0.0.1:8765/ （仅绑定 127.0.0.1）
- 改了文档 / 提交了代码后点页面右上角「刷新」重新扫描

只用 Python 标准库，无第三方依赖；页面是单文件 HTML，无 CDN、可离线。

## 页面版块与数据来源

| 版块 | 来源 |
|---|---|
| KPI 概览 | 下列来源汇总（系统完成 / 进行中 Specs / 已完成 / Specs 总计 / 插件 / P4 opened） |
| 焦点 · 进行中 | 焦点卡：`focus: true` 的未完成 spec（明细默认展开）；其余进行中卡：`active: true`、或有勾选进度的未完成 spec |
| 系统拆分进度（11 模块 / 47 系统） | `specs/survival-systems.md` 的 `##` 标题 + `- [ ]` / `- [x]` 复选框 |
| Specs 明细 | `specs/*.md` 全部：id / 标题 / status / 复选框进度 / 更新时间；tabs（全部·进行中·confirmed·draft·done）+ 搜索 id/标题；点「明细」展开该 spec 全部小节复选框 |
| 插件与模块 | `Plugins/**/*.uplugin`、`cba_game.uproject` 的 Plugins 启用表、`Source/*/`、`Script/**/*.as` |
| 最近活动 | `git log -n 10`、`git status --porcelain`、`p4 changes -m 5 -l`、`p4 opened`、`.workbuddy/memory/*.md` |
| 构建状态 | `Binaries/Win64/UnrealEditor-*.dll` 时间戳、`Saved/harness_last_build.json` 是否存在 |

> 「进行中」= 未完成（`status != done`）且满足任一：`focus: true`、`active: true`、复选框已勾 > 0。
> 完成（`status: done`）优先于 `focus/active`（不再算进行中）。

## 怎么改状态

看板只读；状态变化由**人或 agent 直接编辑 `specs/*.md`**，然后页面点「刷新」：

| 想表达 | 怎么写（frontmatter / 正文） |
|---|---|
| spec 状态 | `status: draft` / `confirmed` / `done` |
| 同时在做（可多份） | frontmatter 加 `active: true` |
| 当前唯一主线（置顶大卡） | frontmatter 加 `focus: true` |
| 任务 / 系统完成度 | 把 `- [ ]` 改成 `- [x]` |
| 做完了 | `status: done`（可顺手删掉 `active` / `focus`） |

任何 spec 的 `## ` 小节下的复选框都会在「Specs 明细 → 明细」里展开；`survival-systems.md` 另在「系统拆分进度」按模块展示。

## HTTP 接口

| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/` | 页面 `web/index.html` |
| GET | `/api/overview` | 实时扫描汇总 JSON（`Cache-Control: no-store`） |

没有 POST/PUT；未实现的方法由 `BaseHTTPRequestHandler` 返回 501。
单块扫描失败（例如没装 git / p4）只在该块显示 ⚠，不影响整页。

## 边界

- 不改任何文件、不提交 git/P4；`tools/project_status/**` 与 `specs/survival-systems.md` 属于代码/文档区，按约定双管。
- 端口 8765（8000 是 UE 编辑器 MCP 占用）。
