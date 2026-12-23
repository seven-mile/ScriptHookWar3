local unit = objects.unit
local ability = objects.ability("AHhb")
-- Mirror Data Stage reads into observable fields on a different unit.
local mirror = unit("hpea")
mirror:set("uhpm", unit("hfoo"):get("uhpm"))
mirror:set("ua1b", ability:get("amcs", 1))
mirror:set("ua1d", ability:get("amcs", 2))
for _, id in ipairs(objects.unit_ids()) do
    if id == "hC01" then unit(id):set("ua1b", 66) end
end
