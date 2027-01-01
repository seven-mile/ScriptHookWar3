-- Run once on a disposable melee map. No scripted research events.
local J = jass.call
local function raw(id) return (string.unpack(">I4", id)) end
return function(ctx)
    local p = ctx.game.player(0)
    local function order(u, id) return J("IssueImmediateOrderById", u, raw(id)) end
    return {schema = 1, on_create = function()
        for i = 1, 2 do J("SetPlayerState", p, J("ConvertPlayerState", i), 9000) end
        local a = assert(J("CreateUnit", p, raw("hZ43"), 0, 0, 0))
        local b = assert(J("CreateUnit", p, raw("hZ43"), 900, 0, 0))
        assert(p.upgrades.RZ41:set_level(2))
        assert(not order(a, "RZ43"))
        assert(J("CreateUnit", p, raw("hZ41"), -900, 0, 0))
        assert(order(a, "RZ43") and order(a, "RZ44"))
        assert(not order(b, "RZ44"))
        local first, second = p.upgrades.RZ43, p.upgrades.RZ44
        assert(first.pending_count == 1 and second.pending_count == 1)
        assert(first.level == 0 and second.level == 0)
        assert(J("IssueImmediateOrderById", a, 851976)) -- cancel
        assert(first.pending_count + second.pending_count == 1)
        game.log("research queue OK")
    end}
end
