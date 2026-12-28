-- Single-player only. Always act on the current frame's selection and slots.
return function()
    local function draw()
        local u = selection.focus()
        local q = u and u.kind == "unit" and u.queue
        if not q then return ui.text("Select a production building") end
        local entries = q.entries
        ui.text(("%s    %d / %d"):format(u.type_id, #entries, q.capacity))
        if #entries == 0 then return ui.text("Idle") end
        ui.text(("%.0f%%    %.1f / %.1f s left"):format(q.progress * 100, q.remaining, q.duration))
        for i, e in ipairs(entries) do
            local label = ("%d   %s   %s"):format(i, e.kind, e.type_id)
            if e.level then label = label .. "   level " .. e.level end
            if e.hero then label = label .. "   " .. (jass.call("GetHeroProperName", e.hero) or "") end
            ui.text(label)
            if e.kind ~= "unknown" and ui.button("Cancel " .. i) then
                q:cancel(i)
                return -- Synchronous events may have changed every slot.
            end
        end
    end
    return {
        schema = 1,
        on_ui = function()
            ui.window("Production Inspector", draw, {x = 32, y = 80, width = 400, height = 460})
        end,
    }
end
