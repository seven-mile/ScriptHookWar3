-- Offline only. Select a unit or ground item. Type -move 0 -600 to move it.
local J = jass.call
local api = {
    unit = {name = "GetUnitName", x = "GetUnitX", y = "GetUnitY", move = "SetUnitPosition"},
    item = {name = "GetItemName", x = "GetItemX", y = "GetItemY", move = "SetItemPosition"},
}

return function(ctx)
    local player = J("GetLocalPlayer")
    local previous
    local function say(text)
        J("DisplayTimedTextToPlayer", player, 0, 0, 4, text)
    end
    local function inspect(obj)
        local ops = api[obj.kind]
        local text = string.format("%s  %s  (%.0f, %.0f)  HP %.0f",
            obj.kind, J(ops.name, obj), J(ops.x, obj), J(ops.y, obj), obj.current_life)
        local movement = obj.kind == "unit" and obj.movement
        if movement then
            text = text .. string.format("  Speed %.0f (base %.0f)", movement.speed, movement.base_speed)
        end
        say(text)
    end
    ctx.session.every(0.1, function()
        local obj = selection.focus()
        if obj and obj ~= previous then inspect(obj) end
        previous = obj
    end)

    local function move()
        local msg = J("GetEventPlayerChatString")
        local x, y = msg:match("^%-move%s+(%-?%d+)%s+(%-?%d+)%s*$")
        if not x then return say("Usage: -move X Y") end
        x, y = tonumber(x), tonumber(y)
        local world = J("GetWorldBounds")
        local outside = x < J("GetRectMinX", world) or x > J("GetRectMaxX", world)
            or y < J("GetRectMinY", world) or y > J("GetRectMaxY", world)
        J("RemoveRect", world)
        if outside then return say("Outside the map") end
        local obj = selection.focus()
        if not obj then return say("Select a unit or a ground item") end
        J(api[obj.kind].move, obj, x, y)
        inspect(obj)
    end

    return {
        schema = 1,
        on_create = function()
            local t = J("CreateTrigger")
            J("TriggerRegisterPlayerChatEvent", t, player, "-move", false)
            J("TriggerAddAction", t, jass.code("move"))
        end,
        actions = {move = move},
    }
end
