local J = jass.call
return function(ctx)
    local p = assert(J("GetLocalPlayer"))
    assert(rawequal(ctx.game.player(p:id()), p))
    assert(J("ConvertPlayerColor", 0) ~= J("ConvertAttackType", 0))
    assert(p:is_valid() and p:is_a("agent") and not p:is_a("widget"))
    local color = J("ConvertPlayerColor", 0)
    assert(color:is_a("handle") and not color:is_a("agent"))
    local movement
    local step, keys, ids = 0, {}, {}
    local hero, unit, item, tree
    local function fresh(obj)
        assert(obj and not keys[obj])
        keys[obj] = true
        if jass.signature("GetHandleId") then
            local id = J("GetHandleId", obj)
            if ids[id] then assert(not rawequal(ids[id], obj)) end
            ids[id] = obj
        end
        return obj
    end
    ctx.session.every(0.1, function()
        step = step + 1
        if step <= 10 then
            J("DestroyTimer", fresh(J("CreateTimer")))
            J("DestroyGroup", fresh(J("CreateGroup")))
            J("DestroyTrigger", fresh(J("CreateTrigger")))
            J("RemoveLocation", fresh(J("Location", 0, 0)))
            J("RemoveRect", fresh(J("Rect", 0, 0, 5, 5)))
            J("DestroyForce", fresh(J("CreateForce")))
        end
        if step == 4 then
            hero = fresh(J("CreateUnit", p, 0x4870616c, 0, -600, 0))
            unit = fresh(J("CreateUnit", J("Player", 1), 0x68666f6f, 300, -600, 0))
            item = fresh(J("CreateItem", 0x72617436, -300, -600))
            tree = fresh(J("CreateDestructable", 0x4c546c74, 0, -900, 0, 1, 0))
            movement = assert(hero.movement)
            assert(rawequal(movement.unit, hero) and movement.speed == J("GetUnitMoveSpeed", hero))
            keys[movement] = true
            J("SetUnitMoveSpeed", hero, 312)
            assert(movement.base_speed == 312 and movement.speed == 312)
            J("ClearSelection")
            J("SelectUnit", hero, true)
            local g = fresh(J("CreateGroup"))
            J("GroupAddUnit", g, hero)
            assert(rawequal(J("FirstOfGroup", g), hero))
            if jass.signature("InitHashtable") then
                local h = fresh(J("InitHashtable"))
                for i, obj in ipairs({unit, item, tree}) do
                    assert(J("SaveAgentHandle", h, i, 0, obj))
                    assert(rawequal(J("LoadWidgetHandle", h, i, 0), obj))
                end
                assert(J("SaveAgentHandle", h, 4, 0, g))
                assert(rawequal(J("LoadGroupHandle", h, 4, 0), g))
            end
        elseif step == 7 then
            assert(J("IssueTargetOrder", hero, "attack", unit))
        elseif step == 11 then
            local s = selection.snapshot()
            assert(rawequal(s.focus, hero) and keys[selection.focus()])
            assert(keys[s.focus.movement] and rawequal(s.focus.movement, movement))
            assert(movement.base_speed == 312)
            assert(rawequal(s.units[1], s.subgroups[s.active][1]))
            assert(J("IssueTargetOrder", hero, "smart", item))
        elseif step == 15 then
            local worker = fresh(J("CreateUnit", p, 0x68706561, 0, -800, 0))
            assert(J("IssueTargetOrder", worker, "harvest", tree))
        elseif step == 20 then
            game.log("driver complete")
        end
    end)
    return {schema = 1}
end
