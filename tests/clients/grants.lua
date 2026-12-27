-- Install in examples/affixes with inventory-data.lua as data.lua.
-- Use a fresh save name. Launch again to check a cold restore.
local J = jass.call
local save = [[Save\SHW3Grants.w3z]]
local function id(s) return (string.unpack(">I4", s)) end
local function bonus(u) return u.attack.weapons[1].bonus_damage end
local function value(g) return g.definition.levels[1].Iatt end

return function(ctx)
    local p = J("GetLocalPlayer")
    local dynamic = jass.signature("BlzItemRemoveAbility") ~= nil
    local a, b, c, old, first, phase
    local function hero(n)
        local u = assert(J("CreateUnit", p, id("Hpal"), n * 200, 0, 0))
        J("SetUnitUserData", u, 9100 + n)
        J("SetUnitInvulnerable", u, true)
        return u
    end
    local function equip(u, item)
        assert(J("UnitAddItem", u, item))
    end
    local function again(u, damage)
        local i = u.inventory[1]
        local g = i.grants[1]
        J("UnitRemoveItem", u, i)
        assert(bonus(u) == 0)
        equip(u, i)
        assert(g == i.grants[1] and g.ability.grant == g and bonus(u) == damage)
    end
    local function deletion()
        local i = J("CreateItem", id("rat6"), 0, 0)
        equip(c, i)
        local removed = i.grants[1]
        removed.definition.levels[1].Iatt = 17
        assert(J("BlzItemAddAbility", i, id("AIt9")))
        local g = i.grants[2]
        local live, level, seen = g.ability, g.definition.levels[1], {[g] = true}
        level.Iatt = 51
        assert(J("BlzItemRemoveAbility", i, id("AIt6")))
        assert(not removed:is_valid() and seen[i.grants[1]] and g.index == 1)
        assert(g.ability == live and live.grant == g and level.Iatt == 51)
        again(c, 51)
        -- A deletion plus immediate append of the same type must not
        -- resurrect the previous view, even without intermediate reads.
        assert(J("BlzItemAddAbility", i, id("AIt6")))
        local tail = i.grants[2]
        local stale = tail.definition.levels[1]
        stale.Iatt = 31
        assert(J("BlzItemRemoveAbility", i, id("AIt6")))
        assert(J("BlzItemAddAbility", i, id("AIt6")))
        assert(not tail:is_valid() and tail ~= i.grants[2] and value(i.grants[2]) == 6)
        again(c, 57)
    end
    local function publish(ids, nextPhase)
        phase = nil
        ctx.objects.edit(function(d)
            local list = {}
            for k, name in ipairs(ids) do list[k] = d.abilities[name] end
            d.items.Ieq1.abilities = list
        end, function(result)
            assert(result == "applied")
            phase = nextPhase
        end)
    end
    local function restore()
        local group = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", group, p, nil)
        while J("FirstOfGroup", group) do
            local u = J("FirstOfGroup", group)
            local tag = J("GetUnitUserData", u)
            if tag == 9101 then a = u elseif tag == 9102 then b = u elseif tag == 9103 then c = u end
            J("GroupRemoveUnit", group, u)
        end
        J("DestroyGroup", group)
        old = a.inventory[1]
        first = old.grants[1]
        assert(#old.grants == 3 and value(first) == 19 and bonus(a) == 31)
        assert(#b.inventory[1].grants == 1 and bonus(b) == 9)
        if dynamic then assert(value(c.inventory[1].grants[1]) == 51 and bonus(c) == 57) end
        phase = "restore"
    end
    ctx.session.every(0.5, function()
        if phase == "begin" then
            a, b, c = hero(1), hero(2), hero(3)
            old = J("CreateItem", id("Ieq1"), 0, 0)
            first = old.grants[1]
            first.definition.levels[1].Iatt = 19
            publish({"AIt9"}, "changed")
        elseif phase == "changed" then
            assert(first == old.grants[1] and #old.grants == 3)
            equip(a, old)
            equip(b, J("CreateItem", id("Ieq1"), 0, 0))
            assert(bonus(a) == 31 and bonus(b) == 9)
            if dynamic then deletion() end
            phase = "wait"
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("save"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        elseif phase == "wait" and J("SaveGameExists", save) then
            phase = nil
            first.definition:reset()
            J("LoadGame", save, false)
        elseif phase == "restore" then
            publish({"AIt6", "AIt6", "AIt6"}, "again")
        elseif phase == "again" then
            phase = nil
            again(a, 31)
            again(b, 9)
            assert(first == old.grants[1])
            if dynamic then again(c, 57) end
            game.log("grants complete")
        end
    end)
    return {
        schema = 1,
        on_create = function()
            if J("SaveGameExists", save) then return J("LoadGame", save, false) end
            game.on_loaded("restore")
            phase = "begin"
        end,
        actions = {save = function() J("SaveGame", save) end, restore = restore},
    }
end
