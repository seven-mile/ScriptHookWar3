-- The second World must start from the map, without the first World's view.
local J = jass.call
local save = [[Save\shw3-six.w3z]]
return function(ctx)
    local restored, old, checked
    local function spawn()
        local u = assert(J("CreateUnit", J("Player", 0), 0x685a3731, 0, 0, 0))
        J("SetUnitInvulnerable", u, true)
        return u
    end
    ctx.session.every(2, function()
        if checked then return end
        checked = true
        local a = war3.weapon1(old).base_damage
        local b = war3.weapon1(spawn()).base_damage
        game.log(string.format("source attack %d %d", a, b))
        assert(a == 6 and b == (restored and 6 or 600))
        if restored then
            game.log("source complete")
        else
            assert(J("SaveGameExists", save))
            J("LoadGame", save, false)
        end
    end)
    return {
        schema = 1,
        on_frame = function() old = old or spawn() end,
        on_create = function()
            assert(not J("SaveGameExists", save))
            local t = J("CreateTrigger")
            assert(J("TriggerAddAction", t, jass.code("save")))
            J("TriggerExecute", t)
        end,
        on_restore = function() restored = true end,
        actions = {save = function() J("SaveGame", save) end},
    }
end
