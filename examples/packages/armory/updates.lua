local guard = data.units.hZ71
guard.life.max = guard.life.max + 100
guard.attacks[1].base_damage = guard.attacks[1].base_damage + 5
local veteran = guard:clone("hZ72")
veteran.name = "Frontier Veteran"
veteran.life.max = veteran.life.max + 100
veteran.uico = assets.path("crest", "frontier")
data.units.hbar.trains:append(veteran)
