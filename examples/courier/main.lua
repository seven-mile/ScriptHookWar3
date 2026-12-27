-- Single-player. Select a worker without an inventory.
local J = jass.call

local command = require("command")

return function()
    local p = J("GetLocalPlayer")
    return {
        schema = 1,
        on_create = function()
            local trigger = J("CreateTrigger")
            for _, text in ipairs({"-courier", "-pouch", "-upgrade", "-retire"}) do
                J("TriggerRegisterPlayerChatEvent", trigger, p, text, true)
            end
            J("TriggerAddAction", trigger, jass.code("command"))
        end,
        actions = {
            command = function()
                local message = command(selection.focus(), J("GetEventPlayerChatString"))
                J("DisplayTimedTextToPlayer", p, 0, 0, 5, message)
            end,
        },
    }
end
