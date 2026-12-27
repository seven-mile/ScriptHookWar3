-- Single-player. Select a hero or a ground item.
local J, forge = jass.call, require("forge")
local function command(target, text)
    if not target then return "Select a hero or ground claws." end
    if text == "-roll" then
        if target.kind ~= "unit" or not target.inventory then return "Select a carrier." end
        local claws = J("CreateItem", string.unpack(">I4", "rat6"), J("GetUnitX", target), J("GetUnitY", target))
        if not claws then return "Could not create claws." end
        local value = forge.roll(claws.grants[1])
        local where = J("UnitAddItem", target, claws) and "equipped" or "on ground"
        return ("Rolled +%d (%s)"):format(value, where)
    end
    local item = target.kind == "item" and target or
        (target.kind == "unit" and target.inventory and target.inventory[1])
    if not item or item.type_id ~= "rat6" then return "Select claws or put them in slot 1." end
    -- Stock claws have one native grant. Treat subsequent AIt6 entries as gems.
    if text == "-socket" then
        local n = J("GetRandomInt", 3, 9)
        local gem = item:add_grant("AIt6", function(d)
            d.levels[1].Iatt = n
        end)
        if not gem then return "Cannot add another gem." end
        return ("Gem #%d: +%d (%s)"):format(gem.index, n, gem.ability and "active" or "stored")
    end
    if text == "-unsocket" or text == "-polish" then
        local grants = item.grants
        local gem = grants[#grants]
        if #grants < 2 or gem.type_id ~= "AIt6" then return "Socket a gem first." end
        if text == "-unsocket" then return gem:remove() and "Removed gem." or "Removal failed." end
        local value = forge.upgrade(gem)
        local active = gem.ability and gem:regrant()
        return ("Gem +%d (%s)"):format(value, active and "active" or "next equip")
    end
    local value = forge.upgrade(item.grants[1])
    return ("Next equip: +%d. Drop and pick up to apply."):format(value)
end

return function()
    local player = J("GetLocalPlayer")
    return {
        schema = 1,
        on_create = function()
            local t = J("CreateTrigger")
            for _, text in ipairs({"-roll", "-forge", "-socket", "-polish", "-unsocket"}) do
                J("TriggerRegisterPlayerChatEvent", t, player, text, true)
            end
            J("TriggerAddAction", t, jass.code("forge"))
        end,
        actions = {
            forge = function()
                local message = command(selection.focus(), J("GetEventPlayerChatString"))
                J("DisplayTimedTextToPlayer", player, 0, 0, 6, message)
            end,
        },
    }
end
