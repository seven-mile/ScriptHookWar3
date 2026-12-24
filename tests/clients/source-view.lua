-- Publish one family at a time, then connect the two and refresh a consumer.
local J = jass.call
local function four(s) return (string.unpack(">I4", s)) end

return function(ctx)
    local player = J("Player", 0)
    local unit, spell
    local step = 0
    local edits = {
        function(data)
            local u = data.units.hfoo:clone()
            u.name = "Sentinel One"
            return u.id
        end,
        function(data)
            local a = data.abilities.Adef:clone()
            a.name = "Guard One"
            return a.id
        end,
        function(data)
            data.units[unit].name = "Sentinel Two"
            data.units[unit].abilities = {data.abilities[spell]}
        end,
        function(data)
            data.abilities[spell].name = "Guard Two"
        end,
    }
    ctx.session.every(0.5, function()
        if step <= 0 then return end
        local n = step
        step = 0
        ctx.objects.edit(edits[n], function(status, id)
            assert(status == "applied")
            if n == 1 then unit = id end
            if n == 2 then spell = id end
            local u = assert(J("CreateUnit", player, four(unit), 0, 0, 0))
            assert(J("GetUnitName", u) == (n < 3 and "Sentinel One" or "Sentinel Two"))
            if spell then
                assert(J("GetObjectName", four(spell)) == (n < 4 and "Guard One" or "Guard Two"))
                assert(J("GetUnitAbilityLevel", u, four(spell)) == (n < 3 and 0 or 1))
            end
            J("RemoveUnit", u)
            if n == #edits then game.log("source view complete") else step = n + 1 end
        end)
    end)
    return {schema=1, fields={ready=1}, on_create=function() step = 1 end}
end
