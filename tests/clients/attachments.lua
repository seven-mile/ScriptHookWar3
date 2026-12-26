-- Single-player test. Uses a dedicated save slot.
local J = jass.call
local save = [[Save\SHW3Attachments.w3z]]
local marker = [[Abilities\Spells\Other\TalkToMe\TalkToMe.mdl]]
local knight = [[units\human\Knight\Knight.mdl]]
local function id(s) return (string.unpack(">I4", s)) end

return function()
  local p = J("GetLocalPlayer")
  local u, hand, rider, child, ground, sign, item, orphan
  local stage, n
  local function restore()
    local g = J("CreateGroup")
    J("GroupEnumUnitsOfPlayer", g, p, nil)
    while J("FirstOfGroup", g) do
      local v = J("FirstOfGroup", g)
      if J("GetUnitUserData", v) == 7321 then u = v end
      J("GroupRemoveUnit", g, v)
    end
    J("DestroyGroup", g)
    assert(u and u.type_id == "hrif")
    stage, n = "loaded", 0
  end

  return {
    schema = 1,
    on_create = function()
      game.on_loaded("restore")
      stage, n = "begin", 0
    end,
    actions = {restore = restore, write = function() J("SaveGame", save) end},
    on_frame = function()
      if not stage then return end
      n = n + 1
      if stage == "begin" then
        if n == 4 then
          J("FogEnable", false)
          J("FogMaskEnable", false)
          u = J("CreateUnit", p, id("hfoo"), 0, 0, 0)
          local a = u.appearance
          assert(a:has_attachment("hand,right") and not a:attach("missing", marker))
          local leg = a:attach("leg,left", marker)
          game.log("leg left "..tostring(leg ~= nil))
          assert((leg ~= nil) == a:has_attachment("leg,left"))
          if leg then
            assert(leg.target == u and leg:reattach())
            J("DestroyEffect", leg)
          end
          hand = assert(a:attach("hand,right", marker))
          rider = assert(a:attach("chest", knight))
          assert(hand.target == u and rider:has_attachment("overhead"))
          child = assert(rider:attach("overhead", marker))
          assert(child.target == rider)
          ground = J("AddSpecialEffect", knight, 120, 0)
          assert(not ground.target and not ground:reattach())
          sign = assert(ground:attach("overhead", marker))
          assert(sign.target == ground)
          item = J("CreateItem", id("phea"), 200, 0)
          assert(not item.appearance:has_attachment("overhead"))
          item.appearance.model = knight
          local supported = item.appearance:has_attachment("overhead")
          game.log("item knight overhead "..tostring(supported))
          local badge = item.appearance:attach("overhead", marker)
          assert((badge ~= nil) == supported)
          if badge then
            assert(badge.target == item)
            J("DestroyEffect", badge)
          end
          local other = J("CreateUnit", p, id("hfoo"), -200, 0, 0)
          orphan = assert(other.appearance:attach("overhead", marker))
          assert(orphan.target == other)
          J("RemoveUnit", other)
          J("IssuePointOrder", u, "move", 600, 0)
        elseif n == 34 then
          u.appearance.model = knight
          assert(hand:reattach() and rider:reattach() and child:reattach())
          assert(hand.target == u and child.target == rider)
        elseif n == 55 then
          assert(u:change_type("hrif"))
          assert(hand:reattach() and rider:reattach() and child:reattach())
          assert(rider.target == u and child.target == rider)
          J("DestroyEffect", sign)
          J("DestroyEffect", ground)
          J("RemoveItem", item)
        elseif n == 100 then
          if orphan:is_valid() then
            assert(not orphan.target and not orphan:reattach())
            J("DestroyEffect", orphan)
          end
          J("SetUnitUserData", u, 7321)
          stage = "wait"
          local tr = J("CreateTrigger")
          J("TriggerAddAction", tr, jass.code("write"))
          J("TriggerExecute", tr)
          J("DestroyTrigger", tr)
        end
      elseif stage == "wait" and n > 110 and J("SaveGameExists", save) then
        stage = nil
        J("LoadGame", save, false)
      elseif stage == "loaded" and n == 15 then
        local fx = assert(u.appearance:attach("overhead", marker))
        assert(fx.target == u and fx:reattach())
        J("DestroyEffect", fx)
        stage = nil
        game.log("attachments complete")
      end
    end,
  }
end
