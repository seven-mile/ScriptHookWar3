local runes = data.upgrades.Rhme:clone("RZ01")
local dice = runes.effects[1]
assert(dice.kind == "ratd")
dice.base, dice.increment = 3, 4
runes.level_count = 2
for i = 1, 2 do
    local level = runes.levels[i]
    level.name = "Runic Metallurgy " .. i
    level.tip = "Research " .. level.name
    level.ubertip = "Improves Footman weapon damage."
end
data.units.hbar.researches:append(runes)
data.units.hfoo.upgrades:append(runes)
