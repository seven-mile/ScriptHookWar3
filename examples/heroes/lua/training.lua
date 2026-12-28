local training = {}

function training.awaken(h)
    h.strength:add_base(20)
    h.agility:add_base(15)
    h.intelligence:add_base(10)
end

function training.rebirth(h)
    h.level = 1
    for _, a in ipairs({h.strength, h.agility, h.intelligence}) do
        a:add_base(10)
    end
    local u = h.unit
    u.life.current = u.life.max
    u.mana.current = u.mana.max
end

return training
