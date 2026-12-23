local boost = false
if not boost then return end
-- Set boost above for the separate full-load control.
local hero = objects.unit("HZ01")
local factor = 10
local primary = hero:get("uint")
hero:set("ua1b", (hero:get("ua1b") + primary) * factor - primary)
hero:set("ua1d", hero:get("ua1d") * factor)
for _, field in ipairs({"ustp", "uagp", "uinp"}) do
    hero:set(field, hero:get(field) * factor, "unreal")
end
hero:set("umdl", [[units\human\Rifleman\Rifleman.mdl]])
hero:set("usnd", "Footman"):set("uabi", "AInv,Argl")
objects.ability("AZ01"):set("aran", 1800, "unreal", 1):set("anam", "Golden Dominion")
objects.unit("halt"):set("utra", "HZ01,Hpal"):set("upat", [[PathTextures\4x4Simple.tga]])
hero:set("unam", "Radiant Archimonde")
objects.ability("AZ01"):set("atp1","Golden Dominion","string",1)
