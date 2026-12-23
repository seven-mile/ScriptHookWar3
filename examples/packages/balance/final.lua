-- Balance all midsize human troops after content packs finish.
for _, unit in pairs(data.units) do
    local hp = unit.life.max
    if unit.race == "human" and unit.isbldg == false and hp and hp >= 600 and hp <= 800 then
        unit.life.max = hp * 2
    end
end
