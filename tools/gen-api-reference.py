#!/usr/bin/env python3
"""Generate the Markdown and LuaLS references from the Lua bindings and docs/api/lua-runtime.json.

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
    python tools/gen-api-reference.py            # write Markdown and LuaLS
    python tools/gen-api-reference.py --check    # fail if a generated file is stale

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
    # Document the union of registrations across supported clients.
    window = re.sub(r"(?m)^\s*if \(SessionSupport\(\)\.\w+\) \{", "", window)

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
        elif stmt == "script::PushVM(L)":
            pending_push = "script::PushVM"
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
    members = "\n".join(re.findall(r"static constexpr Member \w+\[\] = \{(.*?)\};", source_text, re.S))
    for owner, key, cpp in re.findall(r'\{"(\w+)", "(\w+)", ([\w:<>]+),', members):
        results.setdefault(owner, []).append((key, cpp))
    source = SOURCE.with_name("components.h").read_text(encoding="utf-8")
    for owner, reader in (("appearance", "ReadAppearance"), ("animation", "ReadAnimation"), ("vital", "ReadVital"),
                          ("queue", "ReadQueue"), ("inventory", "ReadInventory"), ("hero", "ReadHero"), ("attribute", "ReadAttribute")):
        body = source.split(f"inline int {reader}(", 1)[1].split("\n  }", 1)[0]
        results[owner] = [(key, f"components::{reader}")
                          for key in dict.fromkeys(re.findall(r'key == "(\w+)"', body))]
    upgrade = SOURCE.with_name("upgrade.h").read_text(encoding="utf-8")
    body = upgrade.split("inline int Read(", 1)[1].split("\n  }", 1)[0]
    results["upgrade"] = [(key, "upgrades::Read") for key in re.findall(r'key == "(\w+)"', body)]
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
    for owner, label in (("ops", "object"), ("methods", "list"), ("privateOps", "definition"),
                         ("rows", "collection")):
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
        signature = info["signature"].replace("|", r"\|")
        lines.append(f"| `{signature}` | {info['summary']} |")
    lines.extend(["", "### 固定字段别名", "", api["aliases"], "", "```lua", aliases, "```", ""])

    types = metadata["types"]
    lines.extend(["### 签名中的类型", "", "参数名后的 `?` 表示可省略，类型后的 `?` 表示可能为 nil。"
                  "`self` 表示同一家族的对象。下列记录只列出固定字段和索引。", "",
                  "| 类型 | 定义 |", "| --- | --- |"])
    for name, value in types["aliases"].items():
        alias = value.replace("|", r"\|")
        lines.append(f"| `{name}` | `{alias}` |")
    lines.extend(["", "| 类型 | 继承自 | 补充字段和索引 |", "| --- | --- | --- |"])
    for name in sorted(types["fields"].keys() | types["bases"].keys()):
        base = types["bases"].get(name, "—")
        cells = [f"`{k}: {v}`" for k, v in types["fields"].get(name, {}).items()]
        row = ", ".join(cells).replace("|", r"\|")
        lines.append(f"| `{name}` | {base} | {row or '—'} |")
    lines.append("")

    if problems:
        raise ValueError("lua-runtime.json is out of sync with Lua bindings:\n  " + "\n  ".join(problems))

    lines.append(
        "固定名称取自 `src/lua/` 的运行时注册及内嵌 Lua，"
        "说明文字取自 `docs/api/lua-runtime.json`。校验见 `tools/gen-api-reference.py --check`。"
    )
    lines.append("")
    return "\n".join(lines)


def luals(metadata: dict) -> str:
    """Render the fixed API. Signatures use simple named types, with callbacks
    and policy literals declared once under types.aliases."""
    types = metadata["types"]
    fields = {name: dict(group) for name, group in types["fields"].items()}
    groups = {}
    summaries = {}

    def add(owner, key, entry):
        groups.setdefault(owner, {})[key] = entry

    for name, group in metadata["tables"].items():
        summaries[name] = group["summary"]
        for key, entry in group["entries"].items():
            if "." in key:  # ctx is a factory parameter with nested tables.
                child, key = key.split(".")
                owner = name + "_" + child
                fields.setdefault(name, {})[child] = owner
            else:
                owner = name
            add(owner, key, entry)
    for key, entry in metadata["objects"]["entries"].items():
        owner, name = re.split(r"[.:]", key)
        if owner == "data":
            match = re.fullmatch(r"data\.(\w+)\[id(?: \| (\w+))?\] -> (\w+\?)", entry["signature"])
            if not match or match[1] != name:
                raise ValueError(f"invalid collection signature for {key}")
            fields.setdefault("data", {})[name] = name
            fields[name] = {"[string]": match[3]}
            if match[2]:
                fields[name][f"[{match[2]}]"] = match[3]
            summaries[name] = entry["summary"]
        else:
            add(owner, name, entry)

    model = SOURCE.with_name("object_model.inc").read_text(encoding="utf-8")
    catalog = re.search(r"local\s+families\s*=\s*\{(.*?)\}", model, re.S)
    if not catalog:
        raise ValueError("cannot identify schema catalog in object_model.inc")
    fields["data"]["schema"] = "catalog"
    fields["catalog"] = {k: "schema" for k in re.findall(r"(\w+)\s*=", catalog[1])}

    # LuaLS resolves inherited "self" to the declaring class. Specialize
    # those return types so a cloned item still exposes its item fields.
    for child, parent in types["bases"].items():
        for key, entry in groups.get(parent, {}).items():
            if entry["signature"].endswith(" -> self"):
                add(child, key, entry)

    names = fields.keys() | groups.keys() | types["aliases"].keys()

    def qualify(value: str) -> str:
        def replace(m):
            name = m[0]
            if name.startswith("'") or name in {"nil", "number", "integer", "boolean", "string", "any",
                                               "table", "function", "fun", "self"}:
                return name
            if name not in names:
                raise ValueError(f"unknown type {name!r} in {value!r}")
            return "shw3." + name
        return re.sub(r"'[^']*'|\b\w+\b(?!:)", replace, value.replace(" | ", "|"))

    lines = ["---@meta", "-- Generated by tools/gen-api-reference.py. Editor library only.", "",
             "---@type table<string, integer>", "state = {}", ""]
    for name, alias in types["aliases"].items():
        lines.append(f"---@alias shw3.{name} {qualify(alias)}")
    lines.append("")

    for name in sorted(fields.keys() | groups.keys()):
        if name in summaries:
            lines.extend("---" + s for s in summaries[name].splitlines())
        base = types["bases"].get(name)
        lines.append(f"---@class shw3.{name}" + (": " + qualify(base) if base else ""))
        for key, kind in fields.get(name, {}).items():
            if key.startswith("["):
                key = qualify(key)
            lines.append(f"---@field {key} {qualify(kind)}")
        methods = []
        for key, entry in groups.get(name, {}).items():
            signature, _, result = entry["signature"].partition(" -> ")
            head, paren, args = signature.partition("(")
            if not head.endswith(("." + key, ":" + key)) or (paren and not args.endswith(")")):
                raise ValueError(f"wrong member in {signature}")
            if not paren:
                lines.append(f"---@field {key} {qualify(result)} # {entry['summary']}")
                continue
            methods.append("---" + entry["summary"])
            params = []
            for arg in args.removesuffix(")").split(", "):
                if not arg:
                    continue
                if arg == "...":
                    methods.append("---@vararg any")
                else:
                    if not re.fullmatch(r"\w+\??: .+", arg):
                        raise ValueError(f"invalid parameter {arg!r} in {signature}")
                    param, kind = arg.split(": ")
                    methods.append(f"---@param {param} {qualify(kind)}")
                    arg = param.removesuffix("?")
                params.append(arg)
            if result:
                methods.append("---@return " + qualify(name if result == "self" else result))
            separator = ":" if ":" in head else "."
            methods.extend([f"function {name}{separator}{key}({', '.join(params)}) end", ""])
        public = name in {"game", "jass", "ui", "selection", "objects", "data"}
        lines.extend([("" if public else "local ") + name + " = {}", ""])
        lines.extend(methods)
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="fail if Markdown or LuaLS output is stale")
    args = parser.parse_args()

    source_text = SOURCE.read_text(encoding="utf-8")
    metadata = json.loads(METADATA.read_text(encoding="utf-8"))

    try:
        files = {OUTPUT: render(extract(source_text), metadata),
                 OUTPUT.parent / "luals" / "shw3.lua": luals(metadata)}
    except ValueError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    for path, content in files.items():
        if args.check:
            if not path.exists() or path.read_text(encoding="utf-8") != content:
                print(f"error: {path} is stale; run `python tools/gen-api-reference.py`", file=sys.stderr)
                return 1
            print(f"ok: {path} matches the Lua bindings")
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(content, encoding="utf-8")
            print(f"wrote {path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
