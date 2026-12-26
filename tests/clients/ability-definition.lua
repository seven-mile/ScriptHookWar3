-- Offline. Substitute a fresh save name. Run again to cold-load.
local J = jass.call
local save = [[Save\TEST_SAVE.w3z]]
local function id(s) return (string.unpack(">I4", s)) end

return function(ctx)
    local player = J("GetLocalPlayer")
    local units, spells, phase, ticks = {}, {}
    local function code() return string.pack(">I4", state.key) end
    local function attach(i)
        local u = assert(J("CreateUnit", player, id("Hpal"), (i-2)*750, 0, 0))
        J("SetUnitUserData", u, 9310+i)
        units[i] = u
        return u
    end
    local function claws(u)
        return u:abilities("AIt6")
    end
    local function check()
        local a,b,c = spells[1], spells[2], spells[3]
        assert(a.mana_cost == 31 and b.mana_cost == 31 and c.mana_cost == 52)
        assert(a.cooldown == 12 and b.cooldown == 12 and c.cooldown == 12)
        assert(a.definition.levels[2].mana_cost == 82 and a.cooldown_remaining > 30)
        ctx.objects.read(function(data)
            assert(data.abilities[a].levels[1].mana_cost == 52)
            assert(data.abilities[a].id == a.type_id and a.type_id == code())
        end)
        local seen = {}
        for _,ability in ipairs(claws(units[1])) do seen[ability.definition.levels[1].Iatt] = true end
        assert(seen[28] and seen[39] and units[1].attack.weapons[1].bonus_damage == 12)
    end
    local function begin()
        local u = attach(1)
        assert(u.attack.ability.definition == nil)
        J("UnitAddItemById", u, id("rat6"))
        local first = claws(u)[1]
        local item = assert(J("UnitItemInSlot", u, 0))
        assert(u.type_id == "Hpal" and item.type_id == "rat6" and first.type_id == "AIt6")
        ctx.objects.read(function(data)
            assert(data.units[u] == data.units.Hpal)
            assert(data.items[item] == data.items.rat6)
            assert(data.abilities[first] == data.abilities.AIt6)
        end)
        first.definition.levels[1].Iatt = 39
        J("UnitAddItemById", u, id("rat6"))
        for _,a in ipairs(claws(u)) do
            if a ~= first then a.definition.levels[1].Iatt = 28 end
        end
        game.log("definition equipment")
        ctx.objects.edit(function(d)
            local row = d.abilities.AHwe:clone()
            row.levels[1].mana_cost = 31
            row.levels[1].cooldown = 11
            return row.id
        end, function(status, k)
            assert(status == "applied")
            state.key = id(k)
            for i=1,3 do spells[i] = assert((units[i] or attach(i)):add_ability(k)) end
            local a,b = spells[1], spells[2]
            assert(a.type_id == k and a.class == "AHwe")
            local def = assert(a.definition)
            def:edit(function(d)
                local level = d.levels[1]
                level.mana_cost = 30
                level.mana_cost = level.mana_cost + 1
                level.cooldown = 17
                assert(level.amcs == 31 and a.cooldown == 11)
            end)
            assert(a.cooldown == 17 and b.cooldown == 11)
            def.levels[1].cooldown = nil
            b.definition.levels[1].mana_cost = 31 -- explicitly pin the current value
            assert(a.cooldown == 11 and J("IssueImmediateOrder", u, "waterelemental"))
            phase, ticks = "cast", 0
        end)
    end
    local function restore()
        local g = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", g, player, nil)
        while J("FirstOfGroup", g) do
            local u = J("FirstOfGroup", g)
            local i = J("GetUnitUserData", u) - 9310
            if i >= 1 and i <= 3 then
                units[i], spells[i] = u, assert(u:ability(code()))
            end
            J("GroupRemoveUnit", g, u)
        end
        J("DestroyGroup", g)
        check()
        game.log("definition early")
        phase = "restored"
    end

    ctx.session.every(0.4, function()
        if phase == "begin" then
            phase = nil
            begin()
        elseif phase == "cast" then
            ticks = ticks + 1
            if ticks < 5 then return end
            phase = nil
            local a,b = spells[1], spells[2]
            assert(a.cooldown_remaining > 8 and b.cooldown_remaining == 0)
            assert(math.abs(J("GetUnitState", units[1], J("ConvertUnitState", 2)) - 224) < 5)
            assert(a:start_cooldown(42))
            ctx.objects.edit(function(d)
                local row = d.abilities[a]
                assert(row == d.abilities[b] and row == d.abilities[code()])
                row.levels[1].mana_cost = 52
                row.levels[1].cooldown = 12
                row.levels[2].mana_cost = 82
            end, function(status)
                assert(status == "applied")
                check()
                assert(a:set_level(2) == 2 and a.mana_cost == 82 and b.mana_cost == 31)
                assert(a:set_level(1) == 1)
                a.definition.levels[1].mana_cost = 49
                assert(b.mana_cost == 31)
                a.definition.levels[1].mana_cost = 31
                phase = "save"
            end)
        elseif phase == "save" then
            phase = "wait"
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("write"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        elseif phase == "wait" and J("SaveGameExists", save) then
            phase = nil
            spells[1].definition:reset()
            assert(spells[1].mana_cost == 52 and spells[2].mana_cost == 31)
            J("LoadGame", save, false)
        elseif phase == "restored" then
            phase = nil
            local a,b = spells[1], spells[2]
            a.definition:reset()
            assert(a.mana_cost == 52 and b.mana_cost == 31)
            J("RemoveItem", J("UnitItemInSlot", units[1], 0))
            assert(claws(units[1])[1].definition.levels[1].Iatt == 28)
            assert(b:remove())
            local fresh = assert(units[2]:add_ability(code()))
            assert(fresh ~= b and fresh.mana_cost == 52)
            game.log("definition complete")
        end
    end)
    return {schema=1, fields={key=1}, on_create=function()
        if J("SaveGameExists", save) then return J("LoadGame", save, false) end
        game.on_loaded("restore")
        phase="begin"
    end, actions={write=function() J("SaveGame", save) end, restore=restore}}
end
