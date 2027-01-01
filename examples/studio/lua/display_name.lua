local nameField = {units="unam", items="unam", abilities="anam", upgrades="gnam"}

-- Keep map text out of ImGui IDs. Names may repeat, contain ## or carry color codes.
return function(data, family, id, level)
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
