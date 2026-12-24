local J = jass.call
local recipe = require("recipe")
local save = [[Save\shw3-forge.w3z]]
local function four(s) return (string.unpack(">I4",s)) end

return function(ctx)
    local p = J("Player",0)
    local phase = 0
    local function find(id)
        local g = J("CreateGroup")
        J("GroupEnumUnitsOfPlayer",g,p,nil)
        local u = J("FirstOfGroup",g)
        while u and J("GetUnitTypeId",u) ~= id do
            J("GroupRemoveUnit",g,u)
            u = J("FirstOfGroup",g)
        end
        J("DestroyGroup",g)
        return u
    end
    local function inspect()
        local id = string.pack(">I4", state.unit)
        local hp = ctx.objects.read(function(data)
            local u = data.units[id]
            return u and u.life.max
        end)
        game.log("forge template " .. tostring(hp))
        local u = find(state.unit)
        game.log("forge instance " .. tostring(u ~= nil))
        assert(u and hp == 1501 and J("GetUnitName",u) == "Iron Ranger")
        local max = J("GetUnitState",u,J("ConvertUnitState",1))
        game.log("forge hp "..J("GetWidgetLife",u).." max "..max.." skill "..J("GetUnitAbilityLevel",u,state.spell))
        assert(math.floor(max+0.5) == 1501)
        assert(J("GetUnitAbilityLevel",u,state.spell) == 1)
    end
    ctx.session.every(0.5, function()
        if phase == 1 then
            phase = 2
            ctx.objects.edit(function(data)
                local id = recipe(data)
                local skill = data.abilities.Adef:clone()
                skill.name = "Forge Guard"
                local u = data.units[id]
                u.life.max = 1501
                u.abilities = {skill}
                return {id,skill.id}
            end, function(status, ids)
                assert(status == "applied")
                state.unit, state.spell = four(ids[1]), four(ids[2])
                J("SetUnitInvulnerable",assert(J("CreateUnit",p,state.unit,0,0,0)),true)
                phase = 3
            end)
        elseif phase == 3 then
            inspect()
            phase = 11
            ctx.objects.edit(function(data)
                data.units[string.pack(">I4",state.unit)].life.max = 1501
                data.abilities.AHhb.level_count = 1
            end, function(status)
                assert(status == "rejected")
                phase = 12
            end)
        elseif phase == 12 then
            phase = 4
            local t = J("CreateTrigger")
            assert(J("TriggerAddAction",t,jass.code("save")))
            J("TriggerExecute",t)
            J("DestroyTrigger",t)
        elseif phase == 4 and J("SaveGameExists",save) then
            phase = 5
            ctx.objects.edit(function(data)
                local u = data.units[string.pack(">I4",state.unit)]
                u.life.max = 2402
                assert(u:clone().id == "z001")
            end,function(status)
                assert(status == "applied")
                phase = 6
            end)
        elseif phase == 6 then
            assert(ctx.objects.read(function(data) return data.units.z001.life.max end) == 2402)
            phase = 7
            game.log("forge load")
            J("LoadGame",save,false)
        elseif phase == 8 then
            phase = 9
            inspect()
            J("RemoveUnit",find(state.unit))
            for _,k in ipairs({1,2,4}) do
                J("SetPlayerState",p,J("ConvertPlayerState",k),k == 4 and 95 or 5000)
            end
            assert(J("CreateUnit",p,four("hbla"),-1100,0,0))
            local b = assert(J("CreateUnit",p,four("hbar"),600,0,0))
            assert(J("IssueImmediateOrderById",b,state.unit))
        elseif phase == 9 and find(state.unit) then
            inspect()
            phase = 10
            ctx.objects.edit(function(data)
                local other = data.units[string.pack(">I4",state.unit)]:clone()
                return other.id
            end,function(status,id)
                game.log("forge next " .. id)
                assert(status == "applied" and id == "z001")
                game.log("forge complete")
            end)
        end
    end)
    return {
        schema = 1, fields = {unit=1, spell=2},
        on_create = function()
            if J("SaveGameExists", save) then
                game.log("forge cold")
                J("LoadGame",save,false)
                return
            end
            game.on_loaded("loaded")
            phase = 1
        end,
        on_restore = function() game.log("forge restore") end,
        actions = {
            save = function() game.log("forge save"); J("SaveGame",save) end,
            loaded = function() game.log("forge early"); inspect(); phase = 8 end,
        },
    }
end
