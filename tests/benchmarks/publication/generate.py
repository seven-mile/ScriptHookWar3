"""Generate a fresh, disposable package for the initialization/publication comparison."""
import argparse
import random
import string
from pathlib import Path

parser = argparse.ArgumentParser()
parser.add_argument("output", type=Path)
parser.add_argument("mode", choices=("initial", "runtime"))
parser.add_argument("count", type=int, choices=(1, 512, 4096))
args = parser.parse_args()
root = args.output
root.mkdir(parents=True, exist_ok=True)
if any(root.iterdir()):
    parser.error("output directory must be empty")
(root / "lua").mkdir()
rng = random.Random(13)
alphabet = string.ascii_letters + string.digits
manifest = ['id = "forge"', 'version = "1.0.0"', '[modules]', 'rows = "rows.lua"']
blocks = (args.count + 255) // 256
for block in range(blocks):
    name = f"part{block}"
    manifest.append(f'{name} = "{name}.lua"')
    rows = []
    # W3U uses 25 bytes of overhead per custom row with one string.
    # 4096 * (230 + 25) + 694 + 52 bytes of framing = 1,045,226.
    for i in range(block * 256, min(args.count, (block + 1) * 256)):
        width = 192 if args.count != 4096 else 230 + (i < 694)
        rows.append('"' + "".join(rng.choices(alphabet, k=width)) + '"')
    (root / "lua" / f"{name}.lua").write_text("return {" + ",".join(rows) + "}", encoding="ascii")
(root / "mod.toml").write_text("\n".join(manifest) + "\n", encoding="ascii")
(root / "lua" / "rows.lua").write_text(f"local blocks, count = {blocks}, {args.count}\n" + r"""
local function id(i) return string.format("y%03X",i) end
local function populate(data,block)
    local base = data.units.hfoo
    for k,tip in ipairs(require("part"..block)) do
        local unit = base:derive(id(block*256+k-1))
        unit.utub = tip
    end
end
local function verify(data,round)
    for i = 0,blocks-1 do
        local tips = require("part"..i)
        for _,k in ipairs({1,#tips}) do
            local n = i*256+k-1
            local tip = n == 0 and round > 0 and ("edit "..round) or tips[k]
            assert(data.units[id(n)].utub == tip)
        end
    end
end
return {blocks=blocks,count=count,populate=populate,verify=verify,id=id}
""", encoding="ascii")
if args.mode == "initial":
    (root / "data.lua").write_text("""
local rows = require("rows")
for i=0,rows.blocks-1 do rows.populate(data,i) end
""", encoding="ascii")
(root / "main.lua").write_text("local initial = " + str(args.mode == "initial").lower() + r"""
local rows = require("rows")
local J = jass.call
return function(ctx)
    game.log("forge factory")
    local stage = initial and 0 or -1
    local player = J("Player",0)
    -- Separate callbacks respect the per-call Lua budget. One frame, one publication.
    if not initial then
        for i=0,rows.blocks-1 do
            ctx.session.every(0.5,function()
                if stage ~= -1 then return end
                ctx.objects.edit(function(data) rows.populate(data,i) end,function(status)
                    assert(status == "applied")
                    if i == rows.blocks-1 then stage = 0 end
                end)
            end)
        end
    end
    ctx.session.every(0.5,function()
        if stage < 0 then return end
        game.log("forge check "..stage)
        local round = stage
        ctx.objects.read(function(data) rows.verify(data,round) end)
        if round == 0 then
            game.log("forge create")
            for _,i in ipairs({0,rows.count-1}) do
                local id = string.unpack(">I4",rows.id(i))
                local u = assert(J("CreateUnit",player,id,0,0,0))
                assert(J("GetUnitTypeId",u) == id and J("GetUnitName",u) == J("GetObjectName",id))
                J("RemoveUnit",u)
            end
            game.log("forge verified")
        end
        if initial or round == 3 then
            stage = -2
            game.log("forge complete")
            return
        end
        stage = -2
        ctx.objects.edit(function(data)
            data.units[rows.id(0)].utub = "edit "..(round+1)
        end,function(status)
            assert(status == "applied")
            stage = round+1
        end)
    end)
    return {schema=1,fields={round=1},on_create=function() game.log("forge ready") end}
end
""", encoding="ascii")
