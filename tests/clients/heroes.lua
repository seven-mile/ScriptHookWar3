-- Use as main.lua in a copy of examples/heroes. Single-player only.
local J, training = jass.call, require("training")
local save = [[Save\SHW3Heroes.w3z]]
local function near(a, b)
    assert(math.abs(a - b) < 0.01, string.format("expected %.3f, got %.3f", b, a))
end

local function attr(a, base, bonus, growth)
    near(a.base, base)
    near(a.total, base + bonus)
    near(a.bonus, bonus)
    near(a.growth, growth)
end

local function paladin(u, str, agi, int, bonus)
    local h = u.hero
    assert(h.unit == u and h.strength.unit == u and h.ability == u:ability("AHer"))
    attr(h.strength, str, bonus, 2.7)
    attr(h.agility, agi, bonus, 1.5)
    attr(h.intelligence, int, bonus, 1.8)
    near(u.life.max, 100 + (str + bonus) * 25)
    near(u.mana.max, (int + bonus) * 15)
    near(u.attack.weapons[1].base_damage, str + bonus)
    near(u.attack.speed_multiplier, 1 + (agi + bonus) * 0.02)
    near(u.defense.armor, (agi + bonus) * 0.3)
end

return function(ctx)
    local p = J("GetLocalPlayer")
    local u, step, levels = nil, 0, 0
    local function create(id, x)
        local a = J("CreateUnit", p, id, x, 0, 0)
        J("SetUnitInvulnerable", a, true)
        return a
    end
    local function prepare()
        assert(not create(0x68666f6f, -600).hero)
        local mage, demon = create(0x48616d67, -300), create(0x4564656d, 300)
        for _, v in ipairs({mage, demon}) do
            local a = v == mage and v.hero.intelligence or v.hero.agility
            local w = v.attack.weapons[1]
            local damage = w.base_damage
            a:add_base(4)
            near(w.base_damage, damage + 4)
            near(a.total, w.base_damage)
        end
        u = create(0x4870616c, 0)
        J("SelectUnit", u, true)
        J("SetUnitUserData", u, 7320)
        local h = u.hero
        local t = J("CreateTrigger")
        J("TriggerRegisterPlayerUnitEvent", t, p, J("ConvertPlayerUnitEvent", 41), nil)
        J("TriggerAddAction", t, jass.code("level"))
        paladin(u, 22, 13, 17, 0)
        u.life.current, u.mana.current = 200, 85
        h.strength.base = 26
        h.intelligence:add_base(4)
        near(u.life.current, 300)
        near(u.mana.current, 145)
        h.strength:set_base(22, "ratio")
        h.intelligence:add_base(-4, "ratio")
        near(u.life.current, 260)
        near(u.mana.current, 117)
        h.experience = 555
        assert(h.level == 3 and h.experience == 555)
        h:set_experience(570)
        h:add_experience(10)
        assert(h.experience == 580)
        h:set_level(5, false)
        assert(levels == 2 and h.experience == 1400 and h.skill_points == 5)
        for i = 1, 3 do J("SelectHeroSkill", u, 0x41486862) end
        assert(h.skill_points == 2)
        h.level = 4
        assert(levels == 2 and h.experience == 900 and h.skill_points == 2)
        assert(J("GetUnitAbilityLevel", u, 0x41486862) == 2)
        h.level = 30
        assert(h.level == 10)
        h.level = 1
        assert(h.level == 1 and h.experience == 0 and h.skill_points == 0)
        assert(h:add_skill_points(3) and h:add_skill_points(-2) and h.skill_points == 1)
        paladin(u, 22, 13, 17, 0)
        assert(J("UnitAddItemById", u, 0x636e6f62))
        paladin(u, 22, 13, 17, 2)
        h.level = 5
        paladin(u, 32, 19, 24, 2)
        h.agility.base = 33
        h.strength:add_base(5)
        h.intelligence:set_base(28, "delta")
        paladin(u, 37, 33, 28, 2)
        game.log("heroes prepared")
    end
    local function saved()
        paladin(u, 37, 33, 28, 2)
        assert(u.hero.level == 5 and u.hero.experience == 1400 and u.hero.skill_points == 5)
        near(u.life.regeneration, 2.2)
        near(u.mana.regeneration, 1.5)
    end
    local function restore()
        local g = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", g, p, nil)
        while J("FirstOfGroup", g) do
            local a = J("FirstOfGroup", g)
            if J("GetUnitUserData", a) == 7320 then u = a end
            J("GroupRemoveUnit", g, a)
        end
        J("DestroyGroup", g)
        saved()
        step = 10
        game.log("heroes restored")
    end
    ctx.session.every(0.5, function()
        step = step + 1
        if step == 1 then
            prepare()
        elseif step == 4 then
            saved()
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("save"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        elseif step == 5 then
            if not J("SaveGameExists", save) then step = 4; return end
            J("RemoveItem", J("UnitItemInSlot", u, 0))
            training.rebirth(u.hero)
            paladin(u, 37, 37, 31, 0)
            J("LoadGame", save, false)
        elseif step == 11 then
            saved()
            J("RemoveItem", J("UnitItemInSlot", u, 0))
            paladin(u, 37, 33, 28, 0)
            training.rebirth(u.hero)
            paladin(u, 37, 37, 31, 0)
            training.awaken(u.hero)
            paladin(u, 57, 52, 41, 0)
            game.log("heroes complete")
        end
    end)
    return {
        schema = 1,
        on_create = function() game.on_loaded("restore") end,
        actions = {
            restore = restore,
            save = function() J("SaveGame", save) end,
            level = function() levels = levels + 1 end,
        },
    }
end
