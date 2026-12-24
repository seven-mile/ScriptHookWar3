-- Dense creation, sparse updates, reordered suffix, and stock fallback.
local J = jass.call
local function four(s) return (string.unpack(">I4", s)) end
return function(ctx)
    local player = J("Player", 0)
    local phase = 0
    local function edit(data)
        if phase == 1 then
            for i = 1, 8 do
                local u = data.units.halt:derive("y00" .. i)
                u.name = "Altar " .. i
            end
        elseif phase == 2 then
            data.units.y002.upat = [[PathTextures\4x4Simple.tga]]
            data.units.y002.life.max = 1702
            data.units.y007.life.max = 1707
        elseif phase == 3 then
            data.units.halt:derive("y000")
            data.units.y007.life.max = 1807
        else
            data.units.y002.life.max = 1902
            data.units.halt.life.max = 1900
        end
    end
    local function check(id, hp)
        local u = assert(J("CreateUnit", player, four(id), 0, 0, 0))
        assert(J("GetUnitTypeId", u) == four(id))
        assert(J("GetUnitState", u, J("ConvertUnitState", 1)) == hp)
        J("RemoveUnit", u)
    end
    local pending = false
    ctx.session.every(0.5, function()
        if pending or phase == 0 then return end
        pending = true
        ctx.objects.edit(edit, function(status)
            assert(status == "applied")
            if phase >= 2 then
                check("y002", phase == 4 and 1902 or 1702)
                check("y007", phase >= 3 and 1807 or 1707)
            end
            if phase == 4 then
                check("halt", 1900)
                game.log("rows complete")
                return
            end
            phase = phase + 1
            pending = false
        end)
    end)
    return {schema=1, fields={ready=1}, on_create=function() phase = 1 end}
end
