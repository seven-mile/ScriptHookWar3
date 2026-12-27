-- Install in examples/affixes with inventory-data.lua as data.lua.
-- Use a new single-player save name. A second launch tests cold restore.
local J, forge = jass.call, require("forge")
local save = [[Save\SHW3Affixes.w3z]]
local function id(s) return (string.unpack(">I4", s)) end
local function bonus(u) return u.attack.weapons[1].bonus_damage end
local function value(g) return g.definition.levels[1].Iatt end

return function(ctx)
    local p = J("GetLocalPlayer")
    local a, b, blade, claws, phase
    local function hero(n)
        local u = assert(J("CreateUnit", p, id("Hpal"), 240 * n, 0, 0))
        J("SetUnitUserData", u, 8300 + n)
        J("SetUnitInvulnerable", u, true)
        return u
    end
    local function begin()
        a, b = hero(1), hero(2)
        blade = J("CreateItem", id("Ieq1"), 0, 0)
        local grants = blade.grants
        for i, g in ipairs(grants) do
            g.definition:edit(function(d)
                d.levels[1].Iatt = 7 + 12 * i
                assert(d.levels[1].Iatt == 7 + 12 * i)
            end)
        end
        assert(J("UnitAddItem", a, blade) and bonus(a) == 93)
        for i, g in ipairs(grants) do
            assert(g.ability.grant == g and value(g.ability) == 7 + 12 * i)
        end
        assert(forge.upgrade(grants[2]) == 34)
        assert(value(grants[2].ability) == 31 and bonus(a) == 93)
        J("UnitRemoveItem", a, blade)
        assert(bonus(a) == 0 and not grants[2].ability)
        assert(J("UnitAddItem", b, blade) and bonus(b) == 96)
        J("UnitRemoveItem", b, blade)
        assert(bonus(b) == 0)
        game.log("affix transfer")

        claws = J("CreateItem", id("rat6"), 0, 0)
        local other = J("CreateItem", id("rat6"), 0, 0)
        local g = claws.grants[1]
        state.roll = forge.roll(g)
        assert(state.roll >= 8 and state.roll <= 16 and value(other.grants[1]) == 6)
        other.grants[1].definition.levels[1].Iatt = state.roll
        assert(J("UnitAddItem", a, claws) and J("UnitAddItem", b, other))
        assert(bonus(a) == state.roll and bonus(b) == state.roll)
        assert(forge.upgrade(g) == state.roll + 3)
        g.ability.definition.levels[1].Iatt = 39
        assert(value(g) == state.roll + 3 and value(other.grants[1].ability) == state.roll)
        assert(bonus(a) == state.roll)
        game.log("affix rolled " .. state.roll)
        phase = "save"
    end
    local function restore()
        local group = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", group, p, nil)
        while J("FirstOfGroup", group) do
            local u = J("FirstOfGroup", group)
            local tag = J("GetUnitUserData", u)
            if tag == 8301 then a = u elseif tag == 8302 then b = u end
            J("GroupRemoveUnit", group, u)
        end
        J("DestroyGroup", group)
        claws = a.inventory[1]
        local g = claws.grants[1]
        assert(value(g) == state.roll + 3 and value(g.ability) == 39)
        assert(bonus(a) == state.roll and bonus(b) == state.roll)
        game.log("affix restored")
        phase = "after"
    end
    local friend, armor, potion, wait
    local function effects()
        local u = hero(3)
        friend = J("CreateUnit", p, id("hfoo"), J("GetUnitX", u) + 80, J("GetUnitY", u), 0)
        armor = friend.defense.armor
        local function equip(name, field, amount)
            local item = J("CreateItem", id(name), 0, 0)
            item.grants[1].definition.levels[1][field] = amount
            assert(J("UnitAddItem", u, item))
            return item
        end
        equip("cnob", "Istr", 7)
        assert(u.hero.strength.bonus == 7)
        equip("lhst", "Had1", 9)
        potion = equip("phea", "Ihpg", 617)
        u.life.max = 2000
        u.life.current = 100
        J("UnitUseItem", u, potion)
        assert(u.life.current == 717)
        wait, phase = 0, "aura"
    end
    local function after()
        J("EnumItemsInRect", J("GetWorldBounds"), nil, jass.code(function()
            local item = J("GetEnumItem")
            if item.type_id == "Ieq1" then blade = item end
        end))
        assert(blade and value(blade.grants[2]) == 34)
        J("UnitRemoveItem", a, claws)
        assert(bonus(a) == 0)
        assert(J("UnitAddItem", a, claws) and bonus(a) == state.roll + 3)
        local g = claws.grants[1]
        g.definition:reset()
        assert(value(g) == 6 and value(g.ability) == state.roll + 3)
        J("UnitRemoveItem", a, claws)
        assert(J("UnitAddItem", a, claws) and bonus(a) == 6)
        assert(J("UnitAddItem", a, blade) and bonus(a) == 102)
        assert(value(b.inventory[1].grants[1]) == state.roll)
        effects()
    end
    ctx.session.every(0.5, function()
        if phase == "begin" then begin()
        elseif phase == "save" then
            phase = "wait"
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("save"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        elseif phase == "wait" and J("SaveGameExists", save) then
            phase = nil
            blade.grants[2].definition:reset()
            claws.grants[1].definition:reset()
            J("LoadGame", save, false)
        elseif phase == "after" then after()
        elseif phase == "aura" then
            wait = wait + 1
            assert(wait < 12)
            if friend.defense.armor - armor == 9 and not potion:is_valid() then
                phase = nil
                game.log("affix complete")
            end
        end
    end)
    return {
        schema = 1, fields = {roll = 1},
        on_create = function()
            if J("SaveGameExists", save) then return J("LoadGame", save, false) end
            game.on_loaded("restore")
            phase = "begin"
        end,
        actions = {save = function() J("SaveGame", save) end, restore = restore},
    }
end
