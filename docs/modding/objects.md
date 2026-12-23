# 读写单位和技能

[教程首页](README.md) · [可运行的平衡包](../../examples/packages/balance/final.lua)

## 从查询开始

在 data.lua、updates.lua、final.lua 中，`data.units` 和 `data.abilities` 是当前阶段的逻辑对象集合。它们包含游戏、地图和本轮已声明的类型。用四字符 ID 访问。按 ID 排序的枚举在开始时取得列表，本轮循环新建的对象应留给下一轮遍历。

```lua
for id, unit in pairs(data.units) do
    local hp = unit.life.max
    if hp and hp > 0 and unit.isbldg == false then
        unit.life.max = math.floor(hp * 1.25)
    end
end
```

字段可能没有填写。上面的 hp 判断处理缺失，hp > 0 单独排除零。Lua 把数字零视为真。布尔属性则读写 true 和 false。未知字段、错误的引用家族和不适用的技能列会拒绝本次求值。

## 三种名字，一次写入

```lua
local k = data.units.hkni
local life = k.life
local before = life.max
k.uhpm = before + 10
assert(k.hp == before + 10 and life.max == k.uhpm)
```

uhpm 是字段 ID，HP 是物编源列，life.max 是便于阅读的别名。字段 ID 区分大小写，未冲突的源列可以忽略大小写。life 保留对当前对象的访问，before 是读取时的数值。两个包依次写同一字段时，后写的值生效。如果后一个包想加成已有结果，必须先读取它。

## 原型还是快照

```lua
local base = data.units.hrif
base.attacks[1].base_damage = 100
local inherited = base:derive("hZ81")
local copied = base:clone("hZ82")
base.attacks[1].base_damage = 200
assert(copied.attacks[1].base_damage == 100)
```

在三个测试版本里，inherited 的基础攻击是 16。derive 使用游戏基础行，不继承对同一父 ID 的地图和 Mod 补丁。clone 复制此刻的有效覆盖，也适用于地图自定义类型。以后更改原对象不影响快照。选用未被其他包和地图占用的四字符 ID。目前普通 Lua 包在载图时声明新类型。运行期注册仍是 Adapter 内部能力，尚未开放给 Session。

## 编辑列表和多级技能

```lua
local barracks = data.units.hbar
local recruit = data.units.hfoo:derive("hZ83")
barracks.trains:append(recruit)
assert(barracks.trains[#barracks.trains] == recruit)

local heal = data.abilities.AHhb.levels[2]
assert(heal.Hhb1 == heal.DataA)
heal.Hhb1 = heal.Hhb1 + 50
```

用 append、remove 或整表赋值编辑受支持的引用列表。重复追加会产生重复项，remove 会删除所有匹配项。技能等级从 1 开始。修改某一列不会自动增加可学习的等级数。DataA 的含义取决于技能身份，不能跨技能假定统一含义。

## 查目录

```lua
local f = data.schema.units:field("utra")
assert(f.target == "units")
for _, field in ipairs(data.schema.abilities:fields()) do
    -- field.id、field.field、field.type、field.slk
    -- field.levelled、field.column、field.wire、field.target
end
```

六个目录为 units、abilities、buffs、upgrades、destructables、doodads。物品与单位共用元数据。当前只有单位和技能支持对象编辑。目录返回独立副本。wire 表示底层编码规则，不能据此判断某值在当前地图是否合理。

更底层的 `objects.unit("hfoo"):get("uhpm")` 和 `objects.ability("AHhb"):get("Hhb1", 2, 1)` 仍可用。需要显式选择编码时，使用 `:set(field, value, type, level, column)`。这个入口由作者自己负责物编类型和取值正确性。
