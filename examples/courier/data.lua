local bag = data.abilities.AInv:clone("AzC1")
bag.level_count = 3
for n = 1, 3 do
    local level = bag.levels[n]
    level.capacity = n * 2
    level.drop_on_death = true
    level.can_use = false
    level.can_pick_up = true
    level.can_drop = true
end
