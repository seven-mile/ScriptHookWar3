-- Negative test. Run alongside examples/selection in a disposable game.
local J = jass.call
local function claw()
    return assert(J("CreateItem", 0x72617436, 0, -600))
end

return function(ctx)
    local step, target, before, old = 0, nil, nil, {}
    ctx.session.every(0.1, function()
        step = step + 1
        if step == 1 then
            J("FogEnable", false)
            J("FogMaskEnable", false)
            target = claw()
            before = J("GetItemX", target)
            J("SetCameraPosition", before, J("GetItemY", target))
            J("ClearSelection")
        elseif step == 8 then
            game.log("item ready")
        elseif step == 9 then
            if selection.focus() ~= target then step = 8 return end
            game.log("chat ready")
        elseif step == 10 then
            if J("GetItemX", target) == before then step = 9 return end
            game.log("chat moved " .. J("GetItemX", target))
            J("RemoveItem", target)
        elseif step >= 14 and step <= 33 then
            assert(not selection.focus())
            if not jass.signature("GetHandleId") then
                game.log("deleted focus cleared")
                step = 34
                return
            end
            for i = 1, 4 do
                local item = claw()
                local id = J("GetHandleId", item)
                if old[id] then
                    assert(old[id] ~= item)
                    game.log("old read after reuse " .. id)
                    J("GetItemX", old[id])
                    error("stale handle accepted")
                end
                old[id] = item
                J("RemoveItem", item)
            end
            assert(step < 33, "no ID reuse observed")
        end
    end)
    return {schema = 1}
end
