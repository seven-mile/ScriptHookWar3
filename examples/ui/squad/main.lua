-- Single-player. Inspect the local Tab subgroup; focus one unit at a time.
local J = jass.call
return function()
    local woundedOnly = false
    local function draw()
        ui.text("Active subgroup")
        local _, enabled = ui.checkbox("Wounded only", woundedOnly)
        woundedOnly = enabled
        local count = 0
        for i, unit in ipairs(selection.subgroup()) do
            local life = unit.life
            if not woundedOnly or life.current < life.max then
                count = count + 1
                ui.id(i, function()
                    ui.text(string.format("%s   %.0f / %.0f HP", unit.type_id, life.current, life.max))
                    if ui.button("Focus") then
                        J("ClearSelection")
                        J("SelectUnit", unit, true)
                    end
                end)
            end
        end
        if count == 0 then ui.text("No matching units") end
    end
    return {schema = 1, on_ui = function() ui.window("Field kit", draw, {x = 404, y = 80, width = 360, height = 190}) end}
end
