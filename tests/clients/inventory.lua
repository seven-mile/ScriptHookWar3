-- Install with inventory-data.lua as data.lua on a disposable single-player map.
local J, inspect = jass.call, require("inspect")
local save = [[Save\SHW3Inventory.w3z]]
local function id(s) return (string.unpack(">I4", s)) end

local function verify(unit, item, slot)
    local inv = assert(unit.inventory)
    assert(inv == unit.inventory and inv.unit == unit and inv.ability.unit == unit)
    assert(inv.capacity == J("UnitInventorySize", unit) and not inv[0] and not inv[inv.capacity + 1])
    assert(inv[slot] == item and item.carrier == unit and item.slot == slot)
    local count = 0
    for k, it in inv:items() do
        count = count + 1
        assert(inv[k] == it and J("UnitItemInSlot", unit, k - 1) == it)
        assert(it.charges == J("GetItemCharges", it))
    end
    assert(count == inv.count)
end

return function(ctx)
    local p = J("GetLocalPlayer")
    local function hero(x)
        return J("CreateUnit", p, id("Hpal"), x, 0, 0)
    end
    local target, step = nil, 0
    local function run()
        local u, v = hero(0), hero(300)
        local a = J("CreateItem", id("Ieq1"), 0, 0)
        local b = J("CreateItem", id("rat6"), 0, 0)
        local empty = J("CreateItem", id("ches"), 0, 0)
        assert(not a.carrier and not a.slot and #empty.grants == 0)
        game.log(inspect(a))
        local g = a.grants
        game.log("ground grants " .. #g)
        assert(#g == 3 and g[1] ~= g[2] and not g[1].ability)
        local keys = {}
        for i, grant in ipairs(g) do
            assert(grant.index == i and grant.type_id == "AIt6" and grant.item == a)
            keys[grant] = i
        end
        assert(J("UnitAddItem", u, b) and J("UnitAddItem", u, a))
        verify(u, a, 2)
        assert(not u.hero.ability.item and not u.hero.ability.grant)
        for i, grant in ipairs(a.grants) do
            local spell = assert(grant.ability)
            assert(grant:is_valid() and keys[spell.grant] == i and spell.item == a and spell.unit == u)
        end
        assert(b.grants[1].ability.item == b)
        J("UnitRemoveItem", u, b)
        verify(u, a, 2)
        assert(not u.inventory[1] and u.inventory.count == 1)
        local old = g[1].ability
        J("UnitRemoveItem", u, a)
        assert(not g[1].ability and not a.carrier and not a.slot)
        assert(J("UnitAddItem", v, a))
        verify(v, a, 1)
        assert(g[1].ability ~= old and g[1].ability.unit == v)
        assert(not old:is_valid() or not old.grant)
        assert(J("UnitRemoveAbility", v, id("AIt6")))
        assert(#a.grants == 3 and g[1].ability and g[2].ability and not g[3].ability)
        if jass.signature("BlzItemAddAbility") then
            assert(J("BlzItemAddAbility", a, id("AIt9")))
            local fourth = assert(a.grants[4])
            assert(not g[3].ability and fourth.ability.grant == fourth and fourth.type_id == "AIt9")
        end
        J("UnitRemoveItem", v, a)
        assert(J("UnitAddItem", u, a))
        assert(g[3].ability.grant == g[3])
        J("RemoveItem", a)
        assert(not g[1]:is_valid())
        assert(not u.inventory[1])
        assert(not J("CreateUnit", p, id("hpea"), 0, 0, 0).inventory)
        target = u
        J("SetUnitUserData", u, 7181)
        assert(J("UnitAddItem", u, J("CreateItem", id("Ieq1"), 0, 0)))
        J("ClearSelection")
        J("SelectUnit", u, true)
    end
    local function restore()
        local group = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", group, p, nil)
        while J("FirstOfGroup", group) do
            local u = J("FirstOfGroup", group)
            if J("GetUnitUserData", u) == 7181 then target = u end
            J("GroupRemoveUnit", group, u)
        end
        J("DestroyGroup", group)
        local item = assert(target.inventory[1])
        verify(target, item, 1)
        assert(#item.grants == 3)
        for _, grant in ipairs(item.grants) do
            assert(grant.ability.grant == grant and grant.ability.item == item)
        end
        step = 10
    end
    ctx.session.every(0.5, function()
        step = step + 1
        if step == 1 then
            run()
        elseif step == 2 then
            local focus = selection.focus()
            assert(focus == target)
            game.log(inspect(focus))
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("save"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        elseif step == 3 then
            if not J("SaveGameExists", save) then step = 2; return end
            J("RemoveItem", target.inventory[1])
            J("LoadGame", save, false)
        elseif step == 11 then
            game.log(inspect(target))
            game.log("inv complete")
        end
    end)
    return {
        schema = 1,
        on_create = function() game.on_loaded("restore") end,
        actions = {restore = restore, save = function() J("SaveGame", save) end},
    }
end
