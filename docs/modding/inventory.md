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

旧客户端从已发布的物品类型读取声明，1.31 使用物品实例的声明表。公开物编重排后，老客户端的声明和已穿戴能力可能暂时不一致。不匹配时不猜测来源。不能用数组赋值改变背包或授予项。实例操作和物编修改分别见[原生 API](native.md) 和[物编指南](objects.md)。

## 给已有单位装可升级的背包

把[可升级信使](../../examples/courier)复制到 mods。单机选中没有背包的农民，输入 `-courier` 安装两格货舱，输入两次 `-upgrade` 依次扩到四格和六格。输入 `-pouch` 给这一个信使当前的两格或四格货舱另加一格。清空后用 `-retire` 卸载。要求清空是这个 Mod 自己的规则。

**背包的型号和等级决定配置，单位上的组件显示实际结果。** 先在 data.lua 用一种多级能力描述三档容量，所有信使可以共享它。六端验证的容量范围是 1 到 6。

```lua
local bag = data.abilities.AInv:clone("AzC1")
bag.level_count = 3
for n = 1, 3 do
    local level = bag.levels[n]
    level.capacity = n * 2
    level.drop_on_death = true
    level.can_use = false
    level.can_pick_up = true
    level.can_drop = true
end
```

这些别名对应 `inv1` 到 `inv5`。关闭 `can_use` 时，农民可以运送攻击之爪，但不会得到它的攻击加成。拾取和丢弃开关约束游戏操作，不能当作所有脚本入口的权限检查。例如关闭 `can_pick_up` 会挡住拾取命令，`UnitAddItem` 仍可能成功。

**旧版崩溃风险。** 给非英雄安装原版 `AInv` 或打开 `can_use` 不会赋予 Hero 组件。1.20e、1.24e、1.27a 的非英雄拾取力量之书（`tstr`，效果 `AIsm`）可使客户端崩溃。自定义符文也能复用该效果。框架不拦截或修补原生效果。运输单位建议保持 `can_use = false`。

### 安装、变容和拆卸

```lua
local bag = u:add_ability("AzC1")
if not bag then return end
assert(bag == u.inventory.ability)
assert(bag:set_level(2) == 2)
game.log("capacity " .. u.inventory.capacity)  -- 4
```

`add_ability` 立即执行，返回新挂载的能力。已有背包时返回 nil，包括科技未解锁、容量为零的步兵。`bag:set_level(n)` 返回实际等级。等级不等于格数。真正降级时，超出格子的普通装备会掉到地上，扩回去不会自动捡回。

换型号前由 Mod 决定如何处理物品，再调用 `bag:remove()`，确认成功后另行安装。两个操作之间没有事务。组件视图跟随单位的当前背包，旧的 `bag` 不能操作重装后的新实例。读档后从恢复的单位重取视图。

避免用 `UnitRemoveAbility(u, AInv)` 撤销一次失败的添加。原生查找会按背包槽找到其他型号，例如步兵的 `Aihn`。

### 给一只信使加格子

取出已挂载的能力，直接改当前等级的私有定义。无需创建新型号，其他信使仍然使用原来的容量。

```lua
local bag = u.inventory.ability
local level = bag.definition.levels[bag.level]
if level.capacity < 6 then
    level.capacity = level.capacity + 1
end
```

赋 `nil` 恢复单个字段的继承。公开物编发布会更新未覆盖的字段。修改其他等级的配置不改变当前等级。

**缩容前先移走超出目标容量的物品。** 检查具体槽位，不能只看总件数。直接改公开或私有定义、清除覆盖都可能让容量变小。游戏不会因此执行降级，隐藏格里的物品仍可能提供加成，存读档也保留这种状态。此时 `inv:items()` 看不到它们，`item.carrier` 和授予反查也可能返回 nil。恢复原容量后可以取出物品。需要游戏处理溢出时，预先配置不同等级，再实际降级。设置同级不会刷新。

**切换 `can_use` 不重新结算已经穿戴的装备。** 例如先穿一把攻击之爪再关闭开关，原来的 +6 保留，之后新装的爪子不加攻击。反过来打开开关也不会补发旧装备的加成。升降级同样如此。需要统一结算时，先卸下装备，改完再穿。主动使用仍由游戏在使用时判定。

### 在对局中创建型号

已知配置优先放在 data.lua。确实依赖对局数据时，在发布完成的回调中安装。草稿里的 ID 不能提前使用。

```lua
ctx.objects.edit(function(data)
    local bag = data.abilities.AInv:clone()
    bag.levels[1].capacity = 3
    bag.levels[1].can_use = false
    return bag.id
end, function(status, id)
    if status ~= "applied" then return end
    if not u:add_ability(id) then game.log("Cannot install inventory") end
end)
```
