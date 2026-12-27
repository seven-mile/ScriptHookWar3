# 背包、装备来源与词缀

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

Grant 属于这一件物品。穿脱和转交保留 Grant，当前挂载的 Ability 则可能更换。位置是当前值。要给某条授予项记账，可以直接用它作为 Lua 表键。

```lua
local g = item.grants[1]
local rolls = { [g] = 12 }
-- 之后重新查询，授予项可能已经换了位置
if g:is_valid() then
    assert(item.grants[g.index] == g)
    g.definition.levels[1].Iatt = rolls[g]  -- 以攻击之爪为例
end
```

1.31 的 `BlzItemRemoveAbility` 成功删除声明时，游戏会用末项填补空位。移过来的 Grant 保留身份、定义视图和词缀。删除的 Grant 失效，再添加同类型也会得到新对象。单独卸载单位身上的技能只会让链接出现空洞。地面物品的 `BlzItemAddAbility` 可能返回成功却没有增加声明，操作后请重新读取 `item.grants`。

修改公开物品的 `abilities` 列表只影响新建物品。已有物品保留原来的授予列表，包括尚未穿戴的地面物品。原技能没有覆盖的参数仍继承公开定义，下一次穿戴按当时的参数授予。数组赋值不能修改背包或授予项。实例操作和物编修改分别见[原生 API](native.md) 和[物编指南](objects.md)。

## 宝石镶嵌

在[词缀示例](../../examples/affixes)里用 `-roll` 创建攻击之爪，放在第一格或选中地上的爪子。连续输入两次 `-socket`，再用 `-polish` 强化最后一颗，`-unsocket` 摘掉它。示例约定第一项是原装技能，后面的同类技能才是宝石。

```lua
local gem = item:add_grant("AIt6", function(def)
    def.levels[1].Iatt = 9
end)
if not gem then return end
local other = item:add_grant("AIt6")
gem.definition.levels[1].Iatt = 12
if gem.ability then assert(gem:regrant()) end
assert(gem:remove())
if other then assert(item.grants[other.index] == other) end
```

- **声明**属于物品。传入已发布、标记为物品技能的 ID。初始化函数同步运行，草稿仅在函数内有效，返回后才追加声明，首次授予就能读到 +9。抛错会中止本次追加。经典四端最多 4 项，1.31 最多 50 项，包括原装技能。
- **挂载**属于穿戴。地面只保存声明，已穿戴时自动授予遵循背包的 `can_use`。写入 +12 只更新下次授予的参数。想让当前携带者立即得到新实例，调用 `gem:regrant()`。即使当前没有技能、背包禁止使用也可以显式授予。地面返回 false。失败后检查 `gem.ability`，已经卸下的技能不会回滚。
- **使用**仍由原生游戏判定。重授予不迁移旧实例的冷却或其他临时状态。只对目标项操作，其他项不重新穿戴。移除时末项补位，重新读取数组，用 Grant 身份跟踪宝石。

1.31 的 Blz 增删接口另有一份文本索引，无法按声明身份操作。框架修改原生授予数组，不同步该文本。避免混用两套增删接口，尤其不能依据 Blz 返回值判断实际删除结果。

## 随机词缀和装备强化

把[词缀示例](../../examples/affixes)复制到 mods，在单机地图里选中有背包的英雄，输入 `-roll` 创建一把攻击之爪，随机获得 8 至 16 点攻击力。将它放到第一格，输入 `-forge` 强化 3 点。丢下再拾起，检查攻击面板。也可以选中地上的爪子直接强化。原版名字和说明不会跟着改。

### 先定词缀，再让游戏授予技能

```lua
local J = jass.call
local item = J("CreateItem", string.unpack(">I4", "rat6"), 0, 0)
local grant = item.grants[1]
assert(grant.type_id == "AIt6")
grant.definition.levels[1].Iatt = 12
assert(J("UnitAddItem", hero, item))
```

`Iatt` 是攻击之爪技能的攻击加成字段。词缀属于这件物品的这个授予项。另一把同型号的爪子不受影响。一件物品上有三个相同技能时，按 `item.grants[1]`、`[2]`、`[3]` 分别修改。

| 访问路径 | 改动范围 | 什么时候能看到 |
| --- | --- | --- |
| 物编事务里的 `data.abilities.AIt6` | 公开型号 | 发布后，未覆盖字段继承新值 |
| `grant.definition` | 这件物品的下一次授予 | 写完即可读回，下一次构造技能时采用 |
| `grant.ability.definition` | 当前挂载的技能 | 写完即可读回，实际效果取决于游戏何时读取 |

### 强化时先决定要改哪一份

```lua
local level = grant.definition.levels[1]
level.Iatt = level.Iatt + 3
assert(level.Iatt == 15)
assert(grant.ability.definition.levels[1].Iatt == 12)
```

每次穿戴创建技能时，游戏使用当时的覆盖；随后两份定义独立。直接改已穿戴爪子的技能定义也不会重算已经加上的 12 点攻击。框架不模拟穿脱，不重复发放加成。转交给另一个英雄时，新技能采用 15。放在地上时 `grant.ability` 为 nil，仍能读写 `grant.definition`。

和[实例定义](native.md#只改一个技能实例)一样，多字段可用 `grant.definition:edit(function(d) ... end)`。字段赋 nil 恢复继承，`grant.definition:reset()` 清掉整项词缀。想让下一次装备也用新值，就写 Grant。尚未被游戏授予的条目不会因此自动生效。

读档后重新获取物品和 Grant。声明、地面词缀、当前技能覆盖和已经产生的属性贡献分别恢复。Lua 表键不会跨 Session 保存。旧客户端按成功授予的链接推断顺序，避免依赖授予失败后的重复 ID 顺序。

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

**已知问题：缩容前先移走超出目标容量的物品。** 检查具体槽位，不能只看总件数。直接改公开或私有定义、清除覆盖都可能绕过游戏的溢出处理，导致物品无法访问却仍提供加成。不要依赖这种状态。需要游戏处理溢出时，预先配置不同容量的等级，再实际降级。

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
