return function(ctx)
    local player = ctx.game.player(0)
    ctx.session.every(5, function()
        game.log("counter player " .. player:id() .. " wave " .. state.wave)
    end)
    return {
        schema = 1,
        fields = { wave = 1 },
        on_create = function()
            state.wave = 0
            game.every(60, "advance")
        end,
        on_restore = function()
            game.log("restored wave " .. state.wave)
        end,
        actions = {
            advance = function()
                state.wave = state.wave + 1
            end,
        },
    }
end
