-- An old view must never resolve a new occupant of the same handle slot.
local J = jass.call
return function(ctx)
    local p, step, unit, view = ctx.game.player(0), 0
    ctx.session.every(0.1, function()
        step = step + 1
        if step == 8 then
            unit = J("CreateUnit", p, 0x68666f6f, -800, -800, 0)
            view = assert(unit.movement)
            J("KillUnit", unit)
            assert(unit:is_valid() and unit.life <= 0.405)
            J("RemoveUnit", unit)
        elseif step == 16 then
            assert(not unit:is_valid())
            game.log("reading removed unit movement")
            game.log(tostring(view.speed))
            error("stale movement accepted")
        end
    end)
    return {schema = 1}
end
