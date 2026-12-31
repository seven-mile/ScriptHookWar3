return {
    sources = { [[
globals
    integer ChapterProbeStarts = 0
endglobals

function ChapterProbeInit takes nothing returns nothing
    set ChapterProbeStarts = ChapterProbeStarts + 1
endfunction
]] },
    init = "ChapterProbeInit",
}
