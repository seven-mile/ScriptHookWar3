"""Generate one offline Session benchmark package."""
import argparse
from pathlib import Path
from shutil import copyfile

parser = argparse.ArgumentParser()
parser.add_argument("output", type=Path)
parser.add_argument("rows", type=int, choices=(1, 512, 4000))
args = parser.parse_args()
root = args.output
root.mkdir(parents=True, exist_ok=False)
(root / "lua").mkdir()
copyfile(Path(__file__).resolve().parents[3] / "examples/fusion/lua/recipe.lua", root / "lua/recipe.lua")
(root / "mod.toml").write_text('id = "audit"\nversion = "1.0.0"\n[modules]\nrecipe = "recipe.lua"\n')
(root / "data.lua").write_text(f"""
local base = data.units.hfoo
for i=0,{args.rows - 1} do
    base:derive(string.format("y%03X", i)).life.max = 1000 + i
end
""")
copyfile(Path(__file__).with_name("main.lua"), root / "main.lua")
