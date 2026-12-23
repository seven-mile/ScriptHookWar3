return function(ctx)
    local crest = require("identity").crest
    return {
        schema = 1,
        on_create = function() game.log("ready " .. crest) end,
        on_restore = function() game.log("restored " .. crest) end,
    }
end
