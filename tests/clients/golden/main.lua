-- Offline fixture. The driver handles requests after the Lua frame returns.
local J = jass.call
local function id(s) return (string.unpack(">I4", s)) end
return function(ctx)
    local p, enemy = J("Player", 0), J("Player", 1)
    local heroId = id("HZ01")
    local altar, hero, target, barracks
    local save = [[Save\shw3-six.w3z]]
    local restored, requested = false, false
    local phase, tick = 1, 0
    local function create(key, x)
        return assert(J("CreateUnit", p, id(key), x, 0, 0))
    end
    local function trained(typeId)
        local g = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", g, p, nil)
        local u = J("FirstOfGroup", g)
        while u and J("GetUnitTypeId", u) ~= typeId do
            J("GroupRemoveUnit", g, u)
            u = J("FirstOfGroup", g)
        end
        J("DestroyGroup", g)
        return u
    end
    ctx.session.every(0.25, function()
        if not control and not requested then
            requested = true
            if restored then
                game.log("golden cold")
            else
                assert(J("GetObjectName", heroId) ~= "Golden Archimonde")
                assert(J("GetObjectName", id("AZ01")) ~= "Dominion")
                altar = create("halt", 500)
                game.log("golden cached")
            end
            state.request = 2
            return
        end
        if restored then
            restored = false
            local u = create("HZ01", 0)
            assert(u.attack.weapons[1].dice == 60)
            assert(J("GetObjectName", id("AZ01")) == "Dominion")
            game.log("golden restored")
            game.log("golden complete")
            tick = -10000
            return
        end
        tick = tick + 1
        if tick == 1 then
            if phase == 1 then
                J("SetGameSpeed", J("ConvertGameSpeed", 4))
                J("FogEnable", false)
                J("FogMaskEnable", false)
                create("hcas", -650)
                create("hkee", -1000)
            end
            for _, k in ipairs({1,2,4}) do
                J("SetPlayerState", p, J("ConvertPlayerState", k), k == 4 and 95 or 5000)
            end
            for _, k in ipairs({heroId, id("HERO"), id("Hmkg")}) do J("SetPlayerTechMaxAllowed", p, k, 12) end
            local probe = create("halt", 980)
            local listed = J("IssueImmediateOrderById", probe, id("Hmkg"))
            game.log("mountain king " .. tostring(listed))
            J("RemoveUnit", probe)
            if phase == 1 then
                barracks = create("hZ02", -1500)
                assert(J("IssueImmediateOrderById", barracks, id("hZ03")))
            end
            altar = altar or create("halt", 500)
            local ok = J("IssueImmediateOrderById", altar, heroId)
            game.log("train " .. tostring(ok))
            assert(ok)
        elseif tick > 1 and not hero then
            hero = trained(heroId)
            assert(tick < 48, "training timeout")
            if not hero then return end
            local a = assert(hero.attack.weapons[1])
            local base = a.base_damage
            J("SetHeroLevel", hero, 2, false)
            game.log(string.format("panel %d %d %d %d %d %d", base, a.dice, a.sides,
                J("GetHeroStr", hero, false), J("GetHeroAgi", hero, false), J("GetHeroInt", hero, false)))
            J("SetHeroLevel", hero, 6, false)
            J("SelectHeroSkill", hero, id("AZ01"))
            game.log(string.format("names %s / %s", J("GetObjectName", heroId), J("GetObjectName", id("AZ01"))))
            assert(J("GetUnitAbilityLevel", hero, id("AZ01")) == 1)
            local x, y = J("GetUnitX", hero), J("GetUnitY", hero)
            J("SetUnitAcquireRange", hero, 0)
            J("SetUnitMoveSpeed", hero, 0)
            target = assert(J("CreateUnit", enemy, id("hfoo"), x + 1500, y, 180))
            J("PauseUnit", target, true)
            J("SetUnitInvulnerable", target, true)
            assert(J("IssueTargetOrder", hero, "charm", target))
            tick = 50
        elseif tick == 54 then
            local far = J("GetOwningPlayer", target) == p
            game.log("charm far " .. tostring(far))
            if not far then
                J("SetUnitX", target, J("GetUnitX", hero) + 350)
                J("SetUnitY", target, J("GetUnitY", hero))
                J("IssueTargetOrder", hero, "charm", target)
            end
        elseif tick == 60 then
            assert(J("GetOwningPlayer", target) == p, "charm failed")
            game.log("charm complete")
            for _, u in ipairs({target, hero, altar}) do J("RemoveUnit", u) end
            if barracks then
                local recruit = assert(trained(id("hZ03")))
                assert(J("GetUnitName", recruit) == "Golden Squire")
                assert(J("GetUnitAbilityLevel", recruit, id("AZ02")) == 1)
                game.log("golden batch")
                J("RemoveUnit", recruit)
                J("RemoveUnit", barracks)
                barracks = nil
            end
            hero, altar = nil, nil
            if phase == 3 then
                tick = -10000
                assert(J("SaveGameExists", save))
                J("LoadGame", save, false)
                return
            end
            if control then
                game.log("golden complete")
                tick = -10000
                return
            end
            state.request = phase == 1 and 1 or -1
            tick, phase = -2, phase + 1
        end
    end)
    return {
        schema = 1, fields = {request = 1},
        on_create = function()
            if control then return end
            assert(not J("SaveGameExists", save))
            local t = J("CreateTrigger")
            assert(J("TriggerAddAction", t, jass.code("save")))
            J("TriggerExecute", t)
        end,
        on_restore = function() restored = true end,
        actions = {save = function() J("SaveGame", save) end},
    }
end
