"""门禁脚本共用的路径范围判断。

单一真相源：范围由 constraint 的 `data.path_patterns` 声明，机制
（`scope_guard._eval_script`）在启动脚本前用它做前置过滤，脚本用它做
单独调用时的自检。两边读同一份声明，不各自硬编码扩展名。

语法与 `scope_guard._glob_match` 保持一致，避免机制与脚本判定漂移：
    `**/`  零个或多个目录段
    `**`   任意字符
    尾部 `/**` 同时匹配目录节点本身与全部后代
大小写不敏感，反斜杠归一为正斜杠。
"""

from __future__ import annotations

import re

_cache: dict[tuple[str, ...], tuple[re.Pattern, ...]] = {}


def _compile(pattern: str) -> re.Pattern:
    text = str(pattern).lower().replace("\\", "/")
    if text.startswith("./"):
        text = text[2:]

    trailing_tree = text.endswith("/**")
    if trailing_tree:
        text = text[:-3]

    parts: list[str] = []
    index = 0
    while index < len(text):
        if text.startswith("**/", index):
            parts.append("(?:.*/)?")
            index += 3
        elif text.startswith("**", index):
            parts.append(".*")
            index += 2
        elif text[index] == "*":
            parts.append("[^/]*")
            index += 1
        elif text[index] == "?":
            parts.append("[^/]")
            index += 1
        else:
            parts.append(re.escape(text[index]))
            index += 1

    body = "".join(parts)
    if trailing_tree:
        return re.compile("^" + body + "(?:/.*)?$", re.IGNORECASE)
    return re.compile("^" + body + "$", re.IGNORECASE)


def compiled(patterns) -> tuple[re.Pattern, ...]:
    key = tuple(str(p) for p in patterns)
    if key not in _cache:
        _cache[key] = tuple(_compile(p) for p in key)
    return _cache[key]


def normalize(path: str) -> str:
    return str(path or "").lower().replace("\\", "/")


def matches(path: str, patterns) -> bool:
    """路径是否落在声明的范围内。path 为空或无 patterns 时返回 True（保守放行给脚本自检）。"""
    if not patterns:
        return True
    target = normalize(path)
    if not target:
        return True
    return any(rx.match(target) for rx in compiled(patterns))


def declared(payload, default=None):
    """从 constraint data 读 path_patterns；缺失时回退到脚本默认范围。"""
    data = payload.get("data") if isinstance(payload, dict) else None
    if isinstance(data, dict):
        patterns = data.get("path_patterns")
        if isinstance(patterns, list) and patterns:
            return patterns
    return list(default or [])
