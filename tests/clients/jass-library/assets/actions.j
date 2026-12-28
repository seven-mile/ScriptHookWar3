function FixtureTick takes nothing returns nothing
    set FixtureEvents = VMResearchSum(FixtureEvents, 1)
endfunction

function FixtureStart takes nothing returns nothing
    local trigger t = CreateTrigger()
    set FixtureStarts = FixtureStarts + 1
    call TriggerRegisterTimerEvent(t, 0.25, true)
    call TriggerAddAction(t, function FixtureTick)
    set t = null
endfunction
