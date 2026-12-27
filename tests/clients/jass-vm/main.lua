-- Run with the declarations from fixture.j in a local JASS test map.
local function signatures()
    local functions = jass.vm.functions
    local seen, count, parameters = {}, 0, 0
    for name, fn in pairs(functions) do
        assert(name == fn.name and not seen[name] and functions[name].returns == fn.returns)
        assert(fn.returns and fn.parameters, name)
        seen[name], count, parameters = true, count + 1, parameters + #fn.parameters
    end
    assert(seen.VMResearchObserve and not functions.VMResearchMissing)
    assert(functions.VMResearchObserve.returns == "nothing" and #functions.VMResearchObserve.parameters == 0)
    local typed = assert(functions.VMResearchTyped)
    assert(typed.returns == "handle")
    assert(table.concat(typed.parameters, ",") == "handle,handle,boolean,real,string")
    local sum = assert(functions.VMResearchSum)
    assert(sum.returns == "integer" and table.concat(sum.parameters, ",") == "integer,integer")
    sum.parameters[1] = "changed"
    assert(sum.parameters[1] == "integer")
    game.log("JASS functions pass " .. count .. " " .. parameters)
end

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
            local r = globals.udg_RealArray.value
            local t = globals.udg_TextArray.value
            local b = globals.udg_FlagArray.value
            assert(globals.udg_Negative.value == -72 and globals.udg_NullUnit.value == nil)
            assert(r[18] == 0.125 and t[18] == "initial" and b[18] == false)
            assert(t[0] == nil)
            assert(elements[1024] == nil and globals.udg_EmptyArray.value[8191] == nil)
            jass.call("ExecuteFunc", "VMResearchObserve")
            assert(elements[1024] == -991 and r[18] == -1.25 and t[18] == "changed" and b[18])
            assert(result.value == 19088814)
            game.log("JASS globals pass " .. count)
            signatures()
        end,
    }
end
