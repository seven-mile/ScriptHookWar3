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

| 查询 | 返回值 |
|---|---|
| `selection.primary()` | 本地 UI 当前聚焦的单位。空选或焦点不在当前选集内时返回 nil |
| `selection.units()` | 此刻所有选中单位的 Lua 数组。空选返回空表。元素顺序不能用来判断焦点 |
| `selection.count()` | 选中的单位数，包括其他子组 |
| `selection.contains(u)` | 传入一个 JASS unit 句柄，查询它是否在选集中 |

返回值可以直接传给 `jass.call`，也可以和其他来源的 unit 句柄用 `==` 比较。一个子组内有多只同类单位时，`primary()` 只返回游戏指定的那一只。要处理所有成员，请遍历 `selection.units()`。

这些接口只读本地 UI 状态，不创建 JASS group。修改返回的数组不会改变选择。游戏处理新选择需要时间，调用 SelectUnit 后在后续更新中观察。数组不延长单位寿命，也不会自动更新。切图和读档后重新查询，不要持久化选择或句柄。只在游戏进行中的 Session 回调里使用。物品和 UI 控件不在这个接口范围内。
