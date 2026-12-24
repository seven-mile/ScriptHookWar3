-- Use in place of object-save/main.lua with capacity.targets.
local J = jass.call
local recipe = require("recipe")
local path = [[Save\shw3-forge.w3z]]

return function(ctx)
    local phase = "idle"
    ctx.session.every(0.5, function()
        if phase == "create" then
            phase = "idle"
            ctx.objects.edit(function(data)
                return recipe(data)
            end, function(status, id)
                assert(status == "applied" and id == "z000")
                phase = "save"
            end)
        elseif phase == "save" then
            phase = "load"
            local t = J("CreateTrigger")
            assert(J("TriggerAddAction",t,jass.code("save")))
            J("TriggerExecute",t)
            J("DestroyTrigger",t)
        elseif phase == "load" then
            assert(J("SaveGameExists",path))
            phase = "idle"
            game.log("forge load")
            J("LoadGame",path,false)
        elseif phase == "again" then
            phase = "idle"
            ctx.objects.edit(function(data)
                data.units.z000.life.max = 3456
            end, function(status)
                assert(status == "applied")
                phase = "save"
            end)
        end
    end)
    return {
        schema = 1, fields = {round=1},
        on_create = function()
            assert(not J("SaveGameExists",path))
            game.on_loaded("loaded")
            phase = "create"
        end,
        actions = {
            save = function()
                state.round = state.round + 1
                game.log("forge save")
                J("SaveGame",path)
                game.log("forge requested")
            end,
            loaded = function()
                game.log("forge loaded")
                local hp = ctx.objects.read(function(data) return data.units.z000.life.max end)
                assert(hp and state.round <= 2)
                if state.round == 1 then
                    phase = "again"
                else
                    assert(hp == 3456)
                    game.log("forge complete")
                end
            end,
        },
    }
end
