-- Install as examples/combat/main.lua with combat-data.lua as final.lua.
local J, squad = jass.call, require("squad")
local function near(x, y)
    assert(math.abs(x - y) < 0.002, string.format("expected %.5f, got %.5f", y, x))
end
return function(ctx)
    local p, step = J("GetLocalPlayer"), 0
    local hero, target, timer, w, last
    local hits, expected = 0, 0
    local function distance()
        local x = J("GetUnitX", hero) - J("GetUnitX", target)
        local y = J("GetUnitY", hero) - J("GetUnitY", target)
        return math.sqrt(x*x + y*y)
    end
    local function strike()
        if J("GetEventDamageSource") ~= hero then return end
        local now = J("TimerGetElapsed", timer)
        if not last then game.log("combat impact " .. distance()) end
        near(distance(), 300)
        near(J("GetEventDamage"), expected)
        if last then near(now - last, w.interval) end
        hits, last = hits + 1, now
    end
    ctx.session.every(0.25, function()
        step = step + 1
        if step == 1 then
            hero = J("CreateUnit", p, 0x4870616c, 0, 0, 0)
            target = J("CreateUnit", J("Player", 15), 0x68666f6f, 300, 0, 180)
            J("PauseUnit", target, true)
            assert(not hero.defense.invulnerable)
            J("SetUnitInvulnerable", hero, true)
            assert(hero.defense.invulnerable)
            J("SetUnitInvulnerable", hero, false)
            assert(not hero.defense.invulnerable)
            J("ClearSelection")
            J("SelectUnit", hero, true)
            w = hero.attack.weapons[1]
            assert(w.enabled and not hero.attack.weapons[2].enabled)
            assert(hero.defense.armor_type == "hero")
            assert(target.defense.armor_type == "large")
            game.log("combat before " .. squad.inspect(hero))
        elseif step == 4 then
            local a, d = hero.attack, hero.defense
            local other = a.weapons[2]
            assert(#a.weapons == 2 and rawequal(a.weapons[1], w))
            assert(rawequal(selection.focus().attack, a) and rawequal(w.unit, d.unit))
            local base, second, speed, armor = w.base_damage, other.base_damage, a.speed_multiplier, d.armor
            local item = assert(J("UnitAddItemById", hero, 0x72617466))
            assert(w.bonus_damage == 15)
            assert(squad.promote(p) == 1)
            assert(w.bonus_damage == 20)
            J("RemoveItem", item)
            assert(w.base_damage == base + 10 and other.base_damage == second + 10)
            assert(w.bonus_damage == 5 and other.bonus_damage == 5)
            near(a.speed_multiplier, speed + 0.25)
            near(d.armor, armor + 3)
            assert(w.dice == 1 and w.sides == 1)
            local range, cooldown = other.range, other.cooldown
            w:add_dice(1)
            w:add_base_damage(3)
            w:add_bonus_damage(2)
            w.cooldown, w.range = 1.2, 350
            near(w.range, 350)
            near(other.range, range)
            near(other.cooldown, cooldown)
            assert(other.base_damage == second + 10 and other.bonus_damage == 5)
            assert(w.base_min == base + 15 and w.base_max == w.base_min)
            expected = base + 22
            assert(w.min_damage == expected and w.max_damage == expected)
            near(w.interval, 1.2 / (speed + 0.25))
            game.log("combat elite " .. squad.inspect(hero))
            local t = J("CreateTrigger")
            J("TriggerRegisterUnitEvent", t, target, J("ConvertUnitEvent", 52))
            J("TriggerAddAction", t, jass.code(strike))
            timer = J("CreateTimer")
            J("TimerStart", timer, 100, false, nil)
            -- Initial pathing correction and idle acquisition differ between maps.
            J("IssueImmediateOrder", hero, "stop")
            J("SetUnitX", target, J("GetUnitX", hero) + 300)
            J("SetUnitY", target, J("GetUnitY", hero))
            near(distance(), 300)
            assert(J("IssueTargetOrder", hero, "attack", target))
        elseif step == 20 then
            assert(hits >= 3, "too few attacks")
            game.log("combat complete " .. hits)
        end
    end)
    return {schema = 1}
end
