# 读取本地玩家的选择

`selection.focus()` 返回高亮子组的代表单位、当前选中的地面物品或 nil。用 `kind` 判断该用哪一组 native。下面的 [Selection Inspector](../../examples/selection) 在焦点变化时显示名称、坐标和生命。如果单位有移动组件，还会显示[基础及有效移速](native.md#从句柄读取实例)，输入 `-move 0 -600` 可以移动焦点对象。游戏会根据地形调整实际落点。

```lua
local J = jass.call
local obj = selection.focus()
if not obj then return end
local move = obj.kind == "unit" and "SetUnitPosition" or "SetItemPosition"
J(move, obj, 0, -600)
```

混选时 Tab 可以改变焦点，同时保持全部选中成员不变。只处理高亮成员时遍历 `selection.subgroup()`。要处理所有选中单位，用 `selection.units()`。选中物品时这两个数组均为空。

## 同时读取焦点和编组

`selection.snapshot()` 一次读出四个字段。平铺数组 `units` 保持原生选集的顺序，`subgroups` 保持 Tab 顺序。`active` 是高亮组的一基下标，没有高亮组时为 nil。`focus` 缺失时也可能有选中单位。

```lua
local s = selection.snapshot()
local labels = {}
for i, members in ipairs(s.subgroups) do
    for _, u in ipairs(members) do labels[u] = i end
end
for _, u in ipairs(s.units) do
    local mark = u == s.focus and "*" or (labels[u] == s.active and "+" or " ")
    game.log(mark .. jass.call("GetUnitName", u))
end
```

旧版的 `primary()` 改用 `focus()`，仅处理单位时先检查 `kind`。`subgroups()` 的两个返回值改从快照取。`count()` 改用 `#s.units`，查询成员关系可以像上例一样按句柄建表。参见[表键与生命周期](native.md#句柄和表键)和 [API 参考](../api/lua-runtime.md#selection--本地玩家选择)。

游戏决定分组。三名步兵可以高亮为一组，三名同型号的圣骑士则占三组。不要用类型 ID 合并子组，也不要跨帧用下标标识某个组。

**高亮范围不能预测命令接收者。** 在[混选测试](../../tests/clients/selection)中，三名步兵高亮时按 H，全部六个单位收到坚守命令。按 D，步兵和额外学会防御的两名火枪手都收到防御命令，牧师没有收到。要知道谁实际收到了命令，请监听单位命令事件。该事件也不保证技能最终施放成功。

这些接口只读本地 UI 状态，不创建 JASS group。修改返回的数组不会改变选择。游戏处理新选择需要时间，调用 SelectUnit 后在后续更新中观察。数组不延长单位寿命，也不会自动更新。切图和读档后重新查询，不要持久化选择或句柄。只在游戏进行中的 Session 回调里使用。背包格子、鼠标悬停和技能按钮不属于这里的选择。
