local J = jass.call
local squad = {}

function squad.inspect(u)
    local d, a = u.defense, u.attack
    local lines = {string.format("%s   Armor %.1f (%s)",
        J("GetUnitName", u), d.armor, d.armor_type or "?")}
    if d.invulnerable then lines[#lines + 1] = "Invulnerable" end
    if a then
        for i, w in ipairs(a.weapons) do
            if w.enabled then
                lines[#lines + 1] = string.format(
                    "#%d   %d-%d   Bonus %+d   %.2fs   Range %.0f",
                    i, w.min_damage, w.max_damage, w.bonus_damage, w.interval, w.range)
            end
        end
    end
    return table.concat(lines, "|n")
end

-- Repeated promotions stack. Local UI selection is for single-player only.
function squad.promote(player)
    local n = 0
    for _, u in ipairs(selection.subgroup()) do
        local a = u.attack
        if a and (a.weapons[1].enabled or a.weapons[2].enabled)
            and u.life > 0.405 and J("GetOwningPlayer", u) == player then
            a:add_base_damage(10)
            a:add_bonus_damage(5)
            a:add_speed(0.25)
            u.defense:add_armor(3)
            n = n + 1
        end
    end
    return n
end

return squad
