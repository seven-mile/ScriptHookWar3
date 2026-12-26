local J = jass.call
local inspector = {}

function inspector.describe(u)
    local rows = {J("GetUnitName", u) .. "    ID / Class    Disabled / Hidden / Permanent"}
    for _, a in ipairs(u:abilities()) do
        rows[#rows + 1] = string.format("%s / %s    %d / %d / %d",
            a.type_id, a.class, a.disable_count, a.hide_count, a.permanence_count)
    end
    return table.concat(rows, "|n")
end

-- Single-player console. Pair the two commands on the same living unit.
function inspector.disarm(u, active)
    local attack = u.attack
    if not attack or u.life <= 0.405 then return false end
    local ability = attack.ability
    if active then return ability:disable() end
    return ability:enable()
end

return inspector
