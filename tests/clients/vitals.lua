-- Use as main.lua in a copy of examples/first-aid. Single-player only.
local J, treat = jass.call, require("aid")
local save = [[Save\SHW3Vitals.w3z]]
local function near(actual, expected, tolerance)
    assert(math.abs(actual - expected) < (tolerance or 0.01),
        string.format("expected %.3f, got %.3f", expected, actual))
end

local function policies(v, full, low, delta)
    v.current = low
    v.max = full + delta
    near(v.current, low)
    v:add_max(-delta)
    near(v.max, full)
    v:set_max(full + delta, "ratio")
    near(v.current, math.floor(low * (full + delta) / full + 0.5))
    v:set_max(full, "current")
    v.current = low
    v:add_max(delta, "delta")
    near(v.current, low + delta)
    v:add_max(-delta, "delta")
    near(v.current, low)
    v.current = 9999
    near(v.current, full)
    v.max = full - delta
    near(v.current, full - delta)
    v.max = full
    v.current = low
end

return function(ctx)
    local p = J("GetLocalPlayer")
    local step, u, early, late, view = 0
    local function hero(x)
        local h = J("CreateUnit", p, 0x4870616c, x, 0, 0)
        h.life.current, h.mana.current = 200, 90
        return h
    end
    local function restore()
        local g = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", g, p, nil)
        while J("FirstOfGroup", g) do
            local h = J("FirstOfGroup", g)
            if J("GetUnitUserData", h) == 7319 then u = h end
            J("GroupRemoveUnit", g, h)
        end
        J("DestroyGroup", g)
        assert(u and not u.dead)
        near(u.life.max, 850)
        near(u.life.current, state.hp / 100)
        near(u.mana.current, state.mp / 100)
        near(u.life.regeneration, 61.35)
        near(u.mana.regeneration, 30.85)
        step = 30
        game.log("vitals restored")
    end

    ctx.session.every(0.5, function()
        step = step + 1
        if step == 1 then
            game.log("vitals begin")
            local foot = J("CreateUnit", p, 0x68666f6f, 0, -300, 0)
            near(foot.mana.max, 0)
            foot.mana:set_max(100, "ratio")
            near(foot.mana.current, 0)
            foot.mana.current = 25
            near(foot.mana.current, 25)
            foot.mana.max = 0
            near(foot.mana.current, 0)
            u, early, late = hero(0), hero(-300), hero(300)
            J("SetUnitInvulnerable", u, true)  -- isolate the save probe from nearby creeps
            J("SelectUnit", u, true)
            assert(u.life.unit == u and u.mana.unit == u and u.life ~= u.mana)
            near(u.life.current, u.current_life)
            policies(u.life, 650, 201, 100)
            policies(u.mana, 255, 93, 60)
            J("SetUnitInvulnerable", early, true)
            view = early.life
            for _, h in ipairs({early, late}) do
                h.life:add_regeneration(40, 5)
                h.mana:add_regeneration(30, 5)
            end
        elseif step == 2 then
            assert(early.defense.invulnerable and not early.dead)
            near(view.current, 221, 5)
            view.current = 0
            J("KillUnit", late)
            assert(early.dead and late.dead)
        elseif step == 4 then
            assert(early.dead and view.current > 0 and not early:change_type("Hamg"))
            near(late.life.regeneration, 40)
            assert(J("ReviveHero", early, -300, 0, false))
            assert(view == early.life and not early.dead)
            view.current = 200
        elseif step == 6 then
            near(view.current, 241, 6)
            near(view.regeneration, 41.35)
        elseif step == 13 then
            near(view.regeneration, 1.35)
            assert(late.dead)
            near(late.life.regeneration, 0)
            assert(J("ReviveHero", late, 300, 0, false))
            J("SetHeroStr", u, 42, true)
            game.log("vitals immediate rate " .. u.life.regeneration)
        elseif step == 14 then
            near(u.life.regeneration, 2.35)
            J("SetHeroStr", u, 22, true)
        elseif step == 15 then
            near(late.life.regeneration, 1.35)
            J("SetUnitUserData", u, 7319)
            u.life.max = 850
            u.life.current, u.mana.current = 200, 90
            treat(u)
            treat(u)
            near(u.life.current, 400)
            u.mana:add_regeneration(30, 5)
        elseif step == 18 then
            local tr = J("CreateTrigger")
            J("TriggerAddAction", tr, jass.code("save"))
            J("TriggerExecute", tr)
            J("DestroyTrigger", tr)
        elseif step == 19 then
            if not J("SaveGameExists", save) then step = 18; return end
            u.life.max = 500
            u.life.current, u.mana.current = 10, 10
            J("LoadGame", save, false)
        elseif step == 39 then
            near(u.mana.regeneration, 0.85)
            near(u.life.regeneration, 61.35)
        elseif step == 49 then
            near(u.life.regeneration, 1.35)
            near(u.life.current, 850)
            game.log("vitals complete")
        end
    end)
    return {
        schema = 1, fields = {hp = 1, mp = 2},
        on_create = function() game.on_loaded("restore") end,
        actions = {
            restore = restore,
            save = function()
                -- Compare with the actual save instant, independent of frame cadence.
                state.hp = math.floor(u.life.current * 100 + 0.5)
                state.mp = math.floor(u.mana.current * 100 + 0.5)
                assert(state.hp > 40000 and state.mp > 9000)
                J("SaveGame", save)
            end,
        },
    }
end
