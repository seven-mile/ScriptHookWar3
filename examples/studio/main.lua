-- Local, single-player. Selection changes the instance panel only.
local browser = require("browser")
local console = require("console")
local J = jass.call

local function edit(component, key, label, speed, low, high)
    local changed, value = ui.drag_float(label, component[key], speed, low, high)
    if changed then component[key] = value end
end

local function vital(v, label, minimum)
    edit(v, "current", label, 1, minimum, 16777216)
    local changed, value = ui.drag_int(label .. " max", math.floor(v.max), 1, minimum, 16777216)
    if changed then v.max = value end
end

local function inspect(obj)
    if obj.kind == "item" then
        ui.text("Life " .. obj.current_life)
        local changed, value = ui.drag_int("Charges", obj.charges, 1, 0, 9999)
        if changed then J("SetItemCharges", obj, value) end
        ui.text("Grants")
        for i, grant in ipairs(obj.grants) do
            ui.text(i .. "  " .. (grant:is_valid() and grant.type_id or "-"))
        end
        return
    end
    if obj.dead then
        ui.text("Dead")
        return
    end
    vital(obj.life, "HP", 1)
    vital(obj.mana, "Mana", 0)
    ui.text(string.format("Armor  %.2f", obj.defense.armor))
    local move = obj.movement
    if move then
        edit(move, "base_speed", "Base speed", 1, 0, 100000)
        ui.text(string.format("Effective  %.1f", move.speed))
    end
    local attack = obj.attack
    if attack then
        for i = 1, #attack.weapons do
            local w = attack.weapons[i]
            if w.enabled then
                ui.id(i, function()
                    ui.separator()
                    ui.text(string.format("Weapon %d   %d - %d", i, w.min_damage, w.max_damage))
                    edit(w, "range", "Range", 1, 0, 100000)
                    edit(w, "cooldown", "Cooldown", 0.01, 0.1, 3600)
                end)
            end
        end
    end
end

return function(ctx)
    local open, draw = browser(ctx.objects)
    local prompt = ctx.evaluate and console(ctx)
    local pinned, previous, previousType
    local generation = 0
    local function inspector()
        if pinned and not pinned:is_valid() then pinned = nil end
        local target = selection.focus()
        local changed, pin = ui.checkbox("Pin", pinned ~= nil)
        if changed then pinned = pin and target or nil end
        target = pinned or target
        if not target then
            ui.text("Select a unit or ground item")
            return
        end
        local id = target.type_id
        if previous ~= target or previousType ~= id then
            previous, previousType = target, id
            generation = generation + 1
        end
        ui.same_line()
        if ui.button("Browse " .. id) then open(target.kind .. "s", id) end
        ui.separator()
        ui.text(target.kind .. "  " .. id .. "   /   Live edits")
        -- A press that started on a different agent must not edit this one.
        ui.id(generation, function() inspect(target) end)
    end
    return {
        schema = 1,
        on_frame = prompt and prompt.on_frame,
        on_ui = function()
            if prompt and prompt.on_ui() then return end
            ui.window("Selection Inspector", inspector, {x=12, y=42, width=280, height=390})
            ui.window("Object Browser", draw, {x=300, y=42, width=416, height=470})
        end
    }
end
