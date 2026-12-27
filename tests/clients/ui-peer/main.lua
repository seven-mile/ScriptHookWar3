return function()
    local frames, calls = 0, 0
    return {
        schema = 1,
        on_frame = function()
            frames = frames + 1
            if frames == 25 then
                assert(calls == 5)
                game.log("peer still updating")
            end
        end,
        on_ui = function()
            calls = calls + 1
            ui.window("Inspector", function()
                ui.id(1, function()
                    ui.button("Select")
                    if calls == 5 then error("expected UI error", 0) end
                end)
            end)
        end,
    }
end
