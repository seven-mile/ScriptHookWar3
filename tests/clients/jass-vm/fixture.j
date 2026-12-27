// Merge these declarations into the map globals. In main, before
// InitGlobals(), initialize the arrays:
// set udg_VMList[3] = 71
// set udg_FlagArray[18] = false
// set udg_TextArray[18] = "initial"
// set udg_RealArray[18] = 0.125
globals
    integer udg_VMInteger = 19088743
    integer udg_VMResult = 0
    integer array udg_VMList
    integer udg_Negative = -72
    real array udg_RealArray
    string array udg_TextArray
    boolean array udg_FlagArray
    integer array udg_EmptyArray
    unit udg_NullUnit = null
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
    set udg_VMList[1024] = -991
    set udg_FlagArray[18] = true
    set udg_TextArray[18] = "changed"
    set udg_RealArray[18] = -1.25
    set udg_VMResult = VMResearchSum(udg_VMInteger,udg_VMList[3])
endfunction
