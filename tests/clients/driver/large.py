"""Add 512 deterministic short tooltips to the capacity fixture."""
import random
import string
import sys
from pathlib import Path

root = Path(sys.argv[1])
rng = random.Random(13)
alphabet = string.ascii_letters + string.digits
with (root / "mod.toml").open("a", encoding="utf8") as manifest:
    for i in range(8):
        manifest.write(f'\nblock{i} = "block{i}.lua"\n')
        rows = ['"' + "".join(rng.choices(alphabet, k=192)) + '"' for _ in range(64)]
        (root / "lua" / f"block{i}.lua").write_text("return {" + ",".join(rows) + "}", encoding="ascii")
main = (Path(__file__).parent / "capacity.lua").read_text(encoding="utf8")
main = main.replace("local phase", """local blocks = {}
    for i = 0,7 do blocks[i] = require("block"..i) end
    local phase""")
main = main.replace("return recipe(data)", """local id = recipe(data)
                local base = data.units.hfoo
                for i = 0,7 do
                    for _,tip in ipairs(blocks[i]) do
                        local unit = base:derive()
                        unit.utub = tip
                    end
                end
                return id""")
main = main.replace("return data.units.z000.life.max", """
                    assert(data.units.z001.utub == blocks[0][1])
                    assert(data.units.z0E8.utub == blocks[7][64])
                    return data.units.z000.life.max""")
(root / "main.lua").write_text(main, encoding="utf8")
