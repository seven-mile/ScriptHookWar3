-- Offline only. Type -aid to treat your selected unit.
local J = jass.call
local treat = require("aid")

return function()
    local player = J("GetLocalPlayer")
    local function aid()
        local u = selection.focus()
        if not u or u.kind ~= "unit" or J("GetOwningPlayer", u) ~= player
            or u.dead then
            return J("DisplayTimedTextToPlayer", player, 0, 0, 4, "Select a living unit you own")
        end
        treat(u)
        J("DisplayTimedTextToPlayer", player, 0, 0, 4, "First aid: +100 HP, then +30 HP/s for 10s")
    end
    return {
        schema = 1,
        on_create = function()
            local t = J("CreateTrigger")
            J("TriggerRegisterPlayerChatEvent", t, player, "-aid", true)
            J("TriggerAddAction", t, jass.code("aid"))
        end,
        actions = {aid = aid},
    }
end
