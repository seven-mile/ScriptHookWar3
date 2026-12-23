-- Install the audit folder beside the three example packages. Use a disposable profile.
local J = jass.call
local save = [[Save\shw3-six.w3z]]
return function(ctx)
    local restored, frame, checked = false, false, false
    local function measure(id, hp)
        local unit = assert(J("CreateUnit", J("Player", 0), id, 0, 0, 0))
        local weapon = assert(war3.weapon1(unit))
        local life = math.floor(J("GetWidgetLife", unit) + 0.5)
        game.log(string.format("sample %08x %d %d", id, life, weapon.base_damage))
        assert(life == hp and weapon.base_damage == 25)
        assert(unit.resolved and unit.type_id == id and unit.max_life == hp)
        local attack = unit.attacks[1]
        assert(attack.base_damage == weapon.base_damage)
        war3.set_weapon1_base_damage(unit, 37)
        war3.set_weapon1_cooldown(unit, 1.75)
        local after = assert(war3.weapon1(unit))
        assert(after.base_damage == 37 and math.abs(after.cooldown - 1.75) < 0.001)
        assert(attack.base_damage == after.base_damage and attack.cooldown == after.cooldown)
        attack.base_damage = 40
        assert(war3.weapon1(unit).base_damage == 40)
        J("RemoveUnit", unit)
    end
    ctx.session.every(2, function()
        if checked then return end
        checked = true
        measure(0x685a3731, 1400)
        measure(0x685a3732, 1600)
        assert(state.count == 77)
        if restored then
            game.log("six complete")
        else
            assert(J("SaveGameExists", save))
            game.log("six load")
            J("LoadGame", save, false)
        end
    end)
    return {
        schema = 1,
        fields = {count = 1},
        on_create = function()
            assert(not J("SaveGameExists", save))
            assert(J("I2S", -987654) == "-987654")
            state.count = 42
            game.on_loaded("loaded")
            local t = J("CreateTrigger")
            assert(J("TriggerAddAction", t, jass.code("save")))
            J("TriggerExecute", t)
        end,
        on_restore = function()
            assert(state.count == 42 and not frame)
            restored = true
            game.log("six restored 42")
        end,
        actions = {
            save = function()
                game.log("six save")
                J("SaveGame", save)
            end,
            loaded = function()
                assert(restored and not frame and state.count == 42)
                assert(jass.code("loaded"))
                game.log("six early 42")
            end,
        },
        on_frame = function()
            if frame then return end
            frame = true
            state.count = 77
            game.log("six advanced 77")
        end,
    }
end
