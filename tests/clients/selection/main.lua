-- Local offline test. Press Tab once per prompt. Do not change the selection.
local J = jass.call
local function spawn(raw, x)
    return assert(J("CreateUnit", J("GetLocalPlayer"), string.unpack(">I4", raw), x, 0, 0))
end

return function(ctx)
    local step, taps, previous = 0, 0
    local a, b, c, d, first, head
    local seen = {}
    ctx.session.every(0.1, function()
        step = step + 1
        if step == 1 then
            a, b, c = spawn("hfoo", 0), spawn("hrif", 150), spawn("hmpr", 300)
            J("ClearSelection")
        elseif step == 6 then
            assert(not selection.primary() and #selection.units() == 0)
            assert(selection.count() == 0 and not selection.contains(a))
            J("SelectUnit", a, true)
        elseif step == 11 then
            assert(selection.primary() == a and selection.units()[1] == a)
            assert(selection.count() == 1 and selection.contains(a) and not selection.contains(b))
            J("SelectUnit", b, true)
            J("SelectUnit", c, true)
        elseif step >= 16 and taps < 3 then
            local all = selection.units()
            assert(#all == 3 and selection.count() == 3)
            head = head or all[1]
            assert(all[1] == head)
            local members = {}
            for _, u in ipairs(all) do
                assert(selection.contains(u))
                members[J("GetUnitTypeId", u)] = true
            end
            for _, u in ipairs({a, b, c}) do assert(members[J("GetUnitTypeId", u)]) end
            local u = assert(selection.primary())
            assert(u == a or u == b or u == c)
            if u ~= previous then
                if previous then taps = taps + 1 end
                previous = u
                first = first or u
                local id = J("GetUnitTypeId", u)
                game.log(string.format("focus %d %08x head %08x", taps, id, J("GetUnitTypeId", all[1])))
                if taps < 3 then
                    assert(not seen[id])
                    seen[id] = true
                    game.log("tab ready")
                else
                    assert(u == first and head ~= nil)
                    J("ClearSelection")
                    step = 1000
                end
            end
        elseif step == 1006 then
            assert(not selection.primary() and #selection.units() == 0)
            d = spawn("hfoo", 450)
            J("SelectUnit", d, true)
            J("SelectUnit", a, true)
        elseif step == 1012 then
            local u = selection.primary()
            assert((u == a or u == d) and #selection.units() == 2)
            J("RemoveUnit", u)
            previous = u == a and d or a
        elseif step == 1022 then
            assert(selection.primary() == previous and #selection.units() == 1)
            assert(selection.contains(previous) and selection.count() == 1)
            J("ClearSelection")
        elseif step == 1028 then
            assert(not selection.primary() and #selection.units() == 0)
            game.log("selection complete")
        end
    end)
    return {schema = 1}
end
