-- Single-player only. Select a unit or ground item and type -gear.
local J, inspect = jass.call, require("inspect")

return function()
    local player = J("GetLocalPlayer")
    return {
        schema = 1,
        on_create = function()
            local t = J("CreateTrigger")
            J("TriggerRegisterPlayerChatEvent", t, player, "-gear", true)
            J("TriggerAddAction", t, jass.code("gear"))
        end,
        actions = {
            gear = function()
                J("DisplayTimedTextToPlayer", player, 0, 0, 8, inspect(selection.focus()))
            end,
        },
    }
end
