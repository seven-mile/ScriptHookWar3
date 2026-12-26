-- Install as main.lua in an otherwise empty single-player package.
local J = jass.call
local function raw(s) return (string.unpack(">I4", s)) end

return function(ctx)
    local p, step = J("GetLocalPlayer"), 0
    local unit, move, defend
    local function sample(label, disabled, hidden)
        for _, a in ipairs({move, defend}) do
            assert(a.disable_count == disabled and a.hide_count == hidden)
            assert(a.disabled == (disabled > 0) and a.hidden == (hidden > 0))
        end
        local walk = J("IssuePointOrder", unit, "move", 300, 0)
        J("IssueImmediateOrder", unit, "stop")
        local shield = J("IssueImmediateOrder", unit, "defend")
        if shield then J("IssueImmediateOrder", unit, "undefend") end
        game.log(table.concat({"sample", label, disabled, hidden, tostring(walk), tostring(shield)}, " "))
    end

    local function duplicates()
        local hero = J("CreateUnit", p, raw("Hpal"), 800, 0, 0)
        assert(J("UnitAddItemById", hero, raw("rat6")))
        assert(J("UnitAddItemById", hero, raw("rat6")))
        local a, b = table.unpack(hero:abilities("AIt6"))
        assert(b:hide() and b.hidden and not a.hidden)
        assert(hero.attack.weapons[1].bonus_damage == 12)
        assert(b:show() and not b:show())
        J("RemoveUnit", hero)
    end

    ctx.session.every(0.25, function()
        step = step + 1
        if step == 1 then
            J("SetPlayerTechResearched", p, raw("Rhde"), 1)
            unit = J("CreateUnit", p, raw("hfoo"), 0, 0, 0)
            J("SetUnitInvulnerable", unit, true)
            move, defend = unit.movement.ability, unit:ability("Adef")
            J("ClearSelection")
            J("SelectUnit", unit, true)
        elseif step == 5 then
            sample("base", 0, 0)
        elseif step == 10 then
            assert(move:hide() and defend:hide())
        elseif step == 13 then
            sample("hidden", 0, 1)
        elseif step == 18 then
            for _, a in ipairs({move, defend}) do
                assert(a:hide() and a:disable() and a:show())
                assert(a.disable_count == 1 and a.hide_count == 1)
                assert(a:show() and not a:show() and not a:enable(true))
            end
        elseif step == 21 then
            sample("disabled", 1, 0)
        elseif step == 26 then
            for _, a in ipairs({move, defend}) do
                assert(a:enable() and a:disable(true) and a:hide() and a:enable(true))
                assert(not a.disabled and a.hide_count == 1 and not a:enable())
                assert(a:show())
            end
        elseif step == 29 then
            sample("clear", 0, 0)
        elseif step == 34 then
            duplicates()
            game.log("visibility complete")
        end
    end)
    return {schema = 1}
end
