-- Replace the main.lua of examples/abilities. Keep the inspector module.
local J, inspector = jass.call, require("inspector")
local function raw(s) return (string.unpack(">I4", s)) end

return function(ctx)
    local p, step, hits = J("GetLocalPlayer"), 0, 0
    local unit, target, attack, old

    local function check_identity()
        assert(rawequal(unit, selection.focus()))
        local seen = {}
        for _, a in ipairs(unit:abilities()) do
            assert(a:is_a("agent") and a:is_valid() and a:is_attached() and a.unit == unit)
            seen[a] = true
        end
        attack = unit.attack.ability
        assert(seen[attack] and seen[unit.movement.ability])
        assert(rawequal(attack, unit:ability("Aatk")))
        assert(rawequal(unit.movement.ability, unit:ability("Amov")))
        assert(unit:ability("AInv") == nil and unit:ability("Aihn").class == "AInv")
        assert(#unit:abilities_of_class("AInv") == 1)
        assert(not attack:enable() and not attack:enable(true))
        game.log("inspector " .. inspector.describe(unit))

        local hero = J("CreateUnit", p, raw("Hpal"), 800, 0, 0)
        local first = assert(J("UnitAddItemById", hero, raw("rat6")))
        assert(J("UnitAddItemById", hero, raw("rat6")))
        local pair = hero:abilities("AIt6")
        assert(#pair == 2 and pair[1] ~= pair[2] and #hero:abilities_of_class("AIat") == 2)
        J("RemoveItem", first)
        assert(#pair == 2 and #hero:abilities("AIt6") == 1)
        assert(pair[1]:is_attached() ~= pair[2]:is_attached())
        J("RemoveUnit", hero)

        for i = 1, 8 do
            assert(J("UnitAddAbility", unit, raw("AHbz")))
            local a = unit:ability("AHbz")
            assert(a ~= old and a:disable(true) and a.hidden and a.disabled)
            if old then
                assert(not old:is_attached() and not old:enable(true))
                assert(a.disable_count == 1 and a.hide_count == 1)
            end
            assert(J("UnitRemoveAbility", unit, raw("AHbz")))
            old = a
        end
    end

    local function phase(depth)
        J("IssueImmediateOrder", unit, "stop")
        assert(attack.disable_count == depth and attack.disabled == (depth > 0))
        assert(not attack.hidden and attack.hide_count == 0)
        hits = 0
        assert(J("IssueTargetOrder", unit, "attack", target))
        game.log("ability depth " .. depth)
    end

    ctx.session.every(0.25, function()
        step = step + 1
        if step == 1 then
            unit = J("CreateUnit", p, raw("hfoo"), -100, 300, 0)
            target = J("CreateUnit", J("Player", 15), raw("hfoo"), -20, 300, 180)
            J("PauseUnit", target, true)
            J("SetUnitInvulnerable", unit, true)
            J("ClearSelection")
            J("SelectUnit", unit, true)
            local t = J("CreateTrigger")
            J("TriggerRegisterUnitEvent", t, target, J("ConvertUnitEvent", 52))
            J("TriggerAddAction", t, jass.code("hit"))
        elseif step == 4 then
            check_identity()
            phase(0)
        elseif step == 16 then
            assert(hits > 0 and inspector.disarm(unit, true))
            phase(1)
        elseif step == 28 then
            assert(hits == 0 and inspector.disarm(unit, true))
            phase(2)
        elseif step == 40 then
            assert(hits == 0 and inspector.disarm(unit, false))
            phase(1)
        elseif step == 52 then
            assert(hits == 0 and inspector.disarm(unit, false))
            phase(0)
        elseif step == 64 then
            assert(hits > 0 and not attack:enable())
            game.log("ability complete")
        end
    end)
    return {schema = 1, actions = {hit = function()
        if J("GetEventDamageSource") == unit and J("GetEventDamage") > 0 then hits = hits + 1 end
    end}}
end
