-- Replace examples/dragonblood/main.lua on a disposable melee map.
local J = jass.call
local save = [[Save\shw3-dragon.w3z]]
local function raw(id) return (string.unpack(">I4", id)) end
local function log(s) game.log("dragon " .. s) end
return function(ctx)
    local p, q, r = ctx.game.player(0), ctx.game.player(1), ctx.game.player(2)
    local step, old
    local function spawn(player)
        return assert(J("CreateUnit", player, raw("hfoo"), 0, 0, 0))
    end
    local function dice(u) return u.attack.weapons[1].dice end
    local function count(player, id) return J("GetPlayerTechCount", player, id, true) end
    local function grant(player, id)
        local key = string.pack(">I4", id)
        local t = assert(player.upgrades[key])
        local seen = {[t] = true}
        assert(t.type_id == key and t.player == player and t.level == 0)
        assert(t:add_level(1) and t.level == 1)
        assert(seen[player.upgrades[key]])
        assert(count(player, id) == 1)
    end
    local function inspect()
        local id = string.pack(">I4", state.dragon)
        ctx.objects.read(function(data)
            local tech = assert(data.upgrades[id])
            local research = assert(p.upgrades[id])
            assert(tech == data.upgrades[research])
            assert(tech.levels[1].name == "Dragonblood" and tech.effects[1].base == 7)
            local slots = data.upgrades.RZ02.effects
            assert(slots[1].kind == "rtma" and slots[2].kind == "rtma")
            assert(slots[1].code == data.units.hfoo and slots[2].code == data.units.hrif)
            local list = data.units.hfoo.upgrades
            assert(list[#list] == tech)
        end)
        assert(J("GetObjectName", state.dragon) == "Dragonblood")
        log("name " .. id .. " " .. tostring(J("GetObjectName", state.dragon)))
    end
    ctx.session.every(0.3, function()
        if step == 1 then
            ctx.objects.read(function(data)
                assert(data.upgrades.Rhar.effects[1].kind == "rarm")
                assert(data.upgrades.RZ01.levels[2].name == "Runic Metallurgy 2")
            end)
            assert(p.upgrades.hfoo == nil)
            local test = q.upgrades.Rhar
            assert(test ~= p.upgrades.Rhar and test == J("Player", 1).upgrades.Rhar)
            test.max_allowed = 0
            assert(test.max_allowed == 0 and not test:set_level(1))
            test.max_allowed = 3
            assert(test:set_level(2) and test.level == 2 and p.upgrades.Rhar.level == 0)
            local down = test:set_level(1)
            assert(test.level == (down and 1 or 2))
            log("downgrade " .. tostring(down))
            old = spawn(p)
            assert(dice(old) == 1)
            grant(p, raw("RZ01"))
            log("runes " .. dice(old) .. " " .. tostring(J("GetObjectName", raw("RZ01"))))
            assert(dice(old) == 4 and J("GetObjectName", raw("RZ01")) == "Runic Metallurgy 1")
            log("before " .. tostring(J("GetObjectName", raw("R000"))))
            step = nil
            ctx.objects.edit(function(data)
                -- Rhrt is absent in some rulesets. Give this fixture its own two targets.
                local slots = data.upgrades.Rhme:clone("RZ02").effects
                slots[1] = {kind="rtma", base=1, code=data.units.hfoo}
                slots[2] = {kind="rtma", base=-1, code=data.units.hrif}
                local t = data.upgrades.Rhme:clone()
                t.levels[1].name = "Dragonblood"
                t.effects[1].base = 7
                data.units.hfoo.upgrades:append(t)
                assert(p.upgrades[t.id] == nil)
                return t.id
            end, function(status, id)
                assert(status == "applied", status)
                state.dragon = raw(id)
                step = 2
            end)
        elseif step == 2 then
            inspect()
            grant(p, state.dragon)
            log("new " .. dice(old) .. " " .. dice(spawn(p)))
            assert(dice(old) == 11 and dice(spawn(p)) == 11)
            step = 3
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("save"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        elseif step == 3 and J("SaveGameExists", save) then
            step = nil
            ctx.objects.edit(function(data)
                local tech = data.upgrades[string.pack(">I4", state.dragon)]
                tech.effects[1].base = 13
                tech.levels[1].name = "Elder Dragon"
            end, function(status)
                assert(status == "applied", status)
                step = 4
            end)
        elseif step == 4 then
            grant(q, state.dragon)
            log("update " .. dice(spawn(p)) .. " " .. dice(spawn(q)) .. " " ..
                tostring(J("GetObjectName", state.dragon)))
            assert(J("GetObjectName", state.dragon) == "Elder Dragon")
            assert(dice(spawn(p)) == 11 and dice(spawn(q)) == 14)
            step = nil
            J("LoadGame", save, false)
        elseif step == 5 then
            assert(count(q, state.dragon) == 0)
            grant(r, state.dragon)
            assert(dice(spawn(p)) == 11 and dice(spawn(r)) == 8)
            step = nil
            log("complete")
        end
    end)
    return {
        schema = 1, fields = {dragon = 1},
        on_create = function()
            if J("SaveGameExists", save) then
                log("cold")
                J("LoadGame", save, false)
                return
            end
            game.on_loaded("restore")
            step = 1
        end,
        actions = {
            save = function() J("SaveGame", save) end,
            restore = function()
                log("early")
                inspect()
                assert(count(p, state.dragon) == 1 and p.upgrades[string.pack(">I4", state.dragon)].level == 1)
                step = 5
            end,
        },
    }
end
