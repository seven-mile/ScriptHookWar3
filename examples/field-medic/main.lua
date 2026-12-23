-- Select one wounded unit you own to heal it by 25 HP per simulation second.
local J = jass.call
return function(ctx)
    ctx.session.every(1, function()
        local u = war3.selected_unit()
        if not u or not u.resolved or J("GetOwningPlayer", u) ~= J("GetLocalPlayer") then return end
        local hp = u.life
        if hp > 0.405 and hp < u.max_life then
            u.life = math.min(hp + 25, u.max_life)
        end
    end)
    return {schema = 1}
end
