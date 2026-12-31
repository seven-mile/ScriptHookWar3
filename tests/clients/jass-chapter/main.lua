return function()
    local function check(phase)
        assert(jass.vm.functions.ChapterProbeInit)
        assert(jass.vm.globals.ChapterProbeStarts.value == 1)
        game.log("chapter JASS " .. phase)
    end
    return {
        schema = 1,
        on_create = function() check("create") end,
        on_restore = function() check("restore") end,
    }
end
