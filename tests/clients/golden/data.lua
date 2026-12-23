if not register then return end
-- Effective base layer. Install as mods/golden/data.lua.
local charm = objects.ability("ANch"):derive("AZ01")
charm:set("arlv", 6)
charm:set("Nch1", 999, "int", 1, 1)
charm:set("amcs", 0, "int", 1)
charm:set("acdn", 0, "unreal", 1)
charm:set("aran", 1200, "unreal", 1)
charm:set("anam", "Dominion")
charm:set("aret", "Learn Dominion")
charm:set("arut", "Take control of a target.")
charm:set("atp1", "Dominion", "string", 1)
charm:set("aub1", "Take control of a target.", "string", 1)
charm:set("atar", "air,ground,structure,ward,enemy,neutral,friend,vulnerable,invulnerable", "string", 1)

local hero = objects.unit("Hpal"):derive("HZ01")

for key, value in pairs({
    unam = "Golden Archimonde", upro = "Aureon", uhot = "G",
    utip = "Summon |cffffcc00G|rolden Archimonde",
    utub = "Ranged intelligence hero. Learns Dominion at level 6.",
    umdl = [[units\demon\Warlock\Warlock.mdl]],
    uico = [[ReplaceableTextures\CommandButtons\BTNArchimonde.blp]],
    usnd = "Warlock", upra = "INT", uhab = "AHhb,AHds,AHad,AZ01",
    ua1w = "missile", ua1g = "air,ground,structure,debris,item,ward",
    ua1m = [[Abilities\Weapons\DemonHunterMissile\DemonHunterMissile.mdl]],
    upru = 1, ubpx = 0, ubpy = 1, uclr = 255, uclg = 205, uclb = 65,
    ustr = 21, uagi = 17, uint = 20, ua1d = 60, ua1s = 20, ua1b = 180,
    ua1r = 600, ua1z = 900, ubld = 3,
}) do hero:set(key, value) end
hero:set("usca", 2.8, "real"):set("ussc", 3.5, "real")
for key, value in pairs({ ustp = 30, uagp = 30, uinp = 40, ua1c = 2 }) do
    hero:set(key, value, "unreal")
end
objects.unit("HERO"):set("udep", "Hamg,Hblm,Hmkg,Hpal,Obla,Ofar,Oshd,Otch,Edem,Ekee,Emoo,Ewar,Ucrl,Udea,Udre,Ulic,Npbm,Nbrn,Nngs,Nplh,Nbst,Nalc,Ntin,Nfir,HZ01")
objects.unit("halt"):set("utra", "Hamg,Hmkg,Hpal,Hblm,HZ01")

-- A second, cold chain in the same batch: building -> recruit -> ability.
objects.ability("Adef"):derive("AZ02"):set("anam", "Golden Guard")
local recruit = objects.unit("hfoo"):derive("hZ03")
recruit:set("unam", "Golden Squire"):set("uabi", "AZ02"):set("ubld", 1)
objects.unit("hbar"):derive("hZ02"):set("utra", "hZ03")
