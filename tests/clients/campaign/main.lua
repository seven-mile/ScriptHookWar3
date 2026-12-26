local J = jass.call
return function(ctx)
    local n = 0
    ctx.session.every(0.5, function()
        n = n + 1
        if n > 3 then return end
        for _, id in ipairs({"hfoo", "hrif", "hpea", "hC01", "hB01", "hM01"}) do
            local x = J("CreateUnit", J("Player", 0), string.unpack(">I4", id), 0, 0, 0)
            if x then
                local w = x.attack.weapons[1]
                game.log(string.format("probe %d %s %s %g %d %d", n, id, J("GetUnitName", x),
                    J("GetUnitState", x, J("ConvertUnitState", 1)), w.base_damage, w.dice))
                J("RemoveUnit", x)
            else
                game.log("absent " .. id)
            end
        end
        if n == 3 then game.log("campaign complete") else state.request = n == 1 and 1 or -1 end
    end)
    return {schema = 1, fields = {request = 1}, on_frame = function() end}
end
