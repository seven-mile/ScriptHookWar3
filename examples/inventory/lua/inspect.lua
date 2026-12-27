local function describe(item)
    local skills = {}
    for i, grant in ipairs(item.grants) do
        local a = grant.ability
        local state = not a and "-" or a.disabled and "off" or "on"
        skills[i] = string.format("%d:%s [%s]", i, grant.type_id, state)
    end
    return string.format("%s x%d  %s", item.type_id, item.charges, table.concat(skills, "  "))
end

return function(obj)
    if obj and obj.kind == "item" then return describe(obj) end
    if not obj or obj.kind ~= "unit" then return "Select a unit or item" end
    local inv = obj.inventory
    if not inv then return obj.type_id .. "  No inventory" end
    local lines = {string.format("%s  Inventory %d/%d", obj.type_id, inv.count, inv.capacity)}
    for slot = 1, inv.capacity do
        local item = inv[slot]
        lines[#lines + 1] = slot .. ". " .. (item and describe(item) or "-")
    end
    return table.concat(lines, "|n")
end
