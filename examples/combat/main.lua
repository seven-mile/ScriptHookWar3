-- Select a unit to inspect it. Type -elite to promote your active subgroup.
local squad = require("squad")
local J = jass.call
return function(ctx)
    local player, last = J("GetLocalPlayer")
    local function say(text)
        J("DisplayTimedTextToPlayer", player, 0, 0, 5, text)
    end
    ctx.session.every(0.2, function()
        local u = selection.focus()
        if u ~= last and u and u.kind == "unit" then say(squad.inspect(u)) end
        last = u
    end)
    return {
        schema = 1,
        on_create = function()
            local t = J("CreateTrigger")
            J("TriggerRegisterPlayerChatEvent", t, player, "-elite", true)
            J("TriggerAddAction", t, jass.code("promote"))
        end,
        actions = {
            promote = function()
                say("Promoted: " .. squad.promote(player))
                last = nil
            end,
        },
    }
end
