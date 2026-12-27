-- Run with the declarations from fixture.j in a local JASS test map.
return function()
    local globals = jass.vm.globals
    local result = assert(globals.udg_VMResult)
    local list = assert(globals.udg_VMList)
    local elements = list.value
    return {
        schema = 1,
        on_create = function()
            assert(not globals.udg_VMResultMissing and not globals["udg_VMResult\0"])
            local seen, count = {}, 0
            for name, var in pairs(globals) do
                assert(var.name == name and globals[name].type == var.type and not seen[name])
                seen[name], count = true, count + 1
            end
            assert(seen.udg_VMResult and seen.udg_VMList)
            assert(globals.udg_VMInteger.value == 19088743)
            assert(globals.udg_VMFlag.value == true and globals.udg_VMReal.value == 37.125)
            assert(globals.udg_VMText.value == "SHW3PrivateProbe")
            assert(list.is_array and list.type == "integer" and elements[3] == 71)
            assert(elements[-1] == nil and elements[4294967299] == nil)
            assert(not result.is_array and result.type == "integer" and result.value == 0)
            jass.call("ExecuteFunc", "VMResearchObserve")
            assert(result.value == 19088814)
            game.log("JASS globals pass " .. count)
        end,
    }
end
