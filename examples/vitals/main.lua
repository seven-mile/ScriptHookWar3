-- Offline only. Inspect on selection change or type -vitals for a fresh sample.
local J = jass.call

local function line(name, v)
    return string.format("%s  %.1f / %.1f   %+.2f/s", name, v.current, v.max, v.regeneration)
end

return function(ctx)
    local player, last = J("GetLocalPlayer")
    local function inspect()
        local u = selection.focus()
        local text = "Select a unit"
        if u and u.kind == "unit" then
            text = u.type_id .. (u.dead and " (dead)" or "") .. "|n" .. line("HP", u.life) .. "|n" .. line("MP", u.mana)
        end
        J("DisplayTimedTextToPlayer", player, 0, 0, 5, text)
    end
    ctx.session.every(0.2, function()
        local u = selection.focus()
        if u and u.kind == "unit" and u ~= last then inspect() end
        last = u
    end)
    return {
        schema = 1,
        on_create = function()
            local t = J("CreateTrigger")
            J("TriggerRegisterPlayerChatEvent", t, player, "-vitals", true)
            J("TriggerAddAction", t, jass.code("inspect"))
        end,
        actions = {inspect = inspect},
    }
end
