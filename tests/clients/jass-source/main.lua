return function(ctx)
    local g = jass.vm.globals
    local observed
    local function check()
        assert(g.FixtureInitial.value == 19088743)
        assert(g.FixtureStarts.value == 1)
        assert(g.udg_VMResult.value == 72)
    end
    ctx.session.every(0.5, function()
        if observed and g.FixtureEvents.value > observed then
            check()
            game.log("JASS timer pass")
            observed = nil
        end
    end)
    return {
        schema = 1,
        on_create = function()
            check()
            observed = g.FixtureEvents.value
            game.log("JASS init pass")
        end,
        on_restore = function()
            check()
            observed = g.FixtureEvents.value
            game.log("JASS restore pass")
        end,
    }
end
