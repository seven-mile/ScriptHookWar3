# JASS 与实例 API

[作者首页](README.md) · [生命周期](session.md) · [本地选择](selection.md) · [API 参考](../api/lua-runtime.md)

在 main.lua 的生命周期处理函数中调用 native。Data Stage 没有游戏世界。即使签名正确，也要自行确认当前阶段、玩家、单位和其他句柄有效。不要在 on_end 访问游戏。

## 先确认客户端有这个函数

```lua
local J = jass.call
local p = J("Player", 0)
game.log(J("GetPlayerName", p))
if jass.signature("GetHandleId") then
    game.log(tostring(J("GetHandleId", p)))
end
```

`jass.signature("Player")` 返回 `(I)Hplayer;`。缺失时返回 nil。调用时按签名检查参数数量与类型。整数为有符号 32 位，实数转成单精度，布尔量使用 true 或 false，字符串不能有内嵌零。句柄保留类型，空对象使用 nil。不能用裸整数伪造单位。

## 句柄和表键

`h.kind` 是返回值的 JASS 类型标签。例如 `selection.focus()` 返回的对象带有 `unit` 或 `item` 标签。按签名返回的宽类型 `widget` 不会自动向下转换。不同标签使用不同的键。

同一 Mod 的一次 Session 内，同类型同句柄的玩家和存活的单位、物品、可破坏物可以直接作 Lua 表键。通过 JASS、选择和 ctx 取得的同一玩家或实例共享 userdata。普通表会保留键，记得自行清理不用的条目。

```lua
local p = ctx.game.player(0)
local labels = {[p] = "home"}
assert(labels[jass.call("Player", 0)] == "home")
```

War3 会复用句柄数值。框架对 widget 及其三种具体类型另核对原生对象代次。旧键仍可查表，但不能拿旧对象操作复用了其句柄的新实例。其他类型（例如 timer、group）只按类型和数值区分，销毁前请移除对应的键。不要把句柄或 GetHandleId 的结果持久化为对象身份。读档后重新查询。

## 改一个单位

以下代码放在 on_create 中。选择一个适合测试的坐标。读取结果是快照，修改表本身不会写回。

```lua
local J = jass.call
local id = string.unpack(">I4", "hfoo")
local unit = assert(J("CreateUnit", J("Player", 0), id, 0, 0, 0))
local weapon = war3.weapon1(unit)
if weapon then
    war3.set_weapon1_base_damage(unit, weapon.base_damage + 5)
    war3.set_weapon1_cooldown(unit, 1.75)
    game.log(tostring(war3.weapon1(unit).base_damage))
end
```

基础伤害接受 0 到 1000000 的整数，冷却接受 0.1 到 3600 秒。读取还返回 dice 和 sides。额外字段见[能力矩阵](clients.md)。面板数字还可能受英雄属性和修正影响。修改一个实例不会改变以后生产的单位。

## 从游戏回到 Lua

```lua
return function(ctx)
    local J = jass.call
    return {
        schema = 1,
        on_create = function()
            local t = J("CreateTrigger")
            J("TriggerAddAction", t, jass.code("announce"))
            J("TriggerExecute", t)
            J("DestroyTrigger", t)
        end,
        actions = {
            announce = function() game.log("trigger fired") end,
        },
    }
end
```

在有状态的处理函数里创建 code。需要随存档保留的动作使用稳定名称，保留原包 ID 与动作名。临时的 `jass.code(function() ... end)` 只适用于当前 Session，不能依赖它跨读档恢复。回调只支持不返回值的动作。Condition 和 Filter 需要返回布尔值，当前不支持。
