-- The driver creates the targets in a different Lua VM. The first
-- reference in this VM must come from the broad widget native.
local J = jass.call
return function(ctx)
    local done, step = {}, 0
    local trigger
    ctx.session.every(0.1, function()
        step = step + 1
        if step == 1 then
            trigger = J("CreateTrigger")
            J("TriggerRegisterPlayerUnitEvent", trigger, J("GetLocalPlayer"),
                J("ConvertPlayerUnitEvent", 40), nil)
            J("TriggerAddAction", trigger, jass.code(function()
                local w = J("GetOrderTarget")
                if not w then return end
                assert(w:is_a("widget") and w:is_a("agent") and w:is_valid())
                assert(w.current_life == J("GetWidgetLife", w))
                local move = w.kind == "unit" and assert(w.movement)
                local keys = {[w] = true}
                local u = J("GetOrderTargetUnit")
                local item = J("GetOrderTargetItem")
                local dest = J("GetOrderTargetDestructable")
                local typed = u or item or dest
                local kind = u and "unit" or item and "item" or "destructable"
                game.log("broad " .. w.kind .. " typed " .. kind)
                assert(w.kind == kind and keys[typed] and rawequal(w, typed))
                if move then assert(rawequal(move, u.movement) and rawequal(move.unit, u)) end
                done[kind] = true
            end))
        elseif step == 30 then
            assert(done.unit and done.item and done.destructable)
            J("DestroyTrigger", trigger)
            game.log("observer complete")
        end
    end)
    return {schema = 1}
end
