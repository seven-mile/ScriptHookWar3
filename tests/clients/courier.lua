-- Run as main.lua in examples/courier on a fresh single-player map.
local J, command = jass.call, require("command")
local save = [[Save\SHW3Courier.w3z]]
local function id(s) return (string.unpack(">I4", s)) end

return function(ctx)
    local player = J("GetLocalPlayer")
    local tick, worker, published = 0
    local function equip()
        assert(command(worker, "-courier") == "Cargo: 0/2")
        local inv = worker.inventory
        local a = inv.ability
        assert(inv == worker.inventory and a == worker:ability("AzC1") and inv.capacity == 2)
        assert(command(worker, "-pouch") == "Cargo: 0/3")
        assert(command(worker, "-upgrade") == "Cargo: 0/4")
        assert(command(worker, "-upgrade") == "Cargo: 0/6" and a.level == 3)
        for i = 1, 6 do
            assert(J("UnitAddItem", worker, J("CreateItem", id("rat6"), 0, 0)))
        end
        local first, last = inv[1], inv[6]
        assert(not first.grants[1].ability and worker.attack.weapons[1].bonus_damage == 0)
        assert(a:set_level(1) == 1 and inv.count == 3 and inv[1] == first and not last.carrier)
        assert(a:remove() and not worker.inventory and not first.carrier)
        local replacement = assert(worker:add_ability("AzC1"))
        local nextBag = worker.inventory
        assert(nextBag.capacity == 2 and replacement:set_level(2) == 2)
        assert(nextBag == inv and nextBag.capacity == 4 and nextBag.ability ~= a)
        assert(not a:remove() and not a:set_level(1) and inv.capacity == 4)
        assert(command(worker, "-retire") == "Courier retired.")
        game.log("courier transport ok")
    end
    local function start()
        local foot = J("CreateUnit", player, id("hfoo"), 200, 0, 0)
        local original = foot.inventory.ability
        assert(not foot:add_ability("AInv") and not foot:add_ability("AzC1"))
        assert(foot.inventory.ability == original and original.type_id == "Aihn")
        assert(original:remove() and not foot.inventory)
        worker = J("CreateUnit", player, id("hpea"), 0, 0, 0)
        J("SetUnitUserData", worker, 7472)
        assert(not worker:add_ability("Zz99") and not worker.inventory)
        assert(not worker.attack.ability:remove() and not worker.attack.ability:set_level(1))
        local stock = assert(worker:add_ability("AInv"))
        assert(worker.inventory.capacity == 6 and stock:remove())
        equip()
        ctx.objects.edit(function(data)
            local a = data.abilities.AInv:clone()
            a.level_count = 2
            a.levels[1].capacity = 2
            a.levels[2].capacity = 4
            for _, key in ipairs({"can_use", "can_pick_up", "can_drop", "drop_on_death"}) do
                a.levels[2][key] = a.levels[1][key]
            end
            return a.id
        end, function(status, key)
            assert(status == "applied")
            local a = assert(worker:add_ability(key))
            assert(a:set_level(2) == 2)
            local inv = worker.inventory
            assert(inv.capacity == 4)
            a.definition.levels[2].capacity = 5
            for i = 1, 5 do
                assert(J("UnitAddItem", worker, J("CreateItem", id("rat6"), 0, 0)))
            end
            assert(inv.capacity == 5 and worker.attack.weapons[1].bonus_damage == 30)
            published = key
        end)
    end
    local function restore()
        local g = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", g, player, nil)
        while J("FirstOfGroup", g) do
            local u = J("FirstOfGroup", g)
            if J("GetUnitUserData", u) == 7472 then worker = u end
            J("GroupRemoveUnit", g, u)
        end
        J("DestroyGroup", g)
        local inv = worker.inventory
        assert(inv.capacity == 5 and inv.count == 5 and inv.ability.level == 2)
        assert(worker.attack.weapons[1].bonus_damage == 30)
        assert(inv.ability.definition.levels[2].can_use == false)
        tick = 10
        game.log("courier restored")
    end
    ctx.session.every(0.5, function()
        tick = tick + 1
        if tick == 1 then start()
        elseif tick == 2 then
            assert(published)
            ctx.objects.edit(function(data)
                local level = data.abilities[published].levels[2]
                level.capacity = 6
                level.can_use = false
            end, function(status)
                assert(status == "applied")
                local inv = worker.inventory
                assert(inv.capacity == 5 and not inv.ability.definition.levels[2].can_use)
                assert(worker.attack.weapons[1].bonus_damage == 30)
                game.log("courier published")
            end)
        elseif tick == 3 then
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("save"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        elseif tick == 4 then
            if not J("SaveGameExists", save) then tick = 3 return end
            assert(worker.inventory.ability:set_level(1) == 1 and worker.inventory.count == 2)
            assert(worker.attack.weapons[1].bonus_damage == 12)
            J("LoadGame", save, false)
        elseif tick == 11 then
            local inv = worker.inventory
            local a = inv.ability
            local grant, last = inv[1].grants[1].ability, inv[5]
            a.definition.levels[2].capacity = 2
            assert(inv.count == 2 and J("IsItemOwned", last) and not J("IsItemVisible", last))
            assert(worker.attack.weapons[1].bonus_damage == 30 and #worker:abilities("AIt6") == 5)
            a.definition:reset()
            assert(inv.capacity == 6 and inv[5] == last)
            assert(J("UnitAddItem", worker, J("CreateItem", id("rat6"), 0, 0)))
            assert(not inv[6].grants[1].ability and worker.attack.weapons[1].bonus_damage == 30)
            assert(grant and inv.ability:set_level(1) == 1 and inv[1].grants[1].ability == grant)
            assert(inv.ability:remove() and not worker.inventory)
            assert(worker.attack.weapons[1].bonus_damage == 0)
            game.log("courier complete")
        end
    end)
    return {
        schema = 1,
        on_create = function() game.on_loaded("restore") end,
        actions = {save = function() J("SaveGame", save) end, restore = restore},
    }
end
