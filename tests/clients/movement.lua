local J = jass.call
local function raw(id) return (string.unpack(">I4", id)) end

return function(ctx)
    local player, step = J("GetLocalPlayer"), 0
    local hero, m, caster, aura, boots
    local function near(x, y)
        assert(math.abs(x - y) < 0.002, string.format("expected %.5f, got %.5f", y, x))
    end
    local function sample(label, base, bonus, multiplier, speed)
        game.log(table.concat({"movement", label, m.base_speed, m.bonus_speed, m.speed_multiplier, m.speed}, " "))
        near(m.base_speed, base)
        near(m.bonus_speed, bonus)
        near(m.speed_multiplier, multiplier)
        near(m.speed, speed)
    end
    ctx.session.every(0.25, function()
        step = step + 1
        if step == 1 then
            hero = J("CreateUnit", player, raw("Hpal"), 0, 0, 0)
            m = assert(hero.movement)
            local other = J("CreateUnit", player, raw("hfoo"), 300, 0, 0)
            local limited = assert(other.movement)
            limited.base_speed = 300
            limited:add_speed(1)
            game.log("custom max " .. limited.speed)
            near(limited.speed, 370)
            limited:add_speed(-1.75)
            game.log("custom min " .. limited.speed)
            near(limited.speed, 190)
            J("RemoveUnit", other)
            m.base_speed = 300
            sample("base", 300, 0, 1, 300)
            m:add_speed(0.125)
            sample("boost", 300, 0, 1.125, 337.5)
            boots = assert(J("UnitAddItemById", hero, raw("bspd")))
            sample("boots", 300, 60, 1.125, 400)
            local pair = assert(J("UnitAddItemById", hero, raw("bspd")))
            sample("pair", 300, 60, 1.125, 400)
            J("RemoveItem", pair)
            m.base_speed = 350
            sample("high", 350, 60, 1.125, 400)
            m.base_speed = 300
            m:add_speed(-1)
            sample("low", 300, 60, 0.125, 150)
            m:add_speed(1)
            sample("uncap", 300, 60, 1.125, 400)
            aura = J("CreateUnit", player, raw("hfoo"), 150, 0, 0)
            assert(J("UnitAddAbility", aura, raw("AOae")))
        elseif step == 13 then
            sample("aura", 300, 60, 1.225, 400)
            caster = J("CreateUnit", J("Player", 12), raw("Hamg"), -250, 0, 0)
            assert(J("UnitAddAbility", caster, raw("Aslo")))
            J("SetUnitState", caster, J("ConvertUnitState", 2), 200)
            assert(J("IssueTargetOrder", caster, "slow", hero))
        elseif step == 20 then
            sample("slow", 300, 60, 0.625, 225)
            m.base_speed = 320
            sample("edit", 320, 60, 0.625, 237.5)
            J("RemoveUnit", caster)
            J("RemoveUnit", aura)
            J("UnitRemoveBuffs", hero, true, true)
        elseif step == 40 then
            sample("purged", 320, 60, 1.125, 400)
            J("RemoveItem", boots)
            sample("bare", 320, 0, 1.125, 360)
            m:add_speed(-0.125)
            sample("undo", 320, 0, 1, 320)
            game.log("movement complete")
        end
    end)
    return {schema = 1}
end
