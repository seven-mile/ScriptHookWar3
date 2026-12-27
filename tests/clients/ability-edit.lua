-- Single-player only. Give each client a fresh save basename.
local save = [[Save\TEST_SAVE.w3z]]
local J = jass.call
local function id(s) return (string.unpack(">I4", s)) end
local function code(n) return string.pack(">I4", n) end

return function(ctx)
    local player = J("GetLocalPlayer")
    local unit, spell, phase, ticks
    local function find(kind)
        local g = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", g, player, nil)
        local u = J("FirstOfGroup", g)
        while u and (u.type_id ~= kind or (kind == "hrif" and J("GetUnitUserData", u) ~= 6718)) do
            J("GroupRemoveUnit", g, u)
            u = J("FirstOfGroup", g)
        end
        J("DestroyGroup", g)
        return u
    end
    local function begin()
        unit = assert(J("CreateUnit", player, id("hfoo"), 0, 0, 0))
        J("SetUnitUserData", unit, 6718)
        assert(not unit:add_ability("Amov") and not unit:add_ability("AInv"))
        assert(not unit.attack.ability:remove() and not unit:ability("Aihn"):add_permanence())
        assert(not unit:add_ability("AIt6"))
        local ordinary = assert(unit:add_ability("AHbz"))
        assert(ordinary:remove() and not ordinary:is_attached())
        local pending = ctx.objects.edit(function(data)
            local water = data.abilities.AHwe:clone()
            water.levels[1].mana_cost = 0
            local copy = data.abilities.AHbz:clone()
            return {water.id, copy.id}
        end, function(status, ids)
            assert(status == "applied", status)
            local k = ids[1]
            state.spell = id(k)
            local temp = assert(unit:add_ability(ids[2]))
            assert(temp.class == "AHbz" and temp ~= ordinary and not ordinary:remove())
            local sibling = assert(unit:add_ability("AHbz"))
            assert(sibling:remove() and temp:is_attached() and unit:ability(ids[2]) == temp)
            spell = assert(unit:add_ability(k))
            assert(spell.class == "AHwe" and spell.type_id == k and spell.unit == unit)
            assert(rawequal(spell, unit:ability(k)) and not unit:add_ability(k))
            assert(spell.permanence_count == 0 and not spell:remove_permanence())
            assert(spell:add_permanence() and spell:add_permanence())
            assert(spell.permanence_count == 2 and spell:remove_permanence())
            assert(unit:change_type("hrif"))
            assert(not temp:is_attached() and not temp:remove())
            assert(rawequal(spell, unit:ability(k)) and spell.permanence_count == 1)
            assert(J("IssueImmediateOrder", unit, "waterelemental"))
            game.log("ability edit attached")
            phase, ticks = "cast", 0
        end)
        assert(not unit:add_ability(pending[1]))
    end
    ctx.session.every(0.5, function()
        if phase == "begin" then
            phase = nil
            begin()
        elseif phase == "cast" then
            ticks = ticks + 1
            assert(ticks < 16, "summon timeout")
            if not find("hwat") then return end
            game.log("ability edit summoned")
            phase = "save"
        elseif phase == "save" then
            phase = "wait"
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("write"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        elseif phase == "wait" and J("SaveGameExists", save) then
            assert(spell:remove() and not spell:is_attached())
            assert(unit:change_type("hfoo"))
            game.log("ability edit diverged")
            phase = nil
            J("LoadGame", save, false)
        elseif phase == "restored" then
            local k = code(state.spell)
            assert(spell == unit:ability(k) and spell.permanence_count == 1)
            assert(spell:remove_permanence() and unit:change_type("hfoo"))
            assert(not spell:is_attached())
            local next = assert(unit:add_ability(k))
            assert(next ~= spell and not spell:remove() and not spell:add_permanence())
            assert(unit:change_type("hrif", {abilities = "keep"}))
            assert(next:is_attached() and next:remove() and not unit:ability(k))
            phase = nil
            game.log("ability edit complete")
        end
    end)
    return {
        schema = 1, fields = {spell = 1},
        on_create = function()
            if J("SaveGameExists", save) then return J("LoadGame", save, false) end
            game.on_loaded("restore")
            phase = "begin"
        end,
        actions = {
            write = function() J("SaveGame", save) end,
            restore = function()
                unit = assert(find("hrif"))
                spell = assert(unit:ability(code(state.spell)))
                game.log("ability edit restored " .. spell.permanence_count)
                phase = "restored"
            end,
        },
    }
end
