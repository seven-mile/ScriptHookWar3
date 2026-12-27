return function(u, text)
    if not u or u.kind ~= "unit" then return "Select a unit." end
    local inv = u.inventory
    if text == "-courier" then
        local added, why = u:add_inventory("AzC1")
        if not added then return why end
        inv = added
    elseif not inv or inv.ability.type_id ~= "AzC1" then
        return "Select a courier."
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
