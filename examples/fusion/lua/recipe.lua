-- Combine two unit types. The rifleman supplies the model and weapon.
return function(data)
    local rifle, foot = data.units.hrif, data.units.hfoo
    local ranger = rifle:clone()
    ranger.name = "Iron Ranger"
    ranger.life.max = rifle.life.max + foot.life.max
    ranger.attacks[1].base_damage =
        rifle.attacks[1].base_damage + foot.attacks[1].base_damage
    ranger.abilities:append(data.abilities.Adef)

    ranger.ubld = 3
    ranger.ubpx, ranger.ubpy = 3, 0
    data.units.hbar.trains:append(ranger)
    return ranger.id
end
