-- Run with examples/equipment on a fresh melee map and an unused test save.
local J = jass.call
local save = [[Save\shw3-forge.w3z]]
local function raw(s) return (string.unpack(">I4", s)) end

return function(ctx)
    local p, gold = J("Player", 0), J("ConvertPlayerState", 1)
    local step, ticks, hero, shop, price, name, bonus = 0, 0
    local function purse() return J("GetPlayerState", p, gold) end
    local function key() return string.pack(">I4", state.blade) end
    local function verify()
        ctx.objects.read(function(data)
            local blade = data.items[key()]
            assert(blade.gold_cost == price and blade.name == name)
            assert(blade.abilities[2].levels[1].Istr == bonus)
            local stock = data.units.hvlt.sells
            assert(stock[#stock] == blade)
        end)
        game.log("forge item " .. key() .. " " .. tostring(J("GetObjectName", state.blade)))
        assert(J("GetObjectName", state.blade) == name)
    end
    local function start()
        verify()
        J("SetPlayerState", p, gold, 5000)
        shop = assert(J("CreateUnit", p, raw("hvlt"), 0, 0, 0))
        hero = assert(J("CreateUnit", p, raw("Hpal"), 220, 0, 0))
        J("SetUnitInvulnerable", hero, true)
        ticks, step = 0, 3
    end
    local function publish(first)
        step = 0
        ctx.objects.edit(function(data)
            local blade = first and data.items.Ieq1:clone() or data.items[key()]
            if first then
                local skill = data.abilities.Aeq2:clone()
                blade.abilities = {data.abilities.Aeq1, skill}
                data.units.hvlt.sells:append(blade)
            end
            blade.abilities[2].levels[1].Istr = bonus
            blade.gold_cost = price
            blade.name = name
            assert(blade.gold_cost == price)
            return blade.id
        end, function(status, id)
            game.log("forge publish " .. status)
            assert(status == "applied")
            assert(id == "I000")
            state.blade = raw(id)
            start()
        end)
    end
    local function savedHero()
        local g = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", g, p, nil)
        local u = J("FirstOfGroup", g)
        while u and J("GetUnitTypeId", u) ~= raw("Hpal") do
            J("GroupRemoveUnit", g, u)
            u = J("FirstOfGroup", g)
        end
        J("DestroyGroup", g)
        local item = assert(J("UnitItemInSlot", assert(u), 0))
        assert(J("GetItemTypeId", item) == state.blade and J("GetItemName", item) == name)
        local gain = J("GetHeroStr", u, true) - J("GetHeroStr", u, false)
        game.log("forge retained " .. gain)
        assert(gain == bonus)
        J("RemoveItem", item)
        J("RemoveUnit", u)
    end
    local function buy()
        local item = J("UnitItemInSlot", hero, 0)
        if not item then
            J("EnumItemsInRect", J("GetWorldBounds"), nil, jass.code(function()
                local it = J("GetEnumItem")
                if J("GetItemTypeId", it) == state.blade then item = it end
            end))
            assert(item and J("UnitAddItem", hero, item))
        end
        local gain = J("GetHeroStr", hero, true) - J("GetHeroStr", hero, false)
        game.log("forge bought " .. J("GetItemName", item) .. " " .. (5000 - purse()) .. " " .. gain)
        assert(J("GetItemTypeId", item) == state.blade and J("GetItemName", item) == name)
        assert(5000 - purse() == price and gain == bonus)
        J("RemoveUnit", shop)
        if state.restored ~= 1 and price == 317 then
            -- Save a real carried instance. Keep its owner away from the second purchase.
            J("SetUnitPosition", hero, -1300, -900)
        else
            J("RemoveItem", item)
            J("RemoveUnit", hero)
        end
    end
    ctx.session.every(0.5, function()
        ticks = ticks + 1
        if step == 1 then
            -- Exercise an existing negative name cache before creating the type.
            J("GetObjectName", raw("I000"))
            publish(true)
        elseif step == 3 and ticks == 3 then
            assert(J("IssueNeutralImmediateOrderById", p, shop, state.blade))
        elseif step == 3 and ticks == 6 then
            buy()
            if state.restored == 1 then
                step = 0
                -- Only the skill is edited. Its consuming item is a direct dependent.
                ctx.objects.edit(function(data)
                    data.items[key()].abilities[2].levels[1].Istr = 25
                end, function(status)
                    assert(status == "applied")
                    local u = assert(J("CreateUnit", p, raw("Hpal"), 220, 0, 0))
                    local item = assert(J("CreateItem", state.blade, 0, 0))
                    assert(J("UnitAddItem", u, item))
                    assert(J("GetHeroStr", u, true) - J("GetHeroStr", u, false) == 25)
                    game.log("forge complete")
                end)
            elseif price == 317 then
                step = 4
                local t = J("CreateTrigger")
                assert(J("TriggerAddAction", t, jass.code("save")))
                J("TriggerExecute", t)
                J("DestroyTrigger", t)
            else
                step = 0
                J("LoadGame", save, false)
            end
        elseif step == 4 and J("SaveGameExists", save) then
            price, name, bonus = 619, "Dragon Fang II", 33
            publish(false)
        elseif step == 5 then
            savedHero()
            start()
        end
    end)
    price, name, bonus = 317, "Dragon Fang I", 17
    return {
        schema = 1, fields = {blade=1, restored=2},
        on_create = function()
            if J("SaveGameExists", save) then
                game.log("forge cold")
                J("LoadGame", save, false)
                return
            end
            game.on_loaded("loaded")
            step = 1
        end,
        actions = {
            save = function() game.log("forge save"); J("SaveGame", save) end,
            loaded = function()
                game.log("forge early")
                verify()
                state.restored, step = 1, 5
            end,
        },
    }
end
