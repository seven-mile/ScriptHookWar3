-- In a copy of examples/fusion, replace main.lua with this file and install
-- production-data.lua as data.lua. Run on a disposable melee map with a fresh
-- save name per build. Look for QUEUE complete after automatic save and reload.
local J, recipe = jass.call, require("recipe")
local save = [[Save\shw3-queue.w3z]]
local function raw(id) return (string.unpack(">I4", id)) end
local function log(s) game.log("QUEUE " .. s) end

return function(ctx)
    local p = ctx.game.player(0)
    local tick, lab, altar, first, second, other, restored = 0
    local nested = 0
    local function spawn(id, x, y)
        return assert(J("CreateUnit", p, raw(id), x, y, 0))
    end
    local function issue(u, id)
        assert(J("IssueImmediateOrderById", u, raw(id)))
    end
    local function cancelEvent()
        local u = J("GetTriggerUnit")
        if u == lab and nested == 0 then
            nested = 1
            assert(not lab.queue:cancel(1))
            assert(other.queue:cancel(1))
        elseif u == other and nested == 1 then
            nested = 2
            assert(not lab.queue:cancel(1))
        end
    end
    local function inspect()
        local a, b = altar.queue.entries, lab.queue.entries
        log("snapshot " .. #a .. " " .. #b .. " " .. lab.queue.remaining)
        assert(#a == 2 and a[1].kind == "revive" and a[2].kind == "revive")
        local keys = {[first] = 1, [second] = 2}
        assert(keys[a[1].hero] == 1 and keys[a[2].hero] == 2)
        assert(a[1].type_id == "HQ07" and a[2].type_id == "HQ07")
        assert(#b == 3 and b[1].kind == "research" and b[1].level == 1)
        assert(b[1].type_id == "RQ01" and raw(b[2].type_id) == state.ranger)
        assert(b[2].kind == "train" and b[2].type_id == b[3].type_id)
        assert(math.abs(lab.queue.duration - 12) < 0.1 and math.abs(lab.queue.remaining - 11) < 0.2)
        assert(lab.queue.progress > 0 and lab.queue.progress < 1)
    end
    local function recover()
        local group = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer", group, p, nil)
        while true do
            local u = J("FirstOfGroup", group)
            if not u then break end
            J("GroupRemoveUnit", group, u)
            if u.type_id == "hQ00" then lab = u
            elseif u.type_id == "halt" then altar = u
            elseif u.type_id == "HQ07" then
                if J("GetHeroLevel", u) == 1 then first = u else second = u end
            end
        end
        J("DestroyGroup", group)
        assert(lab and altar and first and second)
        inspect()
        restored = true
        tick = 0
    end
    ctx.session.every(0.5, function()
        if not tick then return end
        tick = tick + 1
        if restored then
            if tick == 1 then
                local old = altar.queue.entries
                assert(altar.queue:cancel(1))
                assert(old[1].hero == first and altar.queue.entries[1].hero == second)
                assert(lab.queue:cancel(1))
                assert(lab.queue.count == 2)
            elseif lab.queue.count == 0 and not second.dead then
                assert(first.dead and altar.queue.count == 0 and lab.queue.progress == 0)
                assert(J("GetPlayerTechCount", p, state.ranger, true) == 2)
                log("complete")
                tick = nil
            end
        elseif tick == 1 then
            for i = 1, 2 do J("SetPlayerState", p, J("ConvertPlayerState", i), 9000) end
            spawn("htow", 750, -500)
            spawn("hhou", 1500, -500)
            spawn("hhou", 2000, -500)
            altar = spawn("halt", -1600, -500)
            first, second = spawn("HQ07", -1100, -400), spawn("HQ07", -1000, -500)
            J("SetHeroLevel", second, 2, false)
            J("KillUnit", first)
            J("KillUnit", second)
            ctx.objects.edit(function(data)
                local id = recipe(data)
                local u = data.units[id]
                u.ureq, u.ufoo = "", 0
                data.units.hQ00.trains:append(u)
                return id
            end, function(status, id)
                assert(status == "applied")
                state.ranger = raw(id)
                lab = spawn("hQ00", -1600, 1500)
                other = spawn("hQ01", -2200, 1300)
                local q = lab.queue
                assert(q == lab.queue and q.unit == lab and q.capacity == 7 and q.count == 0)
                assert(not q:cancel(0) and not q:cancel(1) and not q:cancel(8))
                issue(other, "hfoo")
                issue(lab, "hfoo")
                issue(lab, "RQ01")
                issue(lab, "hfoo")
                issue(lab, id)
                issue(lab, id)
                local before, gold = q.entries, p:gold()
                assert(q:cancel(3))
                log("nested " .. nested .. " gold " .. (p:gold() - gold))
                assert(p:gold() - gold == 270)
                assert(nested == 2 and other.queue.count == 0 and q.count == 4)
                assert(#before == 5 and before[3].type_id == "hfoo" and q.entries[3].type_id == id)
                assert(q:cancel(1) and q.entries[1].kind == "research")
                J("PauseUnit", lab, true)
            end)
        elseif tick == 12 then
            assert(J("IssueTargetOrderById", altar, 0xd0047, first))
            assert(J("IssueTargetOrderById", altar, 0xd0047, second))
            J("PauseUnit", lab, false)
        elseif tick == 14 then
            inspect()
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("save"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        elseif tick >= 16 and J("SaveGameExists", save) then
            assert(altar.queue:cancel(2) and lab.queue:cancel(3))
            log("rollback")
            tick = nil
            J("LoadGame", save, false)
        end
    end)
    return {
        schema = 1, fields = {ranger = 1},
        on_create = function()
            assert(not J("SaveGameExists", save), "choose a fresh queue save name")
            game.on_loaded("restore")
            local t = J("CreateTrigger")
            J("TriggerRegisterPlayerUnitEvent", t, p, J("ConvertPlayerUnitEvent", 33), nil)
            J("TriggerAddAction", t, jass.code("cancel"))
        end,
        actions = {cancel = cancelEvent, restore = recover, save = function() J("SaveGame", save) end},
    }
end
