#!/usr/bin/env python3
"""Generate docs/api/lua-runtime.md from the Lua globals registered in
src/lua/lua_mods.cpp.

This only reads source files; it never changes engine/runtime code. The
extractor recognizes the registration idiom for exposing a C
function to Lua -- a sequence of ``lua_pushcfunction``/``lua_pushcclosure``
calls paired with ``lua_setfield``, closed by ``lua_setglobal`` (for a
global table), a nested ``lua_setfield`` (for a table assigned as a field
of another, e.g. the factory-only ``ctx`` argument), or ``lua_pop`` (for a
plain metatable). Handle members and component fields are read separately. Each
extracted name must have a matching entry in docs/api/lua-runtime.json,
which carries the hand-written signature and one-line description; a name
on either side without a match on the other fails the run. That is the
"validation" half of this tool.

Usage:
    python tools/gen-api-reference.py            # (re)write docs/api/lua-runtime.md
    python tools/gen-api-reference.py --check    # fail if the checked-in file is stale

The object model has fixed collections, methods and aliases in the embedded
Lua sources. Actual editor fields depend on the running game's schema.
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
INTERNAL_LABELS = {"jass::handleMeta", "jass::codeMeta", "components::meta", "equipment::meta"}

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
                    results.setdefault(frame.label, []).extend(frame.entries)

    if len(stack) != 1:
        raise ValueError(f"expected exactly the trailing ctx frame left open, got {stack!r}")
    results.setdefault("ctx", []).extend(stack.pop().entries)
    results.pop("state", None)  # dynamic field proxy, not a named API surface
    members = source_text.split("Member members[] = {", 1)[1].split("};", 1)[0]
    for owner, key, cpp in re.findall(r'\{"(\w+)", "(\w+)", ([\w:<>]+),', members):
        results.setdefault(owner, []).append((key, cpp))
    source = SOURCE.with_name("components.h").read_text(encoding="utf-8")
    for owner, reader in (("appearance", "ReadAppearance"), ("animation", "ReadAnimation"), ("vital", "ReadVital"),
                          ("inventory", "ReadInventory"), ("hero", "ReadHero"), ("attribute", "ReadAttribute")):
        body = source.split(f"inline int {reader}(", 1)[1].split("\n  }", 1)[0]
        results[owner] = [(key, f"components::{reader}")
                          for key in dict.fromkeys(re.findall(r'key == "(\w+)"', body))]
    grant = SOURCE.with_name("inventory.h").read_text(encoding="utf-8")
    body = grant.split("inline int ReadGrant(", 1)[1].split("\n  }", 1)[0]
    results["grant"] = [(key, "equipment::ReadGrant") for key in re.findall(r'key == "(\w+)"', body)]
    index = source.split("inline int Index(", 1)[1].split("inline int Write(", 1)[0]
    # The two weapon views inherit the masked operations from the shared branch.
    _, fields = index.split("if (r.view == View::Movement)", 1)
    movement, fields = fields.split("else if (r.view == View::Defense)", 1)
    defense, fields = fields.split("const auto a = r.attack(L);", 1)
    shared, fields = fields.split("else if (r.view == View::Attack)", 1)
    attack, weapon = fields.split("const auto w = a.weapon(", 1)
    for owner, branch in (("movement", movement), ("defense", defense),
                          ("attack", shared + attack), ("weapon", shared + weapon)):
        results[owner] = [(key, "components::Index") for key in re.findall(r'key == "(\w+)"', branch)]
    return results


def object_api() -> tuple[set[str], str]:
    """Read fixed names from the embedded Lua, without guessing per-client SLK fields."""
    model = SOURCE.with_name("object_model.inc").read_text(encoding="utf-8")
    bridge = SOURCE.with_name("object_data.cpp").read_text(encoding="utf-8")

    def section(source: str, start: str, end: str) -> str:
        match = re.search(start + "(.*?)" + end, source, re.S)
        if not match:
            raise ValueError(f"cannot identify Lua declarations starting with {start}")
        return match.group(1)

    refs = section(model, r"local\s+refs\s*=\s*{", "}")
    names = {"data." + key for key in re.findall(r"(\w+)\s*=", refs)}
    for owner, label in (("ops", "object"), ("methods", "list"), ("privateOps", "definition")):
        names.update(label + ":" + key for key in re.findall(rf"function {owner}:(\w+)\(", model))
    catalog = section(model, r"schema\[key\]\s*=\s*{", r"\n\s*}")
    names.update("schema:" + key for key in re.findall(r"(\w+)\s*=\s*function\s*\(", catalog))
    raw = section(bridge, r"\bobjects\s*=\s*{", r'\)LUA"')
    names.update("objects." + key for key in re.findall(r"(\w+)\s*=\s*function\s*\(", raw))
    names.update("ref:" + key for key in re.findall(r"function methods:(\w+)\(", raw))
    aliases = model[model.index("local unitAliases="):model.index("local aliases=")].strip()
    return names, aliases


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
    for table in sorted(extracted.keys() - metadata["tables"].keys()):
        problems.append(f"{table}: missing API table in lua-runtime.json")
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
            signature = info["signature"].replace("|", r"\|")
            lines.append(f"| `{key}` | `{signature}` | {info['summary']} | `{cpp}` |")
        lines.append("")

    names, aliases = object_api()
    api = metadata["objects"]
    entries = api["entries"]
    problems += [f"{k}: missing from lua-runtime.json" for k in sorted(names - entries.keys())]
    problems += [f"{k}: missing from embedded Lua" for k in sorted(entries.keys() - names)]
    lines.extend(["## 物编 API", "", api["summary"], "",
                  "| 签名 | 说明 |", "| --- | --- |"])
    for info in entries.values():
        lines.append(f"| `{info['signature']}` | {info['summary']} |")
    lines.extend(["", "### 固定字段别名", "", api["aliases"], "", "```lua", aliases, "```", ""])

    if problems:
        raise ValueError("lua-runtime.json is out of sync with Lua bindings:\n  " + "\n  ".join(problems))

    lines.append(
        "固定名称取自 `src/lua/` 的运行时注册及内嵌 Lua，"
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
        print(f"ok: {OUTPUT} matches the Lua bindings")
        return 0

    OUTPUT.write_text(rendered, encoding="utf-8")
    print(f"wrote {OUTPUT}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
