-- Use on an ordinary single-player JASS map with a fresh session.
return function(ctx)
    local J = jass.call
    local player = ctx.game.player(0)
    local other = ctx.game.player(1)
    local identity = { [player] = 0, [other] = 1 }
    local calls = 0

    local function check()
        assert(identity[J("Player", 0)] == 0 and player:id() == 0 and player:is_valid())
        assert(identity[J("Player", 1)] == 1 and other:id() == 1 and other:is_valid())
        assert(J("StringLength", "hello") == 5 and J("I2S", -987654) == "-987654")
        assert(J("R2I", 3.5) == 3 and J("I2R", 3) == 3)
        assert(J("IsPlayerAlly", player, player))
    end

    ctx.session.every(5, function()
        game.log("session clock " .. math.floor(ctx.session.time()))
    end)
    return {
        schema = 1,
        fields = { hits = 1 },
        on_create = function()
            check()
            game.log("native OK " .. J("GetPlayerName", player))
            local trigger = J("CreateTrigger")
            J("TriggerAddAction", trigger, jass.code(function()
                assert(J("GetTriggeringTrigger") == trigger)
                calls = calls + 1
            end))
            J("TriggerExecute", trigger)
            assert(calls == 1)
            J("DestroyTrigger", trigger)
            game.log("anonymous OK")
            state.hits = 0
            game.every(2, "tick")
            assert(jass.vm.functions.main and jass.vm.globals.bj_MAX_PLAYERS)
            game.log("symbols OK")
        end,
        actions = {
            tick = function()
                check()
                state.hits = state.hits + 1
                assert(state.hits == game.trigger_count())
                if state.hits == 1 or state.hits % 10 == 0 then
                    game.log("named OK " .. state.hits)
                end
            end,
        },
        on_end = function() game.log("session ended") end,
    }
end
