local lab = data.units.hbar:clone("hZ43")
local house = data.units.hhou:clone("hZ41")
local gate = data.upgrades.Rhme:clone("RZ41")
local first = data.upgrades.Rhme:clone("RZ43")
local second = data.upgrades.Rhme:clone("RZ44")
lab.researches = {first, second}
first.levels[1].requirements = {{target = house}, {target = gate, amount = 2}}
second.levels[1].requirements = first.levels[1].requirements
