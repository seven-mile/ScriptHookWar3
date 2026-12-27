return function(u, text)
    if not u or u.kind ~= "unit" then return "Select a unit." end
    local inv = u.inventory
    if text == "-courier" then
        if inv then return "Already has an inventory." end
        if not u:add_ability("AzC1") then return "Installation failed." end
        inv = u.inventory
    elseif not inv or inv.ability.type_id ~= "AzC1" then
        return "Select a courier."
    elseif text == "-pouch" then
        -- One personal slot at this level. Never shrink a loaded inventory.
        local a = inv.ability
        local level = a.definition.levels[a.level]
        if level.capacity > a.level * 2 or level.capacity >= 6 then return "No room for a pouch." end
        level.capacity = level.capacity + 1
    elseif text == "-upgrade" then
        local a = inv.ability
        if a.level >= 3 then return "Already at maximum level." end
        if not a:set_level(a.level + 1) then return "Upgrade failed." end
    elseif text == "-retire" then
        if inv.count > 0 then return "Unload cargo first." end
        return inv.ability:remove() and "Courier retired." or "Removal failed."
    end
    return ("Cargo: %d/%d"):format(inv.count, inv.capacity)
end
