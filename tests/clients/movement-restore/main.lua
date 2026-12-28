-- Disposable single-player game only. Leave existing saves untouched.
local J = jass.call
local path = [[Save\shw3-ia.w3z]]
return function(ctx)
    local player, step = ctx.game.player(0), 0
    local view
    local function restore()
        local group = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", group, player, nil)
        while true do
            local u = J("FirstOfGroup", group)
            if not u then break end
            if u.movement and u.movement.base_speed == 313 then
                view = u.movement
                break
            end
            J("GroupRemoveUnit", group, u)
        end
        J("DestroyGroup", group)
        assert(view and view.unit:is_valid())
        local a = view.ability
        assert(rawequal(view.unit:ability("Amov"), a) and a.unit == view.unit)
        assert(a.disable_count == 2 and a.hide_count == 1)
        for _, ability in ipairs(view.unit:abilities()) do
            assert(ability.unit == view.unit and ability:is_attached())
        end
    end
    ctx.session.every(0.25, function()
        if step == 0 then return end
        step = step + 1
        if step == 18 then
            assert(not J("SaveGameExists", path))
            local unit = J("CreateUnit", player, 0x68666f6f, -900, -900, 0)
            view = assert(unit.movement)
            J("SetUnitInvulnerable", unit, true)
            J("SetUnitMoveSpeed", unit, 313)
            assert(view.ability:disable() and view.ability:disable(true))
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("save"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        elseif step >= 19 and J("SaveGameExists", path) then
            step = 0
            J("SetUnitMoveSpeed", view.unit, 251)
            assert(view.base_speed == 251)
            assert(view.ability:enable(true) and view.ability:enable())
            assert(not view.ability.disabled and not view.ability.hidden)
            J("LoadGame", path, false)
        end
    end)
    return {
        schema = 1,
        on_create = function() game.on_loaded("loaded") step = 1 end,
        on_restore = restore,
        on_end = function()
            assert(not player:is_valid() and player:is_a("agent"))
            game.log("movement session ended")
        end,
        actions = {
            save = function() J("SaveGame", path) end,
            loaded = function()
                assert(rawequal(view, view.unit.movement) and view.base_speed == 313)
                local a = view.ability
                assert(a:enable(true) and a.disable_count == 1 and not a.hidden)
                assert(a:enable() and not a.disabled and not a:enable())
                game.log("movement restored")
            end,
        },
    }
end
