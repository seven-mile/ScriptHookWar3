-- Offline melee map. Install as main.lua in a standalone Session package.
local J = jass.call
local function raw(id) return (string.unpack(">I4", id)) end
local function near(a, b) assert(math.abs(a - b) < 0.01) end

local function sample(label, obj)
    local a = obj.appearance
    local p, r, m = a.position, a.rotation, a.animation
    game.log(string.format("%s %s xyz %.1f %.1f %.1f ypr %.1f %.1f %.1f rate %.3f %.3f",
        label, obj.type_id, p.x, p.y, p.z, r.yaw, r.pitch, r.roll, m.rate, m.effective_rate))
end

local function pose(obj)
    local a = obj.appearance
    local p = a.position
    p.x, p.z = p.x + 50, p.z + 100
    a.position = p
    a.rotation = {yaw = 75, pitch = 25, roll = -45}
    a.animation.rate = 0.625
    near(a.position.z, p.z)
    near(a.rotation.yaw, 75)
    near(a.rotation.pitch, 25)
    near(a.rotation.roll, -45)
    near(a.animation.rate, 0.625)
    sample("pose", obj)
end

return function(ctx)
    local player = J("GetLocalPlayer")
    local u, hero, item, tower, enemy, pinned, hp
    local step = 0
    ctx.session.every(0.5, function()
        step = step + 1
        if step == 1 then
            J("SetCameraPosition", 0, 0)
            u = J("CreateUnit", player, raw("hfoo"), 0, 0, 90)
            tower = J("CreateUnit", player, raw("hgtw"), -600, 0, 0)
            hero = J("CreateUnit", player, raw("Hpal"), -120, -100, 0)
            J("SelectHeroSkill", hero, raw("AHhb"))
            item = J("CreateItem", raw("phea"), 200, 0)
            local anim = item.appearance.animation
            local count = #anim:sequences()
            item.appearance.model = [[units\human\Knight\Knight.mdl]]
            assert(anim == item.appearance.animation and anim.owner == item)
            assert(#anim:sequences() > count)
        elseif step == 2 then
            for _, obj in ipairs({u, item, tower, hero}) do pose(obj) end
            for _, obj in ipairs({u, item}) do
                local anim = obj.appearance.animation
                assert(anim:play(1) and anim:play("attack") and anim:queue("stand"))
                assert(not anim:play(-1) and not anim:queue(99999) and not anim:play("not a sequence"))
            end
            pinned = u.appearance.position.x
        elseif step == 3 then
            sample("later", item)
            J("SetItemPosition", item, 300, 150)
            sample("terrain", item)
            assert(J("IssuePointOrder", u, "move", 600, 0))
        elseif step == 4 then
            sample("moving", u)
            near(u.appearance.position.x, pinned)
            assert(u.appearance:follow() and u.appearance:follow())
            assert(hero.appearance:follow())
            assert(not tower.appearance:follow() and not item.appearance:follow())
        elseif step == 5 then
            sample("following", u)
            assert(math.abs(u.appearance.position.x - pinned) > 20)
            J("IssueImmediateOrder", u, "stop")
            enemy = J("CreateUnit", J("Player", 12), raw("hfoo"), J("GetUnitX", u) + 95, J("GetUnitY", u), 180)
            J("PauseUnit", enemy, true)
            hp = J("GetWidgetLife", enemy)
            assert(J("IssueTargetOrder", u, "attack", enemy))
        elseif step == 6 then
            sample("attacking", u)
        elseif step == 8 then
            assert(J("GetWidgetLife", enemy) < hp)
            J("IssueImmediateOrder", u, "stop")
            J("SetWidgetLife", u, 100)
            J("SetUnitPosition", hero, J("GetUnitX", u) - 120, J("GetUnitY", u))
            assert(J("IssueTargetOrder", hero, "holybolt", u))
        elseif step == 9 then
            sample("casting", hero)
        elseif step == 11 then
            assert(J("GetWidgetLife", u) > 290)
            game.log("appearance complete")
        end
    end)
    return {schema = 1, on_frame = function() end}
end
