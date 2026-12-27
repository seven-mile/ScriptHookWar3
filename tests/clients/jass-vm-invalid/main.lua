-- Each expected error ends this mod. Run one case per copy of the package.
local case = "write"
return function()
    local globals = jass.vm.globals
    local scalar = assert(globals.udg_VMInteger)
    local list = assert(globals.udg_VMList).value
    local fn = assert(jass.vm.functions.VMResearchObserve)
    local cases = {
        write = function() scalar.value = 100 end,
        element = function() list[3] = 101 end,
        index = function() return list[3.5] end,
        signature = function() fn.returns = "integer" end,
        teardown = function() return scalar.value end,
    }
    local function invalid()
        game.log("JASS invalid " .. case)
        cases[case]()
        error("unexpected success")
    end
    if case == "teardown" then return {schema = 1, on_end = invalid} end
    return {schema = 1, on_create = invalid}
end
