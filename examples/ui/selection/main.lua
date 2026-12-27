-- Single-player. Pin a patient while selecting other units.
return function()
    local pinned
    local function draw()
        ui.text("Medic")
        local unit = selection.focus()
        if unit and unit.kind ~= "unit" then unit = nil end
        if pinned and not pinned:is_valid() then pinned = nil end
        if not unit and not pinned then
            ui.text("Select a unit")
            return
        end
        local changed, pin = ui.checkbox("Pin patient", pinned ~= nil)
        if changed then pinned = pin and unit or nil end
        unit = pinned or unit
        if not unit then return end
        local life = unit.life
        ui.text(string.format("%s   %.0f / %.0f HP", unit.type_id, life.current, life.max))
        if not unit.dead and ui.button("Heal 100") then
            life.current = math.min(life.current + 100, life.max)
        end
    end
    return {schema = 1, on_ui = function() ui.window("Field kit", draw, {x = 32, y = 80, width = 360, height = 190}) end}
end
