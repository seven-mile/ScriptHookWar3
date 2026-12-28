-- Test only. The first map has attack 71, the second has 72.
local J = jass.call
local save = [[Save\shw3-six.w3z]]

return function(ctx)
    local restored, stage, chapter = false, 0, nil
    local function read(id)
        local unit = assert(J("CreateUnit", J("Player", 0), string.unpack(">I4", id), 0, 0, 0))
        local hp = J("GetUnitState", unit, J("ConvertUnitState", 1))
        local base = unit.attack.weapons[1].base_damage
        J("RemoveUnit", unit)
        return hp, base
    end
    ctx.session.every(1, function()
        if stage >= 3 then return end
        stage = stage + 1
        local hp, attack = read("hfoo")
        local mirror, damage = read("hpea")
        local child, edited = read("hC01")
        game.log(string.format("chapter %s %d %d %d %d %d %d %d",
            restored and "restore" or "new", stage, hp, attack, mirror, damage, child, edited))
        assert(hp == 611 and mirror == 611 and damage == 65 and child == 844 and edited == 66)
        chapter = chapter or attack
        assert((chapter == 71 or chapter == 72) and attack == (stage == 2 and 99 or chapter))
        if stage < 3 then
            state.request = stage == 1 and 1 or -1
        elseif restored then
            game.log("chapter complete")
        elseif chapter == 71 then
            J("ChangeLevel", "Demo04.w3m", false)
        else
            assert(J("SaveGameExists", save))
            J("LoadGame", save, false)
        end
    end)
    return {
        schema = 1, fields = {request = 1},
        on_frame = function() end,
        on_create = function()
            local _, attack = read("hfoo")
            if attack == 72 then
                assert(not J("SaveGameExists", save))
                local t = J("CreateTrigger")
                assert(J("TriggerAddAction", t, jass.code("save")))
                J("TriggerExecute", t)
            end
        end,
        on_restore = function() restored = true end,
        actions = {save = function() J("SaveGame", save) end},
    }
end
