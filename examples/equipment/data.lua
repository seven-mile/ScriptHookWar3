local claws = data.items.rat6
local damage = data.abilities.AIt6:clone("Aeq1")
damage.levels[1].Iatt = 37

local strength = data.abilities.AIs3:clone("Aeq2")
strength.levels[1].Istr = 17

local blade = claws:clone("Ieq1")
blade.name = "Dragon Fang"
blade.tip = "Buy Dragon Fang"
blade.ubertip = "Grants 37 bonus attack damage and 17 Strength."
blade.description = blade.ubertip
blade.gold_cost = 317
blade.abilities = {damage, strength}
blade.stock.start = 0
blade.stock.regen = 5
if data.schema.items:field("isit") then blade.isit = 1 end
data.units.hvlt.sells:append(blade)
