local dir = root .. "/examples/studio/"
package.path = dir .. "lua/?.lua"
local input, event, output, line, hint
local key = "Shift+Grave"
game = {log = function(text) output = text end}
jass = {fail = failBinding}
ui.window = function() end
ui.shortcut = function(k)
    if k == key then key = nil return true end
end
ui.display_size = function() return 1280, 720 end
ui.modal = function(_, draw) draw() end
ui.child = ui.modal
ui.scroll_to_bottom = function() end
ui.text = function(text) hint = text end
ui.input_text = function(_, text)
    line = text
    local value, action = input or text, event
    input, event = nil, nil
    return value ~= text, value, action
end
local reads = 0
local ctx = {evaluate=evaluate, objects={read=function(fn)
    reads = reads + 1
    return fn({
        units={ids=function() return {"Hpal","hfoo"} end, hfoo={unam="|cffffffff步兵|r", life={max=420}}},
        schema={units={field=function() return {} end}},
    })
end}}
local studio = dofile(dir .. "main.lua")
local console = studio(ctx)
local function submit(line, expected)
    input, output, event = line, nil, "submit"
    console.on_ui()
    assert(output == nil)
    console.on_frame()
    assert(output:find(expected, 1, true), output)
end
submit("x = 40", "> x")
submit("jass.fail()", "binding failed")
submit("x + 2", "REPL 42")
submit("ctx.evaluate == nil and ui == nil", "REPL true")
submit("function bad(", "REPL !")
submit("function bad() x=x+1 error('oops') end", "> function")
submit("bad()", "oops")
submit("x", "REPL 41")
submit("while true do end", "evaluation instruction limit")
submit("table.concat = nil", "> table")
submit("x+1", "REPL 42")
submit("for i=1,100 do print(i) end", "REPL 31")
submit('{z=2,a={1,2},name="你好"}', '{ a = { 1, 2 }, name = "你好", z = 2 }')
submit('t={b=1,a=2}', '> t')
submit('keys(t)', '{ "a", "b" }')
submit('t.self=t', '> t')
submit('t', 'self = <cycle>')
submit('inspect({child=t},1)', 'child = {...}')
submit('print(t)', 'a = 2')
submit('keys(42)', 'keys expects')
submit('big={} for i=1,5000 do big[i]=i end', '> big')
submit('big', '...')
submit('x+1','REPL 42')

submit("nil,42,nil", "nil   42   nil")
submit("data.units.hfoo.life.max", "REPL 420")
input = "data.units.hf"
console.on_ui()
console.on_ui()
assert(reads == 2 and hint == "Tab: hfoo 步兵")
event = "complete"
console.on_ui()
console.on_ui()
assert(line == "data.units.hfoo")
event = "previous"
console.on_ui()
console.on_ui()
assert(line == "data.units.hfoo.life.max")
event = "next"
console.on_ui()
key = "Escape"
console.on_ui()
key = "Shift+Grave"
console.on_ui()
assert(line == "data.units.hfoo")
submit("x", "REPL 41")
console = studio(ctx)
key = "Shift+Grave"
submit("x", "REPL nil")
