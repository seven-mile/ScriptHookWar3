// Merge these declarations into the map globals. In main, before
// InitGlobals(), set udg_VMList[3] = 71.
globals
    integer udg_VMInteger = 19088743
    integer udg_VMResult = 0
    integer array udg_VMList
    boolean udg_VMFlag = true
    real udg_VMReal = 37.125
    string udg_VMText = "SHW3PrivateProbe"
endglobals

function VMResearchSum takes integer a, integer b returns integer
    return a + b
endfunction

function VMResearchTyped takes unit u, player p, boolean b, real x, string t returns unit
    return u
endfunction

function VMResearchObserve takes nothing returns nothing
    set udg_VMResult = VMResearchSum(udg_VMInteger,udg_VMList[3])
endfunction
