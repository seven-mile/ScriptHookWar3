-- Copy the example main.lua into lua/demo.lua and declare demo = "demo.lua".
local demo = require("demo")
local J = jass.call
local function id(s) return (string.unpack(">I4", s)) end
return function(ctx)
    local spec = demo(ctx)
    local player = J("GetLocalPlayer")
    local step, barracks, a, b, rawcode, trained, done, rejected = 0
    local function spawn(name, x)
        return assert(J("CreateUnit", player, id(name), x, 0, 0))
    end
    ctx.session.every(0.5, function()
        step = step + 1
        if step == 1 then
            for _, k in ipairs({1,2,4}) do
                J("SetPlayerState", player, J("ConvertPlayerState", k), k == 4 and 95 or 5000)
            end
            spawn("hbla", -1100)
            barracks = spawn("hbar", 600)
            a, b = spawn("hfoo", 0), spawn("hrif", -300)
            J("ClearSelection")
            J("SelectUnit", a, true)
            J("SelectUnit", b, true)
        elseif step == 2 then
            assert(#selection.units() == 2)
            local t = J("CreateTrigger")
            assert(J("TriggerAddAction", t, jass.code("fuse")))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
            assert(#selection.units() == 2)
            rawcode = ctx.objects.read(function(data)
                local list = data.units.hbar.trains
                return list[#list].id
            end)
            local ok, why = b:change_type(rawcode)
            assert(not ok and why == "unknown_type" and b.type_id == "hrif")
            local hosts = {[b] = true}
            assert(ctx.objects.edit(function(data)
                local u = data.units[rawcode]
                assert(u.name == "Iron Ranger")
                local before = u.life.max
                u.life.max = u.life.max * 2
                u.life.max = u.life.max + 1
                assert(u.life.max == before * 2 + 1)
                return u.life.max
            end, function(status, hp)
                assert(status == "applied" and #selection.units() == 1)
                local unit = assert(selection.focus())
                assert(hosts[unit] and unit.type_id == rawcode)
                assert(unit:change_type(rawcode))
                assert(J("GetUnitTypeId", unit) == id(rawcode))
                assert(J("GetUnitName", unit) == "Iron Ranger")
                assert(math.floor(J("GetWidgetLife", unit) + 0.5) == hp)
                assert(J("GetUnitAbilityLevel", unit, id("Adef")) == 1)
                game.log("fusion applied " .. rawcode .. " " .. hp)
                -- An edit made inside a completion belongs to the next batch.
                local levels = ctx.objects.read(function(data)
                    return data.abilities.AHhb.level_count
                end)
                assert(levels > 1)
                ctx.objects.edit(function(data)
                    data.abilities.AHhb.level_count = 1
                end, function(outcome)
                    assert(done and outcome == "rejected")
                    assert(ctx.objects.read(function(data)
                        return data.abilities.AHhb.level_count
                    end) == levels)
                    rejected = true
                    game.log("fusion rollback")
                end)
                done = true
            end))
            assert(not done)
            game.log("fusion queued")
        elseif step == 3 then
            assert(done)
            J("RemoveUnit", selection.focus())
            assert(J("IssueImmediateOrderById", barracks, id(rawcode)))
        elseif step > 3 and not trained then
            local g = J("CreateGroup")
            J("GroupEnumUnitsOfPlayer", g, player, nil)
            local u = J("FirstOfGroup", g)
            while u and J("GetUnitTypeId", u) ~= id(rawcode) do
                J("GroupRemoveUnit", g, u)
                u = J("FirstOfGroup", g)
            end
            J("DestroyGroup", g)
            assert(step < 30, "training timeout")
            if not u then return end
            assert(rejected)
            local damage = ctx.objects.read(function(data)
                return data.units.hrif.attacks[1].base_damage + data.units.hfoo.attacks[1].base_damage
            end)
            assert(u.attack.weapons[1].base_damage == damage)
            assert(J("GetUnitName", u) == "Iron Ranger")
            game.log("fusion trained " .. damage)
            trained = true
            game.log("fusion complete")
        end
    end)
    return spec
end
