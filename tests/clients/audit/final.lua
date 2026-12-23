-- Check stock rows as well as the two package contributions.
local trains = data.units.hbar.trains
assert(#trains >= 5)
assert(trains[1].id == "hfoo" and trains[2].id == "hrif" and trains[3].id == "hkni")
assert(trains[#trains-1].id == "hZ71" and trains[#trains].id == "hZ72")
assert(#data.units.halt.trains >= 3)
assert(data.units.hfoo.name and #data.units.hfoo.name > 0)
assert(data.abilities.AHhb.levels[2].Hhb1 == 400)
