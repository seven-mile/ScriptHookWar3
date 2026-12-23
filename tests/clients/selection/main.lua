-- Offline only. Send H, D and three Tabs when prompted, with default hotkeys.
local J = jass.call
local function raw(id) return (string.unpack(">I4", id)) end
local function spawn(id, x)
    local u = assert(J("CreateUnit", J("GetLocalPlayer"), raw(id), x, 0, 0))
    J("SetUnitInvulnerable", u, true)
    return u
end

local function checkEmpty()
    local groups, active = selection.subgroups()
    assert(not active and #groups == 0 and #selection.subgroup() == 0)
    assert(not selection.primary() and #selection.units() == 0 and selection.count() == 0)
end

local function checkGroups(expected)
    local groups, active = selection.subgroups()
    local current, all = selection.subgroup(), selection.units()
    assert(#groups == expected and groups[active] and #current == #groups[active])
    local n = 0
    for i, g in ipairs(groups) do
        assert(#g > 0)
        for j, u in ipairs(g) do
            local found
            for k, v in pairs(all) do
                if u == v then found = k end
            end
            assert(found and selection.contains(u))
            all[found] = nil
            n = n + 1
            if i == active then assert(current[j] == u) end
        end
    end
    assert(not next(all) and n == selection.count() and current[1] == selection.primary())
    return groups, active
end

return function(ctx)
    local step, taps, units, orders = 0, 0, {}, {}
    local head, first, previous, survivor, trigger
    local p = J("GetLocalPlayer")
    local function recipients(order, expected)
        local s = ""
        for i = 1, 6 do
            if orders[i] == order then s = s .. i end
        end
        game.log("order " .. order .. " members " .. s)
        assert(s == expected)
    end
    ctx.session.every(0.1, function()
        step = step + 1
        if step == 1 then
            J("ClearSelection")
            J("SetPlayerTechResearched", p, raw("Rhde"), 1)
            trigger = J("CreateTrigger")
            J("TriggerRegisterPlayerUnitEvent", trigger, p, J("ConvertPlayerUnitEvent", 38), nil)
            J("TriggerAddAction", trigger, jass.code(function()
                for i, u in ipairs(units) do
                    if u == J("GetTriggerUnit") then orders[i] = J("GetIssuedOrderId") end
                end
            end))
            for i, id in ipairs({"hfoo", "hrif", "hmpr", "hfoo", "hrif", "hfoo"}) do
                units[i] = spawn(id, i * 90)
                if id == "hrif" then assert(J("UnitAddAbility", units[i], raw("Adef"))) end
            end
        elseif step == 6 then
            checkEmpty()
            assert(not selection.contains(units[1]))
            J("SelectUnit", units[1], true)
        elseif step == 11 then
            checkGroups(1)
            assert(selection.primary() == units[1] and not selection.contains(units[2]))
            for i = 2, 6 do J("SelectUnit", units[i], true) end
        elseif step == 17 then
            checkGroups(3)
            assert(#selection.subgroup() == 3)
            game.log("H ready")
        elseif step >= 18 and step < 100 then
            if orders[1] ~= 851993 then step = 18
            elseif step == 24 then
                recipients(851993, "123456")
                orders = {}
                game.log("D ready")
                step = 100
            end
        elseif step > 100 and step < 200 then
            if orders[1] ~= 852055 then step = 101
            elseif step == 107 then
                recipients(852055, "12456")
                J("DestroyTrigger", trigger)
                step = 200
            end
        elseif step > 200 and taps < 3 then
            local groups, active = checkGroups(3)
            local all = selection.units()
            head = head or all[1]
            assert(#all == 6 and all[1] == head)
            for _, g in ipairs(groups) do
                local id = J("GetUnitTypeId", g[1])
                local size = ({[raw("hfoo")] = 3, [raw("hrif")] = 2, [raw("hmpr")] = 1})[id]
                assert(#g == size)
                for _, u in ipairs(g) do assert(J("GetUnitTypeId", u) == id) end
            end
            if active ~= previous then
                if previous then
                    assert(active == previous % 3 + 1)
                    taps = taps + 1
                end
                first = first or active
                previous = active
                game.log(string.format("focus %d group %d size %d", taps, active, #groups[active]))
                if taps < 3 then game.log("tab ready")
                else
                    assert(active == first)
                    J("ClearSelection")
                    step = 1000
                end
            end
        elseif step == 1006 then
            checkEmpty()
            for i = 1, 3 do J("SelectUnit", spawn("Hpal", -i * 90), true) end
        elseif step == 1012 then
            local groups = checkGroups(3)
            for _, g in ipairs(groups) do assert(#g == 1) end
            game.log("three paladins three groups")
            J("ClearSelection")
            J("SelectUnit", units[1], true)
            J("SelectUnit", units[4], true)
        elseif step == 1018 then
            checkGroups(1)
            survivor = selection.subgroup()[2]
            J("RemoveUnit", selection.primary())
        elseif step == 1028 then
            checkGroups(1)
            assert(selection.primary() == survivor and selection.count() == 1)
            J("ClearSelection")
        elseif step == 1034 then
            checkEmpty()
            game.log("selection complete")
        end
    end)
    return {schema = 1}
end
