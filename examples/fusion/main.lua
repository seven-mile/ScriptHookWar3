-- Single-player only. Select a Footman and a Rifleman, then type -fuse.
local recipe = require("recipe")
local J = jass.call
local function id(s) return (string.unpack(">I4", s)) end

return function(ctx)
    local player = J("GetLocalPlayer")
    local busy, unlocked = false, false
    local function say(text)
        J("DisplayTimedTextToPlayer", player, 0, 0, 5, text)
    end
    local function valid(u, kind)
        return J("GetUnitTypeId", u) == id(kind) and J("GetOwningPlayer", u) == player
            and J("GetWidgetLife", u) > 0.405
    end
    local function fuse()
        if busy then return end
        if unlocked then return say("Train more Iron Rangers at the Barracks.") end
        local a, b = table.unpack(selection.units())
        if a and valid(a, "hrif") then a, b = b, a end
        if selection.count() ~= 2 or not a or not b or not valid(a, "hfoo") or not valid(b, "hrif") then
            return say("Select one Footman and one Rifleman.")
        end

        busy = true
        ctx.objects.edit(recipe, function(status, rawcode)
            busy = false
            if status ~= "applied" then return say("Fusion " .. status) end
            unlocked = true
            if valid(a, "hfoo") and valid(b, "hrif") then
                local u = J("CreateUnit", player, id(rawcode), J("GetUnitX", b), J("GetUnitY", b), 270)
                if u then
                    J("RemoveUnit", a)
                    J("RemoveUnit", b)
                    J("ClearSelection")
                    J("SelectUnit", u, true)
                end
            end
            say("Iron Ranger unlocked at the Barracks.")
        end)
    end
    return {
        schema = 1,
        on_create = function()
            local trigger = J("CreateTrigger")
            J("TriggerRegisterPlayerChatEvent", trigger, player, "-fuse", true)
            J("TriggerAddAction", trigger, jass.code("fuse"))
            say("Select a Footman and a Rifleman, then type -fuse.")
        end,
        actions = {fuse = fuse},
    }
end
