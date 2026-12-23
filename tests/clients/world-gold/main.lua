-- Plunder Isle LV (1.31). Start every control in a clean game.
local J = jass.call
local function raw(id) return (string.unpack(">I4", id)) end
return function(ctx)
    local p, gold = J("Player", 0), J("ConvertPlayerState", 1)
    local function money() return J("GetPlayerState", p, gold) end
    local function make(id, x, y)
        return assert(J("CreateUnit", p, raw(id), x, y, 0))
    end
    local tick, mine, worker, hall, before, ore = 0
    local x, y, mx, my = -3712, -5632, -4032, -6336
    ctx.session.every(0.5, function()
        tick = tick + 1
        if tick == 1 then
            local start = J("GetPlayerStartLocation", p)
            assert(J("GetStartLocationX", start) == x and J("GetStartLocationY", start) == y)
            local g = J("CreateGroup")
            J("GroupEnumUnitsInRect", g, J("GetWorldBounds"), nil)
            while true do
                local u = J("FirstOfGroup", g)
                if not u then break end
                J("GroupRemoveUnit", g, u)
                if J("GetUnitTypeId", u) == raw("ngol") and
                   J("GetUnitX", u) == mx and J("GetUnitY", u) == my then mine = u end
                if J("GetOwningPlayer", u) == p then J("RemoveUnit", u) end
            end
            J("DestroyGroup", g)
            ore = J("GetResourceAmount", assert(mine))
            J("FogEnable", false)
            J("FogMaskEnable", false)
            J("SetPlayerState", p, gold, 5000)
        elseif tick == 3 then
            hall = make("htow", x, y)
            assert(J("GetUnitAbilityLevel", hall, raw("Argl")) > 0)
            worker = make("hpea", (mx+x)/2, (my+y)/2)
            before = money()
            assert(J("IssueTargetOrder", worker, "harvest", mine))
        elseif tick == 16 then
            J("IssueTargetOrder", worker, "resumeharvesting", hall)
        elseif tick == 26 then
            local mined = ore - J("GetResourceAmount", mine)
            game.log(string.format("gold mined %d delivered %d", mined, money()-before))
            assert(mined >= 10)
            game.log("source complete")
        end
    end)
    return {schema=1, on_frame=function() end}
end
