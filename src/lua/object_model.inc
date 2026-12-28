R"LUA(
-- Descriptors are private to this VM. Public catalog queries return copies.
local refs = {units=0, abilities=1, items=2, upgrades=3}
local families = {units=refs.units, abilities=refs.abilities, items=refs.items, buffs="AbilityBuff",
                  upgrades=refs.upgrades, upgrade_effects="UpgradeEffect", destructables="Destructable", doodads="Doodad"}
local schema = {}

local function copy(t)
    local result = {}
    for k,v in pairs(t) do result[k]=v end
    return result
end
local function load(family)
    if catalog[family] then return catalog[family] end
    local rows = assert(call("schema",family), "missing catalog "..family)
    local names, ids, columns = {}, {}, {}
    for id,m in pairs(rows) do
        ids[#ids+1]=id
        m.levelled=(tonumber(m["repeat"]) or 0)>0
        m.column=tonumber(m.data) or 0
        if m.field then
            local key=m.field:lower()
            if family==refs.abilities and m.column>0 and m.column<=26 then
                local name=key..string.char(96+m.column)
                columns[name]=columns[name] or {ids={},byBase={}}
                table.insert(columns[name].ids,id)
            end
            if names[key]==nil then names[key]=id else names[key]=false end
        end
    end
    table.sort(ids)
    catalog[family]={rows=rows, names=names, ids=ids, columns=columns}
    return catalog[family]
end
-- Domain names deliberately kept separate from the WE storage vocabulary.
local unitAliases={
    upgrades="upgr", researches="ures",
    life={max="uhpm"}, abilities="uabi", hero_abilities="uhab", sells="usei",
    strength={base="ustr",growth="ustp"}, agility={base="uagi",growth="uagp"},
    intelligence={base="uint",growth="uinp"}, model="umdl",
    attacks={{base_damage="ua1b",dice="ua1d",sides="ua1s",cooldown="ua1c"},
             {base_damage="ua2b",dice="ua2d",sides="ua2s",cooldown="ua2c"}}
}
local spellAliases={cast_range="aran",cooldown="acdn",mana_cost="amcs",level_count="alev",
    capacity="inv1",drop_on_death="inv2",can_use="inv3",can_pick_up="inv4",can_drop="inv5"}
local itemAliases={abilities="iabi", gold_cost="igol", lumber_cost="ilum", model="ifil",
                   stock={max="isto",start="isst",regen="istr"}}
local upgradeAliases={level_count="glvl",gold_cost="gglb",lumber_cost="glmb",time="gtib"}
local aliases={[refs.upgrades]=upgradeAliases,[refs.units]=unitAliases,[refs.abilities]=spellAliases,[refs.items]=itemAliases}
local cache={}
for _,kind in pairs(refs) do cache[kind]={} end
local state=instance and setmetatable({}, {__mode="k"}) or {}
local object
local function encode(kind,v)
    local target=state[v]
    assert(target and target.kind==kind and target.root==v,"wrong reference target")
    return target.id
end
local function read(s,m)
    return call("get",s.kind,s.id,m.id,s.level,m.column)
end
-- Both the typed API and Data Stage's raw setter write through here.
local function set(kind,id,field,level,column,wire,v)
    call("set",kind,id,field,level,column,wire,v)
    local root=cache[kind][id]
    local lists=root and state[root].lists
    if lists then lists[field..level]=nil end
end
local function write(s,m,v)
    assert(m.wire,"no verified encoding for "..m.type)
    if m.wire=="string" then assert(type(v)=="string","string required") end
    set(s.kind,s.id,m.id,s.level,m.column,m.wire,v)
end
local function listView(s,m)
    -- Share parsed IDs across aliases and repeated field access, not across transactions.
    local root=state[s.root]
    root.lists=root.lists or {}
    local key=m.id..s.level
    local function ids()
        local cached=root.lists[key]
        if cached then
            call("check") -- A retained list must still expire with its transaction.
            return cached
        end
        local t={}
        for id in (read(s,m) or ""):gmatch("[^,]+") do
            if id~="_" and id~="-" then t[#t+1]=id end
        end
        root.lists[key]=t
        return t
    end
    local methods={}
    function methods:append(v)
        local t=ids()
        local id=encode(refs[m.target],v)
        write(s,m,#t==0 and id or table.concat(t,",")..","..id)
    end
    function methods:remove(v)
        local kept,needle={},encode(refs[m.target],v)
        for _,id in ipairs(ids()) do
            if id~=needle then kept[#kept+1]=id end
        end
        write(s,m,table.concat(kept,","))
    end
    return setmetatable({},{
        __len=function() return #ids() end,
        __index=function(_,i)
            if methods[i] then return methods[i] end
            local id=ids()[i]
            if id then return object(refs[m.target],id) end
        end,
        __newindex=function() error("use append/remove or assign the whole list") end
    })
end
local function applicable(s,m)
    if not m.usespecific or m.usespecific=="" or m.usespecific=="_" then return true end
    local allowed=","..m.usespecific..","
    return allowed:find(","..s.base..",",1,true) or (s.code and allowed:find(","..s.code..",",1,true))
end
for key,family in pairs(families) do
    schema[key]={
        fields=function(_,row)
            local s
            if row~=nil then
                call("check")
                s=state[row]
                assert(s and s.kind==family,"expected a definition from this family and view")
            end
            local t,result=load(family),{}
            for _,id in ipairs(t.ids) do
                local m=t.rows[id]
                if not s or (#id==4 and m.levelled==(s.level>0) and applicable(s,m)) then
                    result[#result+1]=copy(m)
                end
            end
            return result
        end,
        field=function(_,id)
            local row=load(family).rows[id]
            if row then return copy(row) end
        end
    }
end
local function resolveColumn(s,rows,column,key)
    if not column then return end
    -- The immutable AbilityData row for this base also fixes its code.
    -- Cache only a unique field ID, never a level, proxy or value.
    local id=column.byBase[s.base]
    if id then return id end
    for _,candidate in ipairs(column.ids) do
        if applicable(s,rows[candidate]) then
            assert(not id,"ambiguous column "..key)
            id=candidate
        end
    end
    if id then column.byBase[s.base]=id end
    return id
end
local function resolve(s,key)
    local t=load(s.kind)
    local alias=s.alias and s.alias[key]
    if type(alias)=="table" then return nil,alias end
    local id=alias or (t.rows[key] and key)
    if not id and type(key)=="string" then
        local name=key:lower()
        id=t.names[name] or resolveColumn(s,t.rows,t.columns[name],key)
    end
    local m=assert(t.rows[id],"unknown or ambiguous field "..tostring(key))
    assert(#id==4,"metadata only: "..id)
    assert(m.levelled==(s.level>0),"wrong level for "..id)
    assert(applicable(s,m),"inapplicable "..id)
    return m
end
local ops={}
function ops:derive(id)
    local s=state[self]
    id=call("derive",s.kind,s.id,id)
    return object(s.kind,id)
end
function ops:clone(id)
    local s=state[self]
    id=call("clone",s.kind,s.id,id)
    return object(s.kind,id)
end
local privateOps={}
function privateOps:edit(fn)
    assert(state[self] and self==state[self].root,"expected this definition")
    return call("edit",fn,self)
end
function privateOps:reset()
    assert(state[self] and self==state[self].root,"expected this definition")
    return call("reset")
end
)LUA"
R"LUA(
-- Four stable positions. Only the meaning of each parameter depends on
-- the selected effect. Its W3Q representation still comes from UpgradeMetaData.
local effectFields={kind="gef",base="gba",increment="gmo",code="gco"}
local parameters={base="Base",increment="Mod",code="Code"}
local function effects(s)
    if s.effects then return s.effects end
    local rows=load(refs.upgrades).rows
    local meta=load("UpgradeEffect")
    if not meta.parameters then
        local types={}
        for _,m in pairs(meta.rows) do
            if m.effectid and m.datatype then
                types[m.effectid]=types[m.effectid] or {}
                types[m.effectid][m.datatype]=m
            end
        end
        meta.parameters=types
    end
    local function slot(i)
        local function kind()
            local id=read(s,rows["gef"..i])
            if id and #id==4 then return id end
        end
        local function parameter(id,k)
            local t=meta.parameters[id]
            return t and t[parameters[k]]
        end
        local function convert(id,k,v)
            local m=assert(parameter(id,k),"inapplicable effect parameter "..tostring(k))
            if m.target then return encode(refs[m.target],v) end
            assert(type(v)=="number" and (m.type=="unreal" or m.type=="real" or math.tointeger(v)),
                   "invalid effect parameter")
            return v
        end
        local function replace(t)
            assert(type(t)=="table","expected effect table")
            local id=t.kind
            assert(id==nil or (type(id)=="string" and id:match("^%w%w%w%w$")),"invalid effect kind")
            local values={kind=id or "_",base=0,increment=0,code="_"}
            for k,v in pairs(t) do
                if k~="kind" then values[k]=convert(id,k,v) end
            end
            for k,v in pairs(values) do write(s,rows[effectFields[k]..i],v) end
        end
        return setmetatable({},{
            __index=function(_,k)
                if k=="kind" then return kind() end
                assert(parameters[k],"unknown effect parameter")
                local m=parameter(kind(),k)
                if not m then return nil end
                local v=read(s,rows[effectFields[k]..i])
                if m.target then
                    if v and #v==4 then return object(refs[m.target],v) end
                    return nil
                end
                if v and m.type=="int" then return math.tointeger(v) or v end
                return v
            end,
            __newindex=function(_,k,v)
                local id=kind()
                if k=="kind" then
                    if id~=v then replace({kind=v}) end
                else
                    local value=convert(id,k,v)
                    write(s,rows[effectFields[k]..i],value)
                end
            end
        }),replace
    end
    local slots,replace={},{}
    for i=1,4 do slots[i],replace[i]=slot(i) end
    s.effects=setmetatable({},{
        __len=function() return 4 end,
        __index=slots,
        __newindex=function(_,i,t)
            if t==nil then t={} end
            assert(replace[i],"invalid effect index")(t)
        end
    })
    return s.effects
end
-- A techList is a union (unit, upgrade, or a special engine ID).
-- Its parallel amount list repeats the last entry when shorter.
local function requirementFields(s)
    if s.kind==refs.units and s.alias==unitAliases then return "ureq","urqa" end
    if s.kind==refs.upgrades and s.level>0 then return "greq","grqc" end
end
local function requirements(s)
    local names,counts=requirementFields(s)
    local targets,amounts=resolve(s,names),resolve(s,counts)
    local function entries()
        local values,result={},{}
        for v in (read(s,amounts) or ""):gmatch("[^,]+") do
            if v~="_" and v~="-" then values[#values+1]=assert(math.tointeger(v),"invalid requirement amount") end
        end
        for id in (read(s,targets) or ""):gmatch("[^,]+") do
            if id~="_" and id~="-" then
                local unit,tech=object(refs.units,id),object(refs.upgrades,id)
                local target=unit or tech
                if unit and tech then target=nil end
                result[#result+1]={target=target or id,amount=values[#result+1] or values[#values] or 1}
            end
        end
        return result
    end
    local function encodeTarget(v)
        if type(v)=="string" then
            assert(#v==4 and not v:find(","),"expected four-byte requirement ID")
            return v
        end
        local target=state[v]
        assert(target and (target.kind==refs.units or target.kind==refs.upgrades),"expected unit or upgrade")
        return encode(target.kind,v)
    end
    local function replace(items)
        assert(type(items)=="table" and not state[items],"expected requirement list")
        local ids,nums={},{}
        for i,item in ipairs(items) do
            ids[i]=encodeTarget(item.target)
            local n=item.amount
            if n==nil then n=1 end
            assert(math.type(n)=="integer" and n>=1 and n<=0x7fffffff,"expected positive requirement amount")
            nums[i]=n
        end
        write(s,targets,table.concat(ids,","))
        write(s,amounts,table.concat(nums,","))
    end
    local methods={}
    function methods:append(item)
        assert(type(item)=="table","expected requirement")
        local t=entries()
        t[#t+1]=item
        replace(t)
    end
    function methods:remove(target)
        local kept,needle={},encodeTarget(target)
        for _,entry in ipairs(entries()) do
            if encodeTarget(entry.target)~=needle then kept[#kept+1]=entry end
        end
        replace(kept)
    end
    return setmetatable({},{
        __len=function() return #entries() end,
        __index=function(_,i) return methods[i] or entries()[i] end,
        __newindex=function() error("use append/remove or assign the whole list") end
    }),replace
end
local mt={}
local function view(s,alias,level)
    local o=setmetatable({},mt)
    state[o]={kind=s.kind,id=s.id,base=s.base,code=s.code,level=level,alias=alias,root=s.root or o}
    return o
end
function mt:__index(key)
    local s=state[self]
    if self==s.root then
        if key=="id" then return s.id end
        if instance then
            if privateOps[key] then return privateOps[key] end
        elseif ops[key] then return ops[key] end
        if key=="effects" and s.kind==refs.upgrades then return effects(s) end
        if key=="levels" and (s.kind==refs.abilities or s.kind==refs.upgrades) then
            return setmetatable({},{
                __index=function(_,n)
                    assert(math.type(n)=="integer" and n>0 and n<=255,"invalid level")
                    return view(s,aliases[s.kind],n)
                end,
                __newindex=function() error("assign a level field") end
            })
        end
    end
    if key=="requirements" and requirementFields(s) then return requirements(s) end
    local m,nested=resolve(s,key)
    if nested then return view(s,nested,s.level) end
    if instance and m.references then error("definition references are not editable") end
    if m.references then
        return listView(s,m)
    end
    local value=read(s,m)
    if value==nil then return nil end
    if m.type=="bool" then return value~=0 end
    if not instance and refs[m.target] then return object(refs[m.target],value) end
    return value
end
function mt:__newindex(key,v)
    local s=state[self]
    if key=="requirements" and requirementFields(s) then
        local _,replace=requirements(s)
        return replace(v)
    end
    local m=assert(resolve(s,key),"assign a field")
    if instance then
        assert(s.level>0 and m.slk=="AbilityData" and
               (m.wire=="int" or m.wire=="real" or m.wire=="unreal"),"expected numeric ability level field")
        if v==nil then return call("unset",s.kind,s.id,m.id,s.level,m.column) end
    end
    if m.references then
        assert(type(v)=="table" and not state[v],"expected reference list")
        local ids={}
        for i,item in ipairs(v) do ids[i]=encode(refs[m.target],item) end
        v=table.concat(ids,",")
    elseif refs[m.target] then v=encode(refs[m.target],v)
    elseif m.type=="bool" then
        assert(type(v)=="boolean","boolean required")
        v=v and 1 or 0
    end
    write(s,m,v)
end
object=function(kind,id)
    local t=cache[kind]
    if not t[id] then
        local base,code=call("identity",kind,id)
        if not base then return nil end
        t[id]=view({kind=kind,id=id,base=base,code=code},aliases[kind],0)
    end
    return t[id]
end
local instanceKind = {[refs.units]="unit", [refs.abilities]="ability", [refs.items]="item"}
local function collection(kind)
    local rows={}
    -- Method names must not overlap valid four-character rawcodes.
    function rows:ids() return call("ids",kind) end
    return setmetatable({},{
        __index=function(_,id)
            if rows[id] then return rows[id] end
            if type(id)=="userdata" then
                local expected=instanceKind[kind]
                assert((kind==refs.upgrades and id.kind=="upgrade") or (expected and id:is_a(expected)),"unexpected instance for collection")
                id=id.type_id
            end
            return object(kind,id)
        end,
        __newindex=function() error("use derive or clone") end,
        __pairs=function()
            local ids,i=rows:ids(),0
            return function()
                i=i+1
                local id=ids[i]
                if id then return id,object(kind,id) end
            end
        end
    })
end
data={schema=schema}
for name,kind in pairs(refs) do data[name]=collection(kind) end
)LUA"
