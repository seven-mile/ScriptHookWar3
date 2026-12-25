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

同一 Mod 的一次 Session 中，同一个 JASS Agent 只要还被 Lua 引用，通过不同入口取得它都能查到同一个表键。例如 `ctx.game.player(0)` 和 `jass.call("Player", 0)` 共享玩家对象及其方法。

`h.kind` 是只读类型标签。返回值声明为 `widget` 时，框架会识别 `unit`、`item`、`destructable`。即使先调用宽类型接口，也可以立刻调用具体类型的 native。以下代码放在目标命令事件的回调中。

```lua
local J = jass.call
local w = J("GetOrderTarget")
if w and w.kind == "unit" then
    local labels = {[w] = J("GetUnitName", w)}
    local u = J("GetOrderTargetUnit")
    assert(rawequal(u, w))
    game.log(labels[u])
end
```

单位可以传给接受 widget 或 agent 的 native。例如支持哈希表的客户端可以用 `SaveAgentHandle` 保存单位，再用 `LoadWidgetHandle` 取回同一键。类型检查沿 JASS 的继承关系向上查找。

War3 会复用句柄数值。对 JASS Agent（包括 timer、group 和 trigger），框架在调用前重新核对原生身份。删除后解析失败或句柄已指向新对象时，传入旧引用会报 `stale agent handle`。单位死亡不等同于移除。普通 Lua 表仍会保留旧键，记得清理不用的条目。枚举、texttag 等非 Agent 句柄按类型与数值区分，不提供代次保护。不要保存句柄或把 GetHandleId 当作持久身份，读档后重新查询。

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
