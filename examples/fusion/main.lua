-- Single-player only. Select a Footman and a Rifleman, then type -fuse.
local recipe = require("recipe")
local J = jass.call

return function(ctx)
    local player = J("GetLocalPlayer")
    local busy = false
    local function say(text)
        J("DisplayTimedTextToPlayer", player, 0, 0, 5, text)
    end
    local function valid(u, kind)
        return u:is_valid() and u.type_id == kind and J("GetOwningPlayer", u) == player
            and J("GetWidgetLife", u) > 0.405
    end
    local function fuse()
        if busy then return end
        if state.unlocked == 1 then return say("Train more Iron Rangers at the Barracks.") end
        local a, b, extra = table.unpack(selection.units())
        if a and valid(a, "hrif") then a, b = b, a end
        if extra or not a or not b or not valid(a, "hfoo") or not valid(b, "hrif") then
            return say("Select one Footman and one Rifleman.")
        end

        busy = true
        ctx.objects.edit(recipe, function(status, rawcode)
            busy = false
            if status ~= "applied" then return say("Fusion " .. status) end
            -- Publication unlocks training even if either ingredient has since disappeared.
            state.unlocked = 1
            if not valid(a, "hfoo") or not valid(b, "hrif") then
                return say("Training unlocked. Fusion cancelled because an ingredient changed.")
            end
            local ok, why = b:change_type(rawcode)
            if not ok then return say("Training unlocked. Fusion failed: " .. why) end
            if valid(a, "hfoo") then J("RemoveUnit", a) end
            J("ClearSelection")
            J("SelectUnit", b, true)
            say("Iron Ranger unlocked at the Barracks.")
        end)
    end
    return {
        schema = 2,
        fields = {unlocked = 1},
        on_create = function()
            local trigger = J("CreateTrigger")
            J("TriggerRegisterPlayerChatEvent", trigger, player, "-fuse", true)
            J("TriggerAddAction", trigger, jass.code("fuse"))
            say("Select a Footman and a Rifleman, then type -fuse.")
        end,
        actions = {fuse = fuse},
    }
end
