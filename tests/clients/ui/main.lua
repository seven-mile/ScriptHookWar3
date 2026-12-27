-- Single-player fixture. Start in Plunder Isle or a disposable Booty Bay variant.
local J = jass.call
return function()
    local frames, views = 0, 0
    local target = jass.signature("BlzGetUnitMaxHP") and [[Maps\FrozenThrone\(2)EchoIsles.w3x]]
        or [[Maps\(2)BootyBay.w3m]]
    return {
        schema = 1,
        on_frame = function()
            frames = frames + 1
            if frames == 35 then
                assert(views >= 20)
                game.log("ui complete")
            elseif frames == 80 then
                game.log("ui change level")
                J("ChangeLevel", target, false)
            end
        end,
        on_ui = function()
            assert(frames > views)
            views = views + 1
            ui.window("Inspector", function()
                ui.text("Frame " .. frames)
                for i = 1, 2 do
                    ui.id(i, function()
                        ui.button("Select")
                        local changed, value = ui.checkbox("Enabled", true)
                        assert(not changed and value)
                    end)
                end
            end)
        end,
    }
end
