-- Isolated offline map. Replace TEST_SAVE with a fresh per-client basename.
local save = [[Save\TEST_SAVE.w3z]]
local J = jass.call
local function id(s) return (string.unpack(">I4", s)) end
local function code(n) return string.pack(">I4", n) end

return function(ctx)
    local player = J("GetLocalPlayer")
    local host, item, phase
    local function spawn(kind, x)
        return assert(J("CreateUnit", player, id(kind), x, 0, 0))
    end
    local function resource(u, k)
        return math.floor(J("GetUnitState", u, J("ConvertUnitState", k)) + 0.5)
    end
    local function policies(a, b)
        local modes = {"absolute", "ratio", "deficit", "keep"}
        local hp, mp = {250, 400, 550, 250}, {80, 120, 180, 80}
        for i, life in ipairs(modes) do
            for j, mana in ipairs(modes) do
                local u = spawn(a, 800)
                J("SetWidgetLife", u, 250)
                J("SetUnitState", u, J("ConvertUnitState", 2), 80)
                assert(J("UnitAddAbility", u, id("AHbz")))
                local spell = assert(u:ability("AHbz"))
                local keep = i == 4
                assert(u:change_type(b, {
                    life = life, mana = mana, abilities = keep and "keep" or "update"
                }))
                assert(resource(u, 0) == hp[i] and resource(u, 1) == (keep and 500 or 800))
                assert(resource(u, 2) == mp[j] and resource(u, 3) == (j == 4 and 200 or 300))
                assert(spell:is_attached() == keep)
                assert(u:ability("AHbz") == (keep and spell or nil))
                J("RemoveUnit", u)
            end
        end
        game.log("policies passed")
    end
    local function change(target)
        local atk, move, bag = host.attack.ability, host.movement.ability, host:ability("AInv")
        assert(host:change_type(code(target)))
        assert(host.type_id == code(target) and J("GetUnitUserData", host) == 6717)
        assert(atk == host.attack.ability and move == host.movement.ability and bag == host:ability("AInv"))
        assert(J("UnitHasItem", host, item))
        state.rounds = state.rounds + 1
    end
    local function verify()
        assert(host.type_id == code(state.fused))
        local ref = spawn(host.type_id, 950)
        local w, control = host.attack.weapons[1], ref.attack.weapons[1]
        assert(resource(host, 1) == resource(ref, 1))
        assert(w.base_damage == control.base_damage and w.dice == control.dice)
        assert(w.bonus_damage == 6 and J("UnitHasItem", host, item))
        assert(host:ability("Adef") and host.movement.base_speed == 315)
        J("RemoveUnit", ref)
    end
    local function begin()
        J("SetPlayerTechResearched", player, id("Rhme"), 2)
        host = spawn("hfoo", 0)
        local donor = spawn("hrif", 150)
        J("SetUnitUserData", host, 6717)
        J("SetUnitInvulnerable", host, true)
        local ok, why = host:change_type("Hpal")
        assert(not ok and why == "unsupported")
        ctx.objects.edit(function(data)
            local a = data.units.hfoo:clone()
            a.life.max, a.umpm, a.umpi = 500, 200, 100
            local b = a:clone()
            b.life.max, b.umpm, b.umpi = 800, 300, 150
            b.abilities = {data.abilities.AInv}
            local l, r = data.units.hfoo, data.units.hrif
            local f = l:clone()
            f.life.max, f.ua1b, f.umvs = l.life.max + r.life.max, l.ua1b + r.ua1b, 315
            f.abilities = {data.abilities.AInv, data.abilities.Adef}
            local alt = f:clone()
            alt.life.max, alt.ua1b, alt.umvs = f.life.max + 266, f.ua1b + 25, 245
            return {a.id, b.id, f.id, alt.id}
        end, function(status, t)
            assert(status == "applied")
            policies(t[1], t[2])
            state.fused, state.alt, state.rounds = id(t[3]), id(t[4]), 0
            assert(host:change_type(t[3]))
            J("RemoveUnit", donor)
            item = assert(J("UnitAddItemById", host, id("rat6")))
            phase = "cycle"
        end)
    end
    local function restore()
        -- Only this fixture owns the map's user data. Reacquire handles in the new VM.
        local g = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", g, player, nil)
        host = J("FirstOfGroup", g)
        while host and J("GetUnitUserData", host) ~= 6717 do
            J("GroupRemoveUnit", g, host)
            host = J("FirstOfGroup", g)
        end
        J("DestroyGroup", g)
        assert(state.rounds == 12 and host.type_id == code(state.fused))
        phase = "restored"
    end
    ctx.session.every(0.25, function()
        if phase == "begin" then
            phase = nil
            begin()
        elseif phase == "cycle" then
            change(state.rounds % 2 == 0 and state.alt or state.fused)
            if state.rounds == 12 then phase = "save" end
            if state.rounds == 18 then phase = "finish" end
        elseif phase == "save" then
            verify()
            phase = "wait"
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("write"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        elseif phase == "wait" and J("SaveGameExists", save) then
            change(state.alt)
            game.log("diverged 13")
            phase = nil
            J("LoadGame", save, false)
        elseif phase == "restored" then
            item = assert(J("UnitItemInSlot", host, 0))
            verify()
            game.log("restored 12")
            phase = "cycle"
        elseif phase == "finish" then
            verify()
            J("RemoveItem", item)
            assert(host.attack.weapons[1].bonus_damage == 0)
            phase = nil
            game.log("change_type complete")
        end
    end)
    return {
        schema = 1, fields = {fused = 1, alt = 2, rounds = 3},
        on_create = function()
            if J("SaveGameExists", save) then return J("LoadGame", save, false) end
            game.on_loaded("restore")
            phase = "begin"
        end,
        actions = {write = function() J("SaveGame", save) end, restore = restore},
    }
end
