-- Negative test. Run after the observer checks in a separate Mod VM.
local J = jass.call
return function(ctx)
    local step, old, first = 0, {}
    local hasId = jass.signature("GetHandleId")
    ctx.session.every(0.1, function()
        step = step + 1
        if step == 34 then
            for i = 1, 12 do
                local g = J("CreateGroup")
                first = first or g
                if hasId then old[J("GetHandleId", g)] = g end
                J("DestroyGroup", g)
            end
        elseif step == 36 then
            for i = 1, 48 do
                local timer = assert(J("CreateTimer"))
                local id = hasId and J("GetHandleId", timer)
                local g = hasId and old[id] or (not hasId and first)
                if g then
                    game.log(id and ("group to timer " .. id) or "deleted group")
                    assert(g ~= timer and g.kind == "group" and timer.kind == "timer")
                    assert(not g:is_valid() and timer:is_valid())
                    J("FirstOfGroup", g)
                    error("stale group accepted")
                end
            end
            error("group ID not reused")
        end
    end)
    return {schema = 1}
end
