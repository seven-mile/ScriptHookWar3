-- Offline only. Select a unit or ground item. Try -look, -gold, -play, -pose and -follow.
local J = jass.call

local function hex(c, alpha)
    return string.format("#%02X%02X%02X / %d", c.r, c.g, c.b, alpha)
end

return function(ctx)
    local player, previous = J("GetLocalPlayer")
    local function say(text)
        J("DisplayTimedTextToPlayer", player, 0, 0, 6, text)
    end
    local function inspect()
        local obj = selection.focus()
        local a = obj and obj.appearance
        if not a then return say("Select a unit or ground item") end
        local pos, r, anim = a.position, a.rotation, a.animation
        say(string.format("%s %s  %.2fx  %s|nBase %s   Sprite %s|nXYZ %.0f %.0f %.0f   YPR %.0f %.0f %.0f   Rate %.2f / %.2f",
            obj.kind, obj.type_id, a.scale, a.model or "-",
            hex(a.color, a.alpha), hex(a.effective_color, a.effective_alpha),
            pos.x, pos.y, pos.z, r.yaw, r.pitch, r.roll, anim.rate, anim.effective_rate))
    end
    local function gold()
        local obj = selection.focus()
        local a = obj and obj.appearance
        if not a then return inspect() end
        a.scale = 1.5
        a.color = {r = 255, g = 196, b = 64}
        a.alpha = 220
        inspect()
    end
    local function play()
        local obj = selection.focus()
        local a = obj and obj.appearance
        if not a then return inspect() end
        local anim = a.animation
        if not anim:play("attack") then return say("No attack sequence") end
        anim:queue("stand")
    end
    local function pose()
        local obj = selection.focus()
        if not obj or obj.kind ~= "unit" or not obj.movement or not obj.appearance then
            return say("Select a mobile unit")
        end
        local a = obj.appearance
        local pos = a.position
        pos.z = pos.z + 80
        a.position = pos
        a.rotation = {yaw = 75, pitch = 25, roll = -45}
        say("Visual pose pinned. Use -follow to resume tracking.")
    end
    local function follow()
        local obj = selection.focus()
        if not obj or not obj.appearance or not obj.appearance:follow() then
            return say("Select a mobile unit")
        end
        say("Following the unit")
    end
    ctx.session.every(0.2, function()
        local obj = selection.focus()
        if obj and obj ~= previous then inspect() end
        previous = obj
    end)
    return {
        schema = 1,
        on_create = function()
            for _, cmd in ipairs({"look", "gold", "play", "pose", "follow"}) do
                local t = J("CreateTrigger")
                J("TriggerRegisterPlayerChatEvent", t, player, "-" .. cmd, true)
                J("TriggerAddAction", t, jass.code(cmd))
            end
        end,
        actions = {look = inspect, gold = gold, play = play, pose = pose, follow = follow},
    }
end
