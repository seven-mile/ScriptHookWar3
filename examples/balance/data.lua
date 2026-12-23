-- Tougher human troops. Works on stock and map-defined unit IDs alike.
for _, unit in pairs(data.units) do
    local hp = unit.life.max
    if unit.race == "human" and unit.isbldg == false and hp and hp >= 400 and hp <= 900 then
        unit.life.max = hp * 2
        unit.life.max = unit.life.max + 1
        local attack = unit.attacks[1]
        if attack.base_damage and attack.base_damage > 0 then
            attack.base_damage = attack.base_damage + 3
        end
    end
end
