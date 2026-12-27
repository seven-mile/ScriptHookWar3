-- Start with an unused save name. Run twice for in-place and cold loads.
local J = jass.call
local save = [[Save\SHW3Sockets.w3z]]
local function id(s) return (string.unpack(">I4", s)) end
local function hit(u) return u.attack.weapons[1].bonus_damage end
local function value(g) return g.definition.levels[1].Iatt end
local function equip(u, i) assert(J("UnitAddItem", u, i)) end
local function drop(u, i)
    J("UnitRemoveItem", u, i)
    assert(hit(u) == 0)
end
local function socket(i, n)
    return assert(i:add_grant("AIt6", function(d)
        d.levels[1].Iatt = n
        assert(d.levels[1].Iatt == n)
    end))
end

return function(ctx)
    local p = J("GetLocalPlayer")
    local u, v, x, y, first, middle, last, eye, phase
    local function hero(n)
        local a = J("CreateUnit", p, id("Hpal"), (n - 6000) * 300, 0, 0)
        J("SetUnitUserData", a, n)
        J("SetUnitInvulnerable", a, true)
        return a
    end
    local function begin()
        local w = hero(6003)
        w:ability("AInv").definition.levels[1].can_use = false
        local locked = J("CreateItem", id("rat6"), 0, 0)
        equip(w, locked)
        local forced = assert(locked:add_grant("AIt6"))
        assert(not forced.ability and hit(w) == 0)
        assert(forced:regrant() and hit(w) == 6)
        drop(w, locked)
        game.log("gem permissions")

        u, v = hero(6001), hero(6002)
        x = J("CreateItem", id("crys"), 0, 0)
        y = J("CreateItem", id("rat6"), 0, 0)
        J("SetItemUserData", y, 101)
        x.grants[1].definition.levels[1].cooldown = 32
        first, middle = socket(x, 13), socket(x, 17)
        assert(not first:regrant())
        equip(u, x)
        eye = x.grants[1].ability
        last = socket(x, 29)
        socket(y, 37)
        assert(y:add_grant("AIx2"))
        assert(hit(u) == 59)
        J("UnitUseItemPoint", u, x, 0, 0)
        phase = "forge"
    end

    local function forge()
        local a, b, c = first.ability, middle.ability, last.ability
        middle.definition.levels[1].Iatt = 41
        assert(hit(u) == 59 and middle:regrant())
        assert(hit(u) == 83 and first.ability == a and middle.ability ~= b and last.ability == c)
        assert(middle:remove() and not middle:is_valid())
        assert(hit(u) == 42 and last.index == 3 and last.ability == c and c.grant == last)
        assert(eye == x.grants[1].ability and eye.cooldown_remaining > 0)
        local replacement = assert(x:add_grant("AIt6"))
        assert(replacement ~= middle and value(replacement) == 6)
        replacement.definition.levels[1].Iatt = 53
        assert(hit(u) == 48)
        game.log("gem forge")
        phase = "wait"
        local t = J("CreateTrigger")
        J("TriggerAddAction", t, jass.code("save"))
        J("TriggerExecute", t)
        J("DestroyTrigger", t)
    end

    local function restore()
        local group = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", group, p, nil)
        while J("FirstOfGroup", group) do
            local a = J("FirstOfGroup", group)
            local n = J("GetUnitUserData", a)
            if n == 6001 then u = a elseif n == 6002 then v = a end
            J("GroupRemoveUnit", group, a)
        end
        J("DestroyGroup", group)
        J("EnumItemsInRect", J("GetWorldBounds"), nil, jass.code(function()
            local i = J("GetEnumItem")
            if J("GetItemUserData", i) == 101 then y = i end
        end))
        x = u.inventory[1]
        assert(#x.grants == 4 and #y.grants == 3)
        game.log("gem restore")
        phase = "after"
    end

    local function after()
        assert(hit(u) == 48 and value(x.grants[4]) == 53 and value(y.grants[2]) == 37)
        equip(v, y)
        assert(hit(v) == 43 and v.hero.strength.bonus == 2)
        assert(x.grants[2]:remove() and hit(u) == 35)
        drop(u, x)
        drop(v, y)
        equip(v, x)
        equip(u, y)
        assert(hit(v) == 82 and hit(u) == 43)
        for j = 1, 12 do
            local q = socket(x, 11 + j)
            assert(hit(v) == 93 + j)
            assert(q:remove() and hit(v) == 82)
        end
        drop(v, x)
        drop(u, y)
        game.log("gem complete")
        phase = nil
    end

    ctx.session.every(0.65, function()
        if phase == "begin" then begin()
        elseif phase == "forge" then forge()
        elseif phase == "wait" and J("SaveGameExists", save) then
            phase = nil
            assert(x.grants[2]:remove())
            J("LoadGame", save, false)
        elseif phase == "after" then after() end
    end)
    return {
        schema = 1,
        on_create = function()
            if J("SaveGameExists", save) then return J("LoadGame", save, false) end
            game.on_loaded("restore")
            phase = "begin"
        end,
        actions = {restore = restore, save = function() J("SaveGame", save) end},
    }
end
