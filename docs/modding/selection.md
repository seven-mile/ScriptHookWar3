# 读取本地玩家的选择

在单机地图的 main.lua 中，`selection.primary()` 读取当前高亮子组的代表单位。比如同时选中步兵、火枪手和牧师，按 Tab 可以让高亮在三类之间切换。选中的成员没有改变，`primary()` 却会跟着切换。

```lua
-- 在屏幕上显示当前焦点。混选后按 Tab 观察名称变化。
local J = jass.call
return function(ctx)
    local previous
    ctx.session.every(0.1, function()
        local u = selection.primary()
        if previous == u then return end
        previous = u
        if u then
            local name = J("GetUnitName", u)
            J("DisplayTimedTextToPlayer", J("GetLocalPlayer"), 0, 0, 2, name)
        end
    end)
    return {schema = 1}
end
```

六个查询的完整签名见 [Lua 运行时 API 参考](../api/lua-runtime.md#selection--本地玩家选择)：`primary`、`subgroup`、`subgroups`、`units`、`count`、`contains`。

返回值可以直接传给 `jass.call`，也可以和其他来源的 unit 句柄用 `==` 比较。一个子组内有多只同类单位时，`primary()` 只返回游戏指定的那一只。要处理高亮成员，请遍历 `selection.subgroup()`。要同时显示各组和焦点，可以在一次调用中取得同一时刻的快照。

```lua
local groups, active = selection.subgroups()
for i, members in ipairs(groups) do
    local mark = i == active and "*" or " "
    game.log(string.format("%s %s × %d", mark, jass.call("GetUnitName", members[1]), #members))
end
```

游戏决定分组。三名步兵可以高亮为一组，三名同型号的圣骑士则占三组。不要用类型 ID 合并子组，也不要跨帧用下标标识某个组。上例中取第一个成员只是为了显示名称。

**高亮范围不能预测命令接收者。** 在[混选测试](../../tests/clients/selection)中，三名步兵高亮时按 H，全部六个单位收到坚守命令。按 D，步兵和额外学会防御的两名火枪手都收到防御命令，牧师没有收到。要知道谁实际收到了命令，请监听单位命令事件。该事件也不保证技能最终施放成功。

这些接口只读本地 UI 状态，不创建 JASS group。修改返回的数组不会改变选择。游戏处理新选择需要时间，调用 SelectUnit 后在后续更新中观察。数组不延长单位寿命，也不会自动更新。切图和读档后重新查询，不要持久化选择或句柄。只在游戏进行中的 Session 回调里使用。物品和 UI 控件不在这个接口范围内。
