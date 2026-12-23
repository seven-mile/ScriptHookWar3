#!/usr/bin/env python3
"""Generate docs/api/lua-runtime.md from the Lua globals registered in
src/lua/lua_mods.cpp.

This only reads source files; it never changes engine/runtime code. The
extractor recognizes the project's one existing idiom for exposing a C
function to Lua -- a sequence of ``lua_pushcfunction``/``lua_pushcclosure``
calls paired with ``lua_setfield``, closed by ``lua_setglobal`` (for a
global table), a nested ``lua_setfield`` (for a table assigned as a field
of another, e.g. the factory-only ``ctx`` argument), or ``lua_pop`` (for a
plain ``luaL_newmetatable`` table such as the player method table). Each
extracted name must have a matching entry in docs/api/lua-runtime.json,
which carries the hand-written signature and one-line description; a name
on either side without a match on the other fails the run. That is the
"validation" half of this tool.

Usage:
    python tools/gen-api-reference.py            # (re)write docs/api/lua-runtime.md
    python tools/gen-api-reference.py --check    # fail if the checked-in file is stale

Scope: only the fixed session/runtime globals registered in
src/lua/lua_mods.cpp (game, jass, selection, war3, the player object, and
the factory-only ctx argument). data.* and objects.* are schema-driven
rather than a fixed set of named functions (see src/lua/object_data.cpp)
and are intentionally left documented as prose in docs/modding/objects.md.
"""
from __future__ import annotations

import argparse
import json
import re
import sys
from dataclasses import dataclass, field
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SOURCE = ROOT / "src" / "lua" / "lua_mods.cpp"
METADATA = ROOT / "docs" / "api" / "lua-runtime.json"
OUTPUT = ROOT / "docs" / "api" / "lua-runtime.md"

# luaL_newmetatable tables that back Lua metamethods only (no public,
# named entry point a mod author calls) -- extracted so the frame stack
# stays balanced, then dropped before rendering.
INTERNAL_LABELS = {"jass::handleMeta", "jass::codeMeta"}

# Map a luaL_newmetatable label (the raw C++ expression passed as its
# second argument) to the display name used in the generated reference.
LABEL_DISPLAY = {'"shw3.player"': "player"}

# Vm::Load() builds every registration between these two statements.
# Restricting extraction to this window keeps unrelated lua_newtable/
# lua_setfield calls elsewhere in the file (e.g. PushUnits, Weapon) out of
# play; if a future refactor moves or renames either statement, extract()
# raises immediately instead of silently scanning the wrong code.
START_ANCHOR = 'luaL_requiref(L, "_G", luaopen_base, 1);'
END_ANCHOR = "return Protected(1, 1) && lua_istable(L, -1);"

# The one inline lambda in the window (game.log) carries its own ';'
# statements; collapse it to a placeholder before splitting on ';'.
RE_LAMBDA = re.compile(r"\[\]\([^()]*\)\s*\{[^{}]*\}")

RE_NEWTABLE = re.compile(r"^lua_newtable\(L\)$")
RE_NEWMETATABLE = re.compile(r"^luaL_newmetatable\(L,\s*(.+)\)$")
RE_PUSHFUNC = re.compile(r"^lua_pushcfunction\(L,\s*(.+)\)$")
RE_PUSHCLOSURE = re.compile(r"^lua_pushcclosure\(L,\s*([^,]+),\s*\d+\)$")
RE_SETFIELD = re.compile(r'^lua_setfield\(L,\s*-2,\s*"([^"]+)"\)$')
RE_SETFIELD_TERNARY = re.compile(
    r'^lua_setfield\(L,\s*-2,\s*\w+\s*\?\s*"([^"]+)"\s*:\s*"([^"]+)"\)$'
)
RE_SETGLOBAL = re.compile(r'^lua_setglobal\(L,\s*"([^"]+)"\)$')
RE_POP = re.compile(r"^lua_pop\(L,\s*1\)$")


@dataclass
class Frame:
    kind: str  # "table" (plain lua_newtable) or "meta" (luaL_newmetatable)
    label: str | None = None
    entries: list[tuple[str, str]] = field(default_factory=list)


def extract(source_text: str) -> dict[str, list[tuple[str, str]]]:
    """Return {lua global name: [(key, cpp symbol), ...]} from lua_mods.cpp."""
    start = source_text.index(START_ANCHOR)
    end = source_text.index(END_ANCHOR, start) + len(END_ANCHOR)
    window = source_text[start:end]
    # A "//" comment has no ';' terminator, so a statement on the next line
    # would otherwise merge into the same ';'-delimited fragment as the
    # comment text and silently fail every anchored regex below.
    window = re.sub(r"//[^\n]*", "", window)
    window = RE_LAMBDA.sub("InlineLambda", window)

    stack: list[Frame] = []
    pending_push: str | None = None
    results: dict[str, list[tuple[str, str]]] = {}

    for raw in window.split(";"):
        stmt = " ".join(raw.split())
        # A loop/if body's closing '}' has no ';' of its own and merges into
        # the next statement's fragment (e.g. "} lua_setglobal(L, \"game\")").
        # Drop it so the anchored regexes below still match that statement.
        stmt = re.sub(r"^\}+\s*", "", stmt)
        if not stmt:
            continue

        if RE_NEWTABLE.match(stmt):
            stack.append(Frame(kind="table"))
        elif m := RE_NEWMETATABLE.match(stmt):
            stack.append(Frame(kind="meta", label=m.group(1)))
        elif m := RE_PUSHFUNC.match(stmt):
            pending_push = m.group(1)
        elif m := RE_PUSHCLOSURE.match(stmt):
            pending_push = m.group(1)
        elif m := RE_SETFIELD_TERNARY.match(stmt):
            if pending_push is None or not stack:
                raise ValueError(f"ternary setfield without a pending push: {stmt!r}")
            stack[-1].entries.append((m.group(1), pending_push))
            stack[-1].entries.append((m.group(2), pending_push))
            pending_push = None
        elif m := RE_SETFIELD.match(stmt):
            key = m.group(1)
            if pending_push is not None:
                if not stack:
                    raise ValueError(f"setfield with no open frame: {stmt!r}")
                stack[-1].entries.append((key, pending_push))
                pending_push = None
            else:
                if len(stack) < 2:
                    raise ValueError(f"setfield cannot close the outermost frame: {stmt!r}")
                child = stack.pop()
                parent = stack[-1]
                if key == "__index":
                    parent.entries.extend(child.entries)
                elif key == "__newindex":
                    pass  # metamethod plumbing only, not public API
                else:
                    parent.entries.extend((f"{key}.{k}", v) for k, v in child.entries)
        elif m := RE_SETGLOBAL.match(stmt):
            if not stack:
                raise ValueError(f"setglobal with no open frame: {stmt!r}")
            frame = stack.pop()
            results.setdefault(m.group(1), []).extend(frame.entries)
        elif RE_POP.match(stmt):
            if stack and stack[-1].kind == "meta":
                frame = stack.pop()
                if frame.label not in INTERNAL_LABELS:
                    name = LABEL_DISPLAY.get(frame.label, frame.label)
                    results.setdefault(name, []).extend(frame.entries)

    if len(stack) != 1:
        raise ValueError(f"expected exactly the trailing ctx frame left open, got {stack!r}")
    results.setdefault("ctx", []).extend(stack.pop().entries)
    results.pop("state", None)  # dynamic field proxy, not a named API surface
    return results


def render(extracted: dict[str, list[tuple[str, str]]], metadata: dict) -> str:
    problems: list[str] = []
    lines = [
        "<!-- AUTO-GENERATED by tools/gen-api-reference.py -- do not hand-edit. -->",
        "<!-- Edit docs/api/lua-runtime.json, then run: python tools/gen-api-reference.py -->",
        "",
        "# Lua 运行时 API 参考",
        "",
        "[API 索引](README.md) · [Mod 作者指南](../modding/README.md)",
        "",
        metadata["intro"],
        "",
    ]
    for table, group in metadata["tables"].items():
        cpp_by_key = dict(extracted.get(table, []))
        extracted_keys = set(cpp_by_key)
        meta_keys = set(group["entries"])
        problems += [f"{table}.{k}: in source but not in lua-runtime.json" for k in sorted(extracted_keys - meta_keys)]
        problems += [f"{table}.{k}: in lua-runtime.json but not in source" for k in sorted(meta_keys - extracted_keys)]

        lines.append(f"## {group['title']}")
        lines.append("")
        lines.append(group["summary"])
        lines.append("")
        lines.append("| 名称 | 签名 | 说明 | C++ 实现 |")
        lines.append("| --- | --- | --- | --- |")
        for key, info in group["entries"].items():
            cpp = cpp_by_key.get(key, "?")
            lines.append(f"| `{key}` | `{info['signature']}` | {info['summary']} | `{cpp}` |")
        lines.append("")

    if problems:
        raise ValueError("lua-runtime.json is out of sync with lua_mods.cpp:\n  " + "\n  ".join(problems))

    lines.append(
        "来源：对 `src/lua/lua_mods.cpp` 中 `Vm::Load` 里的函数/闭包注册语句做结构匹配后生成，"
        "说明文字取自 `docs/api/lua-runtime.json`。校验见 `tools/gen-api-reference.py --check`。"
    )
    lines.append("")
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="fail if docs/api/lua-runtime.md is stale")
    args = parser.parse_args()

    source_text = SOURCE.read_text(encoding="utf-8")
    metadata = json.loads(METADATA.read_text(encoding="utf-8"))

    try:
        rendered = render(extract(source_text), metadata)
    except ValueError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    if args.check:
        current = OUTPUT.read_text(encoding="utf-8") if OUTPUT.exists() else ""
        if current != rendered:
            print(f"error: {OUTPUT} is stale; run `python tools/gen-api-reference.py`", file=sys.stderr)
            return 1
        print(f"ok: {OUTPUT} matches {SOURCE}")
        return 0

    OUTPUT.write_text(rendered, encoding="utf-8")
    print(f"wrote {OUTPUT}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
