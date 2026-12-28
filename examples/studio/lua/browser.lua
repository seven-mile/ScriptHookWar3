-- Only stable IDs, descriptor copies and plain numbers survive a read.
local families = {"units", "items", "abilities", "upgrades"}
local nameField = {units="unam", items="unam", abilities="anam", upgrades="gnam"}

-- Keep map text out of ImGui IDs. Names may repeat, contain ## or carry color codes.
local function displayName(data, family, id, level)
    local row = data[family][id]
    local field = nameField[family]
    local meta = data.schema[family]:field(field)
    if row and meta and meta.levelled then row = row.levels[math.max(level, 1)] end
    local name = row and meta and row[field]
    if (not name or name == "" or name == "_") and #id == 4 then
        name = jass.call("GetObjectName", (string.unpack(">I4", id)))
    end
    if type(name) ~= "string" or not utf8.len(name) then return "(unnamed)" end
    name = name:gsub("|[cC]%x%x%x%x%x%x%x%x", ""):gsub("|[rR]", ""):gsub("|[nN]", " "):gsub("%c", " ")
    if name == "" or name == "_" or name == "-" then return "(unnamed)" end
    return name
end

local function page(label, current, count, size)
    local pages = math.max(1, math.ceil(count / size))
    current = math.min(current, pages)
    ui.id(label, function()
        if ui.button("<") then current = math.max(1, current - 1) end
        ui.same_line()
        if ui.button(">") then current = math.min(pages, current + 1) end
        ui.same_line()
        if pages == 1 then
            ui.text(label .. "  1 / 1")
        else
            local _, value = ui.drag_int(label .. " / " .. pages, current, 1, 1, pages)
            current = value
        end
    end)
    return current
end

local function numeric(schema, row)
    local fields = {}
    for _, m in ipairs(schema:fields(row)) do
        if (m.type == "int" or m.type == "real" or m.type == "unreal")
            and m.wire and m.id:match("^%w%w%w%w$") and type(row[m.id]) == "number" then
            fields[#fields + 1] = m
        end
    end
    return fields
end

local function at(data, family, id, level)
    local row = data[family][id]
    if not row then return end
    if level == 0 then return row end
    if level <= (row.level_count or 0) then return row.levels[level] end
end

return function(objects)
    local pageNames, namedPage
    local family, ids, index = "units", nil, 1
    local id, level, fields, fieldPage = nil, 0, nil, 1
    local draft, pending, status = {}, false, ""

    local function locked()
        return pending or next(draft) ~= nil
    end

    local function open(kind, code)
        if locked() then
            status = pending and "Publishing..." or "Apply or discard edits first"
            return
        end
        family, id, level, fields, fieldPage = kind, code, 0, nil, 1
        ids, index, status = nil, 1, ""
        namedPage = nil
    end

    local function publish()
        local updates = draft
        pending, status = true, "Publishing..."
        objects.edit(function(data)
            local row = at(data, family, id, level)
            if not row then return false end
            -- Reject the whole draft if another mod changed one of our inputs.
            for key, change in pairs(updates) do
                if row[key] ~= change.before then return false end
            end
            for key, change in pairs(updates) do row[key] = change.value end
            return true
        end, function(result, submitted)
            pending = false
            status = submitted and result or "Source changed. Discard to reload."
            if submitted and result == "applied" then draft = {} end
        end)
    end

    local function browse()
        for i, kind in ipairs(families) do
            if i > 1 then ui.same_line() end
            if ui.button(kind) then open(kind) end
        end
        ui.same_line()
        if ui.button("Refresh") then open(family) end
        if not ids then
            ids = objects.read(function(data) return data[family]:ids() end)
        end
        ui.text(family .. "   /   " .. #ids .. " definitions")
        local perPage = 12
        index = page("Page", index, #ids, perPage)
        local start = (index - 1) * perPage + 1
        local last = math.min(start + perPage - 1, #ids)
        if namedPage ~= index then
            pageNames = objects.read(function(data)
                local names = {}
                for i = start, last do names[i] = displayName(data, family, ids[i], 0) end
                return names
            end)
            namedPage = index
        end
        for i = start, last do
            local code = ids[i]
            if ui.button(code) then
                id, level, fields, fieldPage, status = code, 0, nil, 1, ""
                namedPage = nil
                return
            end
            ui.same_line()
            ui.text(pageNames[i])
        end
    end

    local function properties()
        if not locked() and ui.button("Back") then id, fields = nil, nil return end
        if not locked() then ui.same_line() end
        ui.text(family .. " / " .. id .. "   PUBLIC TYPE")
        if not id:match("^%w%w%w%w$") then
            ui.text("Unsupported ID")
            return
        end
        ui.separator()
        objects.read(function(data)
            local row = data[family][id]
            if not row then ui.text("Unknown type") return end
            if family == "abilities" or family == "upgrades" then
                local count = math.min(255, row.level_count or 0)
                if count > 0 and not locked() then
                    local changed, value = ui.drag_int("Level (0 = base)", level, 1, 0, count)
                    if changed then level, fields, fieldPage = value, nil, 1 end
                else
                    ui.text("Level  " .. level)
                end
            end
            row = at(data, family, id, level)
            if not row then ui.text("Level unavailable") return end
            ui.text(displayName(data, family, id, level))
            if not fields then fields = numeric(data.schema[family], row) end
            if #fields == 0 then ui.text("No numeric fields") return end
            local perPage = 10
            fieldPage = page("Fields", fieldPage, #fields, perPage)
            local first = (fieldPage - 1) * perPage + 1
            for i = first, math.min(first + perPage - 1, #fields) do
                local m = fields[i]
                local key = m.id
                local current = row[key]
                local change = draft[key]
                local label = key .. " " .. (m.field or "")
                if type(current) ~= "number" then
                    ui.text(label .. "   -")
                elseif pending or key == "alev" or key == "glvl" then
                    ui.text(label .. "   " .. current)
                else
                    local drag = m.wire == "int" and ui.drag_int or ui.drag_float
                    local changed, value = drag(label, change and change.value or current)
                    if changed then
                        local before = change and change.before or current
                        draft[key] = value ~= before and {before=before, value=value} or nil
                        status = ""
                    end
                end
            end
        end)
        ui.separator()
        if not pending and next(draft) then
            if ui.button("Apply to type") then publish() end
            ui.same_line()
            if ui.button("Discard") and not pending then draft, status = {}, "" end
        end
        ui.text(status)
    end

    return open, function()
        if id then properties() else browse() end
    end
end
