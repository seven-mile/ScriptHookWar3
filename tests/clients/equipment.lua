-- Install as main.lua alongside examples/equipment/data.lua on a fresh melee map.
local J = jass.call
local function id(s) return (string.unpack(">I4", s)) end

return function(ctx)
    local p, gold = J("Player", 0), J("ConvertPlayerState", 1)
    local shop, hero, tick, before, base, item
    local function purse() return J("GetPlayerState", p, gold) end
    local function check(equipped)
        local str = J("GetHeroStr", hero, true)
        assert(str == base + (equipped and 17 or 0))
        assert(J("GetUnitAbilityLevel", hero, id("Aeq1")) == (equipped and 1 or 0))
        game.log("equipment strength " .. str)
    end
    ctx.session.every(0.5, function()
        if not tick then return end
        tick = tick + 1
        if tick == 1 then
            ctx.objects.read(function(data)
                local blade, stock = data.items.Ieq1, data.units.hvlt.sells
                assert(stock[#stock] == blade and blade.gold_cost == 317)
                assert(blade.abilities[1].levels[1].Iatt == 37)
                assert(blade.abilities[2].levels[1].Istr == 17)
            end)
            J("SetPlayerState", p, gold, 5000)
            shop = assert(J("CreateUnit", p, id("hvlt"), 0, 0, 0))
            hero = assert(J("CreateUnit", p, id("Hpal"), 220, 0, 0))
            base = J("GetHeroStr", hero, true)
            check(false)
        elseif tick == 4 then
            before = purse()
            assert(J("IssueNeutralImmediateOrderById", p, shop, id("Ieq1")))
        elseif tick == 7 then
            assert(before - purse() == 317)
            item = J("UnitItemInSlot", hero, 0)
            if not item then
                -- An order without a selected buyer can leave the purchase on the ground.
                J("EnumItemsInRect", J("GetWorldBounds"), nil, jass.code(function()
                    local candidate = J("GetEnumItem")
                    if J("GetItemTypeId", candidate) == id("Ieq1") then item = candidate end
                end))
                assert(item and J("UnitAddItem", hero, item))
            end
            assert(J("GetItemTypeId", item) == id("Ieq1") and J("GetItemName", item) == "Dragon Fang")
            game.log("equipment bought Dragon Fang 317")
            check(true)
            J("UnitRemoveItem", hero, item)
        elseif tick == 8 then
            check(false)
            assert(J("UnitAddItem", hero, item))
        elseif tick == 9 then
            check(true)
            game.log("equipment complete")
            tick = nil
        end
    end)
    return {schema=1, on_create=function() tick=0 end}
end
