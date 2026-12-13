# 分层索引 / 知识库

本目录是**数据**，不是入口。定位入口挂在 root skill
（`.workbuddy/skills/cba_game/SKILL.md`）：`description` 每次会话必然出现在 skill 列表里
（只够放一句指针），正文「工作上下文入口」一节放完整流程（要加载 root skill 才读到）。
写在本目录里的流程没人会读到。
设计需求见 `specs/knowledge-index.md`，生成机制见 `harness/scripts/index_builder.py`。

## 目录约定

| 文件 | 谁写 | 说明 |
|---|---|---|
| `_config.json` | 人写 | 域划分。下划线前缀的文件不会被生成器覆盖 |
| `_descriptions.json` | 人写 | 可选的节点描述 `{节点 id: 一句话}` |
| `README.md` | 人写 | 本文件 |
| 其余 `*.md` | 生成 | 索引文档，`<!-- BEGIN AUTO -->` 区内禁止手改 |
| `_payload.json` | 生成 | 每个节点的路径、约束载荷、知识库是否存在 |
| `_gaps.md` | 生成 | 缺知识库的节点清单 |

产物可随时整目录删除后重建（`_` 开头的文件和本 README 要保留）。

知识库在隔壁 `.workbuddy/kb/`，与 `index/` 同路径镜像：
`index/plugin/AAF.md` 的兄弟是 `kb/plugin/AAF.md`。

## 重建与校验

```
python harness/scripts/index_builder.py            生成 / 刷新
python harness/scripts/index_builder.py --check    只校验，漂移时退出 1
python harness/scripts/index_builder.py --init-config   在没有 _config.json 的新项目里生成初始划分
```

新增插件、删除目录之后重跑一次即可 —— 不需要改任何规则文件。

## 怎么用

定位流程（怎么下钻、什么时候抛选项、什么时候停）**只在 root skill 里维护一份**，
本文件不复制 —— 见 `.workbuddy/skills/cba_game/SKILL.md`「工作上下文入口」。

这里只记数据本身的性质：

- 根层（`root.md`）固定 5 个域：Plugin / GameFeature / ProjectBase / Governance / 其他。
- 节点 id 就是相对 `.md` 路径；`index/plugin/AAF.md` 的兄弟是 `kb/plugin/AAF.md`。
- `_payload.json` 给出每个节点的逻辑路径、物理目录、约束载荷、知识库是否存在。
  折叠后一个节点可能对应多个物理目录（`Public/X` 与 `Private/X` 合成同一层），
  约束探测按物理目录逐个做。

## 两条硬规则

- **每层条目 ≤ 12（根层 ≤ 5）。** 超了不截断，只打 warn —— 截断会让索引失真，
  正确解法是再插一层，或给该域设 `max_depth`。
- **约束载荷不手写。** 节点的约束来自 `scope_guard.py --explain` 中 `path_glob` 命中该节点
  路径的 effective 约束。加规则、删规则都不用动索引。

## 知识库怎么写

内容规范（真值判据、唯一宿主节点、既有原文当素材不搬全文）只在
`specs/knowledge-index.md` 维护一份，这里不复制。

操作上只有两件事：

- 知识库允许为空，按**实际被问到的顺序**补，不一次性铺满（对着空白写必然是臆测）。
- `_gaps.md` 就是按那个顺序排出来的待办清单，补完一个重跑生成器即可刷新。
