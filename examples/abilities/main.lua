local J, inspector = jass.call, require("inspector")

return function(ctx)
    local p = J("GetLocalPlayer")
    local function show(u)
        J("DisplayTimedTextToPlayer", p, 0, 0, 6, inspector.describe(u))
    end

    local function selected()
        local obj = selection.focus()
        if obj and obj.kind == "unit" then return obj end
    end

    local last
    ctx.session.every(0.25, function()
        local u = selected()
        if u and u ~= last then show(u) end
        last = u
    end)

    local function change(active)
        local u = selected()
        if u and inspector.disarm(u, active) then show(u) end
    end

    local function command(text, action)
        local t = J("CreateTrigger")
        J("TriggerRegisterPlayerChatEvent", t, p, text, true)
        J("TriggerAddAction", t, jass.code(action))
    end

    return {
        schema = 1,
        on_create = function()
            command("-disarm", "disarm")
            command("-rearm", "rearm")
        end,
        actions = {
            disarm = function() change(true) end,
            rearm = function() change(false) end,
        },
    }
end
