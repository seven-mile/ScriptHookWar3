-- Offline only. Send H, D, three Tabs and a click on the centered item when prompted, with default hotkeys.
local J = jass.call
local function raw(id) return (string.unpack(">I4", id)) end
local function spawn(id, x)
    local u = assert(J("CreateUnit", J("GetLocalPlayer"), raw(id), x, 0, 0))
    J("SetUnitInvulnerable", u, true)
    return u
end

local function checkEmpty()
    local s = selection.snapshot()
    local groups, active = s.subgroups, s.active
    assert(not active and #groups == 0 and #selection.subgroup() == 0)
    assert(not s.focus and not selection.focus() and #s.units == 0 and #selection.units() == 0)
end

local function checkGroups(expected)
    local s = selection.snapshot()
    local groups, active = s.subgroups, s.active
    local current, all = selection.subgroup(), selection.units()
    assert(rawequal(s.focus, selection.focus()) and s.focus.kind == "unit")
    assert(#s.units == #all)
    for i, u in ipairs(all) do assert(rawequal(u, s.units[i])) end
    assert(#groups == expected and groups[active] and #current == #groups[active])
    local n = 0
    for i, g in ipairs(groups) do
        assert(#g > 0)
        for j, u in ipairs(g) do
            local found
            for k, v in pairs(all) do
                if u == v then found = k end
            end
            assert(found)
            all[found] = nil
            n = n + 1
            if i == active then assert(current[j] == u) end
        end
    end
    assert(not next(all) and n == #selection.units() and current[1] == selection.focus())
    return groups, active
end

return function(ctx)
    local step, taps, units, orders = 0, 0, {}, {}
    local head, first, previous, survivor, trigger
    local p = J("GetLocalPlayer")
    local marks, seen, reused = {}, {}, 0
    local target, other, hero, ox, oy, beforeX
    local function churn()
        for i = 1, 4 do
            local a = assert(J("CreateItem", raw("rat6"), 0, -600))
            assert(a.kind == "item" and not marks[a])
            marks[a] = true
            if jass.signature("GetHandleId") then
                local id = J("GetHandleId", a)
                if seen[id] then reused = reused + 1 end
                seen[id] = true
            end
            J("RemoveItem", a)
        end
    end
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
        if step <= 10 then churn() end
        if step == 1 then
            marks[p] = "player"
            assert(p.kind == "player" and marks[ctx.game.player(p:id())] == "player")
            assert(rawequal(J("Player", p:id()), p))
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
                marks[units[i]] = i
                if id == "hrif" then assert(J("UnitAddAbility", units[i], raw("Adef"))) end
            end
        elseif step == 6 then
            checkEmpty()
            J("SelectUnit", units[1], true)
        elseif step == 11 then
            checkGroups(1)
            assert(selection.focus() == units[1])
            for i = 2, 6 do J("SelectUnit", units[i], true) end
        elseif step == 17 then
            checkGroups(3)
            assert(#selection.subgroup() == 3 and marks[selection.focus()])
            game.log("distinct item keys, repeated numeric IDs " .. reused)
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
            J("RemoveUnit", selection.focus())
        elseif step == 1028 then
            checkGroups(1)
            assert(selection.focus() == survivor and #selection.units() == 1)
            J("ClearSelection")
        elseif step == 1034 then
            checkEmpty()
            J("FogEnable", false)
            J("FogMaskEnable", false)
            hero = spawn("Hpal", -400)
            target = assert(J("CreateItem", raw("rat6"), 0, -600))
            other = assert(J("CreateItem", raw("rat6"), 500, -600))
            marks[target], marks[other] = "target", "other"
            ox, oy = J("GetItemX", other), J("GetItemY", other)
            J("SetCameraPosition", J("GetItemX", target), J("GetItemY", target))
        elseif step == 1040 then
            game.log("item ready")
        elseif step == 1041 then
            local s = selection.snapshot()
            if not s.focus then step = 1040 return end
            assert(s.focus.kind == "item" and marks[s.focus] == "target")
            assert(not s.active and #s.subgroups == 0 and #s.units == 0)
            assert(rawequal(selection.focus(), target) and #selection.subgroup() == 0)
            local x, y = J("GetItemX", target), J("GetItemY", target)
            game.log("inspect " .. J("GetItemName", target) .. " " .. x .. " " .. y)
            beforeX = x
            J("SetItemPosition", s.focus, x + 250, y)
        elseif step == 1045 then
            local afterX = J("GetItemX", target)
            game.log("moved x " .. afterX)
            assert(selection.focus() == target and afterX ~= beforeX)
            assert(J("GetItemX", other) == ox and J("GetItemY", other) == oy)
            assert(J("UnitAddItem", hero, target))
            assert(marks[J("UnitItemInSlot", hero, 0)] == "target")
        elseif step == 1050 then
            checkEmpty()
            game.log("selection complete")
        end
    end)
    return {schema = 1}
end
