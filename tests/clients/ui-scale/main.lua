-- Run alongside Studio on a disposable melee map. The first button should
-- respond at its visible location, including at fractional UI scales.
return function()
    local frame, hits, name = 0, 0
    local function draw()
        if ui.button("Hit / 点击") then hits = hits + 1 end
        ui.text("Hits " .. hits)
        if name then ui.text(name) end
        if frame >= 30 then
            -- Exercise atlas growth after the first frame.
            for row = 1, 12 do
                local chars = {}
                for i = 1, 24 do chars[i] = utf8.char(0x4e00 + row * 24 + i) end
                ui.text(table.concat(chars))
            end
        end
    end
    return {
        schema = 1,
        on_ui = function()
            frame = frame + 1
            if frame == 10 then
                name = jass.call("GetObjectName", (string.unpack(">I4", "hZ88")))
                assert(name == "龙骑士測試")
            end
            ui.window("Scale check", draw, {x=24, y=2, width=456, height=390})
            if frame == 90 then game.log("scale check complete") end
        end,
    }
end
