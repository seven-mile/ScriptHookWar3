# 检查背包和装备来源

把 [Selection Equipment Inspector](../../examples/inventory) 整个目录复制到 mods。单机地图中选中一个单位或一件地面物品，输入 `-gear`。每个物品后列出授予序号和技能 ID。中括号里的 `-` 表示没有匹配的活跃实例，`off` 和 `on` 只表示技能禁用计数对应的状态。技能能否实际使用还取决于科技、目标、冷却等条件。x 后面的数字是剩余使用次数，常驻装备显示 0 很正常。

## 两种序号

```lua
local u = selection.focus()
local inv = u and u.kind == "unit" and u.inventory
if not inv then return end

for slot, item in inv:items() do
    assert(item.carrier == u and item.slot == slot)
    for index, grant in ipairs(item.grants) do
        local a = grant.ability
        if a then
            assert(a.item == item and a.grant == grant)
            game.log(string.format("slot %d, grant %d, %s", slot, index, a.type_id))
        end
    end
end
```

背包位置和授予序号都从 1 开始。背包第二格的物品可以授予三个相同 ID 的技能，三项的 `grant.index` 分别为 1、2、3。按技能 ID 从单位上查第一项无法还原物品来源。

- `unit.inventory` 表示存在背包组件。某些单位在研究背包科技之前就有组件。用 `inv.capacity` 查看游戏报告的容量，`inv.count` 只算非空格。
- `inv[i]` 保留空格。要显示全部格子，遍历 1 到 capacity。要略过空格，使用 `inv:items()`，它每次向后找当前非空格。遍历中移动物品可能漏看或重复看到同一物品。
- `item.grants` 每次取得一份有序数组。增删声明后重新取数组。数组里的 Grant 是实时视图，可以作为本次 Session 的 Lua 表键。物品放回地面时，carrier、slot 和每项的 ability 都是 nil。
- `grant.ability` 是当前穿戴产生的实例。重新穿戴或转交后重新读取它。移除单个技能可能留下空洞，后续授予项仍保留原序号。没有可核实来源的技能，其 item 和 grant 返回 nil。

## 生命周期

同一物品同一位置的同类型声明跨穿脱保留视图。缓存跨帧时先调用 `grant:is_valid()`。物品删除或观察到声明不再匹配后，旧视图失效。游戏没有为每条声明提供独立代次，无法辨认两次观察之间的同 ID 替换。读档后从恢复的物品重新查询，Lua 表键不会跨 Session 保存。

旧客户端从已发布的物品类型读取声明，1.31 使用物品实例的声明表。公开物编重排后，老客户端的声明和已穿戴能力可能暂时不一致。不匹配时不猜测来源。INV-1 只读，不能用数组赋值改变背包或授予项。实例操作和物编修改分别见[原生 API](native.md) 和[物编指南](objects.md)。
