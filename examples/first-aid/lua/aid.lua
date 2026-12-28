-- Repeated doses stack. War3 owns the duration and the saved effect.
return function(u)
    local life = u.life
    life.current = life.current + 100
    life:add_regeneration(30, 10)
end
