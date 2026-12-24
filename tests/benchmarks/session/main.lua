local recipe = require("recipe")
local J = jass.call

return function(ctx)
    local p = J("Player", 0)
    local frame, fused = 0, false
    local function same(data)
        data.units.y000.life.max = 1000
    end
    ctx.session.every(0.25, function() state.ticks = state.ticks + 1 end)
    local function update()
        frame = frame + 1
        if frame <= 50 then
            assert(J("GetPlayerId", p) == 0)
        elseif frame <= 65 then
            ctx.objects.read(function() end)
        elseif frame <= 80 then
            ctx.objects.read(function(data) assert(data.units.y000.id == "y000") end)
        elseif frame <= 100 then
            ctx.objects.read(function(data) assert(data.units.y000.life.max == 1000) end)
        elseif frame <= 115 then
            ctx.objects.edit(same)
        elseif frame <= 130 then
            ctx.objects.edit(function(data) for i=1,6 do same(data) end end)
        elseif frame <= 145 then
            for i=1,6 do ctx.objects.edit(same) end
        elseif frame == 150 then
            ctx.objects.edit(recipe, function(status, id)
                assert(status == "applied")
                local u = assert(J("CreateUnit", p, string.unpack(">I4", id), 0, 0, 0))
                assert(J("GetUnitName", u) == "Iron Ranger")
                J("RemoveUnit", u)
                fused = true
            end)
        elseif frame == 170 then
            assert(fused)
            game.log("audit verified")
        end
    end
    return {schema=1, fields={ticks=1}, on_create=function() state.ticks=0 end, on_frame=update}
end
