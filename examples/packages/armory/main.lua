return function(ctx)
    return {
        schema = 1,
        on_create = function() game.log("ready " .. mods.frontier) end,
        on_restore = function() game.log("restored " .. mods.frontier) end,
    }
end
