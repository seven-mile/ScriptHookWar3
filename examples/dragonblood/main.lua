-- Example reward, issued once when starting a new single-player game.
return function(ctx)
    local player = ctx.game.player(0)
    return {
        schema = 1,
        fields = {dragon = 1},
        on_create = function()
            ctx.objects.edit(function(data)
                local tech = data.upgrades.Rhme:clone()
                tech.level_count = 1
                tech.levels[1].name = "Dragonblood"
                tech.effects[1].base = 7
                data.units.hfoo.upgrades:append(tech)
                data.units.hkni.upgrades:append(tech)
                return tech.id
            end, function(status, id)
                assert(status == "applied", status)
                state.dragon = string.unpack(">I4", id)
                jass.call("SetPlayerTechResearched", player, state.dragon, 1)
                game.log("Dragonblood " .. id)
            end)
        end,
    }
end
