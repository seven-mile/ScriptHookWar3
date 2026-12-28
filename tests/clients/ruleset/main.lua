local J = jass.call
local function id(key) return (string.unpack(">I4", key)) end

return function(ctx)
    local p = J("Player", 0)
    local roc = J("VersionGet") == J("ConvertVersion", 0)
    local function exists(rows, key)
        for _, k in ipairs(rows:ids()) do if k == key then return true end end
        return false
    end
    local function check(key, status, expected)
        game.log("rules " .. key .. " " .. status)
        assert(status == expected)
    end
    local phase = 1
    return {
        schema = 1,
        on_frame = function()
            local i = phase
            phase = nil
            if i == 1 then
                game.log("rules world " .. (roc and "RoC" or "TFT"))
                ctx.objects.edit(function(d)
                    assert(exists(d.units, "Hblm"))
                    d.units.hfoo:derive("hZr0").uhpm = 611
                    d.units.Hblm:derive("HZr1").uhpm = 712
                end, function(status)
                    check("mixed", status, roc and "rejected" or "applied")
                    phase = 2
                end)
            elseif i == 2 then
                ctx.objects.edit(function(d)
                    assert(exists(d.units, "hZr0") == not roc)
                    assert(exists(d.units, "HZr1") == not roc)
                    if not exists(d.items, "ssan") then
                        game.log("rules staff absent")
                        return false
                    end
                    d.items.ssan:clone("IZr1").name = "Test staff"
                    return true
                end, function(status, present)
                    check("staff", status, roc and present and "rejected" or "applied")
                    phase = 3
                end)
            elseif i == 3 then
                ctx.objects.edit(function(d)
                    if roc then
                        assert(not exists(d.items, "IZr1"))
                        d.units.hfoo:derive("hZr0")
                    end
                    d.units.hZr0.uhpm = 733
                    d.items.rat6:derive("IZr0").name = "Test claws"
                    d.abilities.ANch:derive("AZr0").levels[1].mana_cost = 8
                end, function(status)
                    check("follow-up", status, "applied")
                    local u = assert(J("CreateUnit", p, id("hZr0"), 0, 0, 0))
                    assert(u.life.max == 733)
                    assert(J("CreateItem", id("IZr0"), 0, 0))
                    assert(J("UnitAddAbility", u, id("AZr0")) == not roc)
                    game.log("rules complete")
                end)
            end
        end,
    }
end
