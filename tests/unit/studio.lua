-- Drive the shipped Lua workflow with synthetic selection and user actions.
-- ui.cpp exercises the real controls separately.
local dir = root .. "/examples/studio/"
package.path = dir .. "lua/?.lua"
local pressed, drag, value
local shown, search = {}, nil
local function noop() end
local function scope(_, draw) draw() end
local function number(label, current)
    if label == drag then drag = nil return true, value end
    return false, current
end
ui = {
    shortcut=noop,
    input_text=function(_, old)
        local text = search or old
        search = nil
        return text ~= old, text
    end,
    window=scope, id=scope, text=function(text) shown[text] = true end, same_line=noop, separator=noop,
    button=function(label)
        if pressed == label then pressed = nil return true end
        return false
    end,
    checkbox=function(_, on) return false, on end,
    drag_float=number, drag_int=number,
}
local u = {kind="unit", type_id="hkni", life={current=415, max=835},
           mana={current=0, max=0}, defense={armor=2}}
local focus = u
selection = {focus=function() return focus end}
jass = {call=function(native, id)
    assert(native == "GetObjectName")
    if string.pack(">I4", id) == "rat6" then return "|cffff0000爪##6|r" end
end}
local complete
local objects = {
    read=function(fn) return access(fn, false) end,
    edit=function(fn, done)
        assert(not complete)
        local accepted = access(fn, true)
        complete = function()
            complete = nil
            done("applied", accepted)
        end
    end,
}
local studio = dofile(dir .. "main.lua")({objects=objects})
local function draw(button, label, input)
    pressed, drag, value = button, label, input
    studio.on_ui()
    assert(not pressed and not drag, "missing control: " .. tostring(pressed or drag))
end
local function hp()
    return objects.read(function(data) return data.units.hkni.uhpm end)
end

draw(nil, "HP", 400)
assert(u.life.current == 400 and hp() == 835)
draw("Browse hkni", "uhpm HP", 850)
assert(hp() == 835 and not complete)
draw("Apply to type")
assert(hp() == 850 and u.life.max == 835)
draw()
complete()
draw(nil, "uhpm HP", 900)
access(function(data) data.units.hkni.uhpm = 885 end, true)
draw("Apply to type")
complete()
assert(hp() == 885)
draw("Discard")
draw("Back")
draw("items")
assert(shown["爪##6"] and shown["(unnamed)"])
shown, search = {}, "爪"
draw()
assert(shown["爪##6"] and not shown["(unnamed)"])
shown, search = {}, "RAT6"
draw()
assert(shown["爪##6"] and not shown["(unnamed)"])
shown, search = {}, "["
draw()
assert(shown["items   /   0 definitions"])
search = ""
draw("rat6")
draw(nil, "ihtp HP", 100)
draw("Apply to type")
complete()
assert(objects.read(function(data) return data.items.rat6.hp end) == 100)
