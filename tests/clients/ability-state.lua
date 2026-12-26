-- Isolated offline map. Replace TEST_SAVE with a fresh per-client basename.
local save = [[Save\TEST_SAVE.w3z]]
local J = jass.call
local function id(s) return (string.unpack(">I4", s)) end

return function(ctx)
    local player = J("GetLocalPlayer")
    local host, peer, spell, other, phase, ticks
    local function attach(x, marker, k)
        local u = assert(J("CreateUnit", player, id("Hpal"), x, 0, 0))
        J("SetUnitUserData", u, marker)
        assert(u.attack.ability.cooldown_remaining == nil)
        return u, assert(u:add_ability(k))
    end
    local function check(a, level, mana, duration)
        assert(a.level == level and a.mana_cost == mana and a.cooldown == duration)
        assert(J("GetUnitAbilityLevel", a.unit, id(a.id)) == level)
    end
    local function begin()
        ctx.objects.edit(function(data)
            local water = data.abilities.AHwe:clone()
            local levels = water.levels
            levels[1].mana_cost, levels[1].cooldown = 37, 13.25
            levels[2].mana_cost, levels[2].cooldown = 73, 21.75
            return water.id
        end, function(status, k)
            assert(status == "applied")
            state.key = id(k)
            host, spell = attach(0, 861, k)
            peer, other = attach(550, 862, k)
            assert(spell:add_permanence())
            check(spell, 1, 37, 13.25)
            assert(spell.cooldown_remaining == 0)
            local private = spell.can_override_costs
            assert(spell:set_mana_cost(11) == private)
            assert(spell:set_cooldown(17.5) == private)
            check(spell, 1, private and 11 or 37, private and 17.5 or 13.25)
            check(other, 1, 37, 13.25)
            game.log("spell private " .. tostring(private))
            assert(J("IssueImmediateOrder", host, "waterelemental"))
            ticks, phase = 0, "casting"
        end)
    end
    local function afterCast()
        local remaining = spell.cooldown_remaining
        assert(remaining > spell.cooldown - 3 and remaining <= spell.cooldown)
        assert(other.cooldown_remaining == 0)
        local mana = J("GetUnitState", host, J("ConvertUnitState", 2))
        assert(math.abs(255 - mana - spell.mana_cost) < 5)
        assert(spell:set_level(2) == 2)
        check(spell, 2, 73, 21.75)
        assert(math.abs(spell.cooldown_remaining - remaining) < 0.05)
        assert(spell:set_level(1) == 1)
        assert(spell:end_cooldown() and spell.cooldown_remaining == 0)
        assert(spell:start_cooldown(45) and spell:start_cooldown(32))
        assert(host:change_type("Hamg", {abilities = "keep"}))
        assert(host:ability(spell.id) == spell and math.abs(spell.cooldown_remaining - 32) < 0.05)
        game.log("spell cast and change")
        phase = nil
        ctx.objects.edit(function(data)
            local levels = data.abilities[spell.id].levels
            levels[1].mana_cost, levels[1].cooldown = 51, 26.5
            levels[2].mana_cost = 82
        end, function(status)
            assert(status == "applied")
            check(other, 1, 51, 26.5)
            local private = spell.can_override_costs
            check(spell, 1, private and 11 or 51, private and 17.5 or 26.5)
            assert(spell.cooldown_remaining > 30)
            assert(spell:set_level(2) == 2)
            assert(spell.mana_cost == (private and 73 or 82))
            game.log("spell second " .. spell.mana_cost)
            assert(spell:set_level(1) == 1)
            phase = "save"
        end)
    end
    local function restore()
        local g = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", g, player, nil)
        while J("FirstOfGroup", g) do
            local u = J("FirstOfGroup", g)
            local marker = J("GetUnitUserData", u)
            if marker == 861 then host = u elseif marker == 862 then peer = u end
            J("GroupRemoveUnit", g, u)
        end
        J("DestroyGroup", g)
        local k = string.pack(">I4", state.key)
        spell, other = host:ability(k), peer:ability(k)
        local private = spell.can_override_costs
        check(spell, 1, private and 11 or 51, private and 17.5 or 26.5)
        check(other, 1, 51, 26.5)
        assert(spell.cooldown_remaining > 28 and other.cooldown_remaining == 0)
        game.log("spell restored")
        phase = "restored"
    end
    ctx.session.every(0.4, function()
        if phase == "begin" then
            phase = nil
            begin()
        elseif phase == "casting" then
            ticks = ticks + 1
            if ticks == 5 then afterCast() end
        elseif phase == "save" then
            phase = "wait"
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("write"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        elseif phase == "wait" and J("SaveGameExists", save) then
            assert(spell:end_cooldown() and spell:set_level(2) == 2)
            game.log("spell diverged")
            phase = nil
            J("LoadGame", save, false)
        elseif phase == "restored" then
            local remaining = spell.cooldown_remaining
            if spell.can_override_costs then
                assert(spell:set_cooldown(9))
                assert(math.abs(spell.cooldown_remaining - remaining) < 0.05)
            end
            assert(spell:set_level(10) == 3)
            assert(spell:start_cooldown(0.15))
            phase = "expiry"
        elseif phase == "expiry" then
            assert(spell.cooldown_remaining == 0)
            assert(spell:remove() and not spell:start_cooldown(1) and not spell:set_level(1))
            phase = nil
            game.log("spell complete")
        end
    end)
    return {
        schema = 1, fields = {key = 1},
        on_create = function()
            if J("SaveGameExists", save) then return J("LoadGame", save, false) end
            game.on_loaded("restore")
            phase = "begin"
        end,
        actions = {write = function() J("SaveGame", save) end, restore = restore},
    }
end
