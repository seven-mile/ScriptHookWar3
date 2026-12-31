local displayName = require("display_name")

return function(ctx)
    local lines, pending = {"Shift + ~    Lua / single player"}, nil
    local output = lines[1]
    local function less(a, b)
        local kind = type(a)
        if kind ~= type(b) then return kind < type(b) end
        if kind == "number" or kind == "string" then return a < b end
        return tostring(a) < tostring(b)
    end
    local function keys(t)
        assert(type(t) == "table", "keys expects a Lua table")
        local result = {}
        for k in next, t do result[#result+1] = k end
        table.sort(result, less)
        return result
    end
    -- Automatic formatting runs outside the command hook. Bound traversal
    -- before sorting even when a command returns a very large table.
    local function inspect(value, depth)
        local seen, left = {}, 32
        local function format(v, level)
            if type(v) == "string" then
                local text = string.format("%q", v:sub(1, 128)):gsub("\\\n", "\\n")
                return text .. (#v > 128 and "..." or "")
            end
            if type(v) == "function" then return "<function>" end
            if type(v) ~= "table" then return tostring(v) end
            if seen[v] then return "<cycle>" end
            if level <= 0 or left == 0 then return "{...}" end
            seen[v] = true
            local list, fields, more = {}, {}, false
            for k in next, v do
                if #list == left then more = true break end
                list[#list+1] = k
            end
            table.sort(list, less)
            local array = true
            for i,k in ipairs(list) do
                if left == 0 then more = true break end
                left = left - 1
                local label = ""
                array = array and k == i
                if not array then
                    local name = type(k) == "string" and #k <= 128 and k:match("^[_%a][_%w]*$")
                    label = (name or "[" .. format(k, 0) .. "]") .. " = "
                end
                fields[i] = label .. format(rawget(v, k), level - 1)
            end
            if more then fields[#fields+1] = "..." end
            seen[v] = nil
            if #fields == 0 then return "{}" end
            local text = table.concat(fields, ", ")
            if v == value and #text > 80 then
                return "{\n  " .. table.concat(fields, ",\n  ") .. "\n}"
            end
            return "{ " .. text .. " }"
        end
        return format(value, math.min(depth or 3, 6))
    end
    local remaining = 0
    local function emit(...)
        if remaining == 0 then return end
        remaining = remaining - 1
        local words = {}
        for i = 1, math.min(16, select("#", ...)) do
            local v = select(i, ...)
            local s = type(v) == "table" and inspect(v) or tostring(v)
            words[i] = #s > 2048 and s:sub(1, 2045) .. "..." or s
        end
        if #lines >= 100 then table.remove(lines, 1) end
        lines[#lines+1] = table.concat(words,"   ")
        output = nil
        game.log("REPL " .. lines[#lines])
    end
    local function copy(value)
        if type(value) ~= "table" then return value end
        local out = {}
        for k,v in pairs(value) do out[k] = v end
        return out
    end
    local env = {}
    for key, value in pairs(_G) do
        -- Do not expose the Studio module cache or its persistent state.
        if key ~= "ui" and key ~= "_G" and key ~= "require" and key ~= "state" then
            env[key] = copy(value)
        end
    end
    env.print, env.inspect, env.keys = emit, inspect, keys
    env.ctx = {game=copy(ctx.game), objects=copy(ctx.objects), session=copy(ctx.session)}
    env._G = env
    local draft, hint, suggestion = nil, "", nil
    local function complete(text)
        if text == draft then return end
        draft, hint, suggestion = text, "", nil
        local prefix = text and text:match("^data%.units%.([%w_]*)$")
        if not prefix then return end
        local matches = ctx.objects.read(function(data)
            local result = {}
            for _, id in ipairs(data.units:ids()) do
                if id:sub(1, #prefix) == prefix and id:match("^%a%w%w%w$") then
                    result[#result+1] = id .. " " .. displayName(data, "units", id, 0)
                    if #result == 5 then break end
                end
            end
            return result
        end)
        if #matches == 0 then return end
        suggestion = "data.units." .. matches[1]:sub(1, 4)
        hint = "Tab: " .. table.concat(matches, "   |   ")
    end
    local function run(src)
        remaining = 32
        emit("> " .. src)
        if src:match("^data%.") then
            src = "ctx.objects.read(function(data) return " .. src .. " end)"
        end
        local results = table.pack(ctx.evaluate("return " .. src, env))
        if results[1] == "syntax" then results = table.pack(ctx.evaluate(src, env)) end
        if results[1] ~= "ok" then emit("!", results[2])
        elseif results.n > 1 then emit(table.unpack(results,2,results.n)) end
    end
    return {
        on_frame = function()
            if not pending then return end
            local src = pending
            pending = nil
            run(src)
        end,
        on_ui = function()
            if not output then output = table.concat(lines, "\n") end
            local line, text = ui.console(output, suggestion, hint)
            if line then pending = line end
            complete(text)
            return line ~= nil or text ~= nil
        end,
    }
end
