-- A Claws of Attack grant. The active ability and the next roll are independent.
local forge = {}

function forge.roll(grant)
    local value = jass.call("GetRandomInt", 8, 16)
    grant.definition.levels[1].Iatt = value
    return value
end

function forge.upgrade(grant)
    local level = grant.definition.levels[1]
    level.Iatt = level.Iatt + 3
    return level.Iatt
end

return forge
