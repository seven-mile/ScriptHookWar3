local identity = require("identity")
local guard = data.units.hfoo:derive(identity.id)
guard.name = "Frontier Guard"
guard.life.max = 600
guard.attacks[1].base_damage = 20
guard.uico = identity.crest
data.units.hbar.trains:append(guard)
