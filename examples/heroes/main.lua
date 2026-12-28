-- Single-player only. Selection is local.
local J, training = jass.call, require("training")

local function line(label, a)
    return string.format("%s %d %+d = %d  (%.2f/lvl)", label, a.base, a.bonus, a.total, a.growth)
end

return function()
    local player = J("GetLocalPlayer")
    local function display(text)
        J("DisplayTimedTextToPlayer", player, 0, 0, 6, text)
    end
    local function run(action)
        local u = selection.focus()
        local h = u and u.kind == "unit" and u.hero
        if not h then return display("Select a hero") end
        if action then
            if u.dead or J("GetOwningPlayer", u) ~= player then
                return display("Select a living hero you own")
            end
            action(h)
        end
        display(table.concat({
            string.format("%s  Level %d  XP %d  Points %d", u.type_id, h.level, h.experience, h.skill_points),
            line("STR", h.strength), line("AGI", h.agility), line("INT", h.intelligence),
        }, "|n"))
    end
    return {
        schema = 1,
        on_create = function()
            for _, name in ipairs({"hero", "awaken", "rebirth"}) do
                local t = J("CreateTrigger")
                J("TriggerRegisterPlayerChatEvent", t, player, "-" .. name, true)
                J("TriggerAddAction", t, jass.code(name))
            end
        end,
        actions = {
            hero = function() run() end,
            awaken = function() run(training.awaken) end,
            rebirth = function() run(training.rebirth) end,
        },
    }
end
