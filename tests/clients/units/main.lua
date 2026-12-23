-- Run in a disposable single-player game. This test changes local selection.
local J = jass.call
local id = 0x685a3833 -- hZ83
local function check(a, damage, dice, sides, cooldown)
    assert(a.base_damage == damage and a.dice == dice and a.sides == sides)
    assert(math.abs(a.cooldown - cooldown) < 0.001)
end

return function(ctx)
    local step, u, peer, target, primary, oldSpeed = 0
    local function spawn(player, x)
        return assert(J("CreateUnit", player, id, x, 0, 0))
    end
    ctx.session.every(0.5, function()
        step = step + 1
        local p = J("GetLocalPlayer")
        if step == 1 then
            u, peer = spawn(p, 0), spawn(p, -300)
            assert(u.resolved and u.type_id == id and u ~= peer)
            assert(u.max_life == 850 and u.life == 850)
            oldSpeed = u.default_move_speed
            assert(oldSpeed > 0 and u.move_speed == oldSpeed)
            primary = u.attacks[1]
            local secondary = u.attacks[2]
            check(primary, 31, 2, 5, 1.25)
            check(secondary, 73, 4, 9, 2.5)
            primary.base_damage = primary.base_damage + 16
            primary.cooldown = 1.75
            check(secondary, 73, 4, 9, 2.5)
            secondary.base_damage = 93
            secondary.cooldown = 2.75
            check(primary, 47, 2, 5, 1.75)
            check(secondary, 93, 4, 9, 2.75)
            u.life, u.move_speed = 450, 320
            assert(u.life == 450 and u.move_speed == 320 and u.default_move_speed == oldSpeed)
            J("ClearSelection")
            J("SelectUnit", u, true)
        elseif step == 2 then
            assert(war3.selected_unit() == u)
            check(primary, 47, 2, 5, 1.75)
            check(u.attacks[2], 93, 4, 9, 2.75)
            check(peer.attacks[1], 31, 2, 5, 1.25)
            check(peer.attacks[2], 73, 4, 9, 2.5)
            assert(peer.life == 850 and peer.move_speed == oldSpeed)
            J("SelectUnit", peer, true)
        elseif step == 3 then
            assert(J("IsUnitSelected", peer, p) and J("IsUnitSelected", u, p))
            assert(war3.selected_unit() == nil)
            J("ClearSelection")
            J("RemoveUnit", peer)
        elseif step == 4 then
            assert(war3.selected_unit() == nil)
            game.log("units selection and isolation OK")
            -- Flying target. Only one slot receives enough damage to kill in one hit.
            target = spawn(J("Player", J("GetPlayerId", p) == 0 and 1 or 0), 200)
            J("PauseUnit", target, true)
            primary.base_damage = 4000
            assert(J("IssueTargetOrder", u, "attack", target))
        elseif step == 10 then
            assert(not target.resolved or target.life < 0.405)
            assert(not peer.resolved)
            game.log("units combat and removal OK")
            J("RemoveUnit", u)
            game.log("units complete")
        end
    end)
    return {schema = 1}
end
