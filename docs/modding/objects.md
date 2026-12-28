# 读写单位、技能、物品和科技

[教程首页](README.md) · [物编 API](../api/lua-runtime.md#物编-api) · [可运行的平衡包](../../examples/packages/balance/final.lua)

## 从查询开始

在 data.lua、updates.lua、final.lua 中，`data.units`、`data.abilities`、`data.items` 和 `data.upgrades` 是当前阶段的逻辑对象集合。它们包含游戏、地图和本轮已声明的类型。用四字符 ID 访问。按 ID 排序的枚举在开始时取得列表，本轮循环新建的对象应留给下一轮遍历。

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

在三个测试版本里，inherited 的基础攻击是 16。derive 使用游戏基础行，不继承对同一父 ID 的地图和 Mod 补丁。clone 复制此刻的有效覆盖，也适用于地图自定义类型。以后更改原对象不影响快照。选用未被其他包和地图占用的四字符 ID。载图时要显式提供 ID。Session 中可以省略 ID，由框架按本局已有定义分配。

## 自定义装备

把 [equipment](../../examples/equipment) 复制到 mods 下，重新载图。人族神秘藏宝室会多卖一件 Dragon Fang。下面是只加攻击的简化版，完整包还增加力量并配置库存和提示。

```lua
local damage = data.abilities.AIt6:clone("Aeq1")
damage.levels[1].Iatt = 37

local blade = data.items.rat6:clone("Ieq1")
blade.name = "Dragon Fang"
blade.gold_cost = 317
blade.abilities = {damage}
data.units.hvlt.sells:append(blade)
```

物品技能列表接收技能，商店货架接收物品。用 `data.schema.items:field("isit")` 判断当前版本是否提供初始库存字段。HP、file 等同名列会按对象家族解析。对局中用相同的对象模型编辑。下面的锻造配方在一次事务里创建新装备和独立的力量技能，把成品加入商店。

```lua
-- 在活动的 Session 回调里执行，需要完整的 equipment 示例包。
ctx.objects.edit(function(data)
    local blade = data.items.Ieq1:clone()
    local strength = data.abilities.Aeq2:clone()
    strength.levels[1].Istr = 33
    blade.name = "Dragon Fang II"
    blade.gold_cost = 619
    blade.abilities = {data.abilities.Aeq1, strength}
    data.units.hvlt.sells:append(blade)
    return blade.id
end, function(status, id)
    if status == "applied" then
        game.log("Forged " .. id)
    end
end)
```

要再次修改同一类型，在后续事务里用 `data.items[id]` 查询。若要随存档保留 ID，可用 `string.unpack(">I4", id)` 的首个返回值写入声明过的整数状态，读回时用 `string.pack(">I4", value)`。已经持有的装备、现有商店的库存和 UI 不保证即时刷新。完整的购买和读档流程见[装备存档测试](../../tests/clients/equipment-save.lua)。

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

## 自定义科技

[龙血武器](../../examples/dragonblood)展示了两种用途。把整个目录放进 mods，在新局中人族兵营可以研究符文冶金，玩家 0 自动获得龙血武器。示例使用普通单机对战地图。

```lua
local runes = data.upgrades.Rhme:clone("RZ01")
runes.levels[1].name = "Runic Metallurgy"
runes.effects[1].base = 3
data.units.hbar.researches:append(runes)
data.units.hfoo.upgrades:append(runes)
```

`researches` 是建筑可以研究的科技，`upgrades` 是影响单位的科技。二者都接收科技定义引用。旧代码中直接赋给 `ures` 和 `upgr` 的逗号字符串应改为引用数组。混合前置条件 `ureq` 仍用原始字符串。

名称、图标和提示按等级访问。效果是定义内的四个固定槽位，和等级数量无关。同一个效果码可以重复。保留槽位视图后再替换它，原视图会看到新值。

```lua
local effects = data.upgrades.RZ01.effects
local second = effects[2]
effects[2] = {kind="rlev", code=data.abilities.Arai, base=1, increment=1}
assert(second.code == data.abilities.Arai)
effects[2] = nil
assert(second.kind == nil)
```

改变 kind 或整槽赋值会清除原参数，单独写 base、increment 或 code 只改该字段。效果的参数由游戏的 UpgradeEffectMetaData 决定。例如 ratd 的 base 接收整数，rlev 的 code 接收技能，rtma 的 code 接收单位。参数表没有描述的效果仍可读取 kind。可用 `gef1`、`gba1`、`gmo1`、`gco1` 等物编字段直接访问存储值。没有效果的科技也可能通过前置条件影响游戏。

对局中在 `ctx.objects.edit` 内省略 clone 的 ID 即可生成新科技。等 `applied` 后再通过 JASS 授予玩家。新定义对所有玩家公开，授予只影响指定玩家。**发布不会重算历史贡献。** 已研究玩家和首次研究的玩家可能获得不同收益。读档时由游戏恢复已完成的研究，避免重复授予。

## 查目录

```lua
local f = data.schema.units:field("utra")
assert(f.target == "units")
for _, field in ipairs(data.schema.abilities:fields()) do
    -- field.id、field.field、field.type、field.slk
    -- field.levelled、field.column、field.wire、field.target
end
```

units、abilities、items、upgrades 支持载图和对局编辑。buffs、upgrade_effects、destructables、doodads 可查询元数据。单位和物品共用元数据表，目录按适用对象分开。目录返回独立副本。wire 表示底层编码规则，不能据此判断某值在当前地图是否合理。

仅在 Data Stage 中，更底层的 `objects.unit("hfoo"):get("uhpm")` 和 `objects.ability("AHhb"):get("Hhb1", 2, 1)` 仍可用。需要显式选择编码时，使用 `:set(field, value, type, level, column)`。这个入口由作者自己负责物编类型和取值正确性。

浏览列表只需要 ID 时，使用 `data.units:ids()` 取得排序后的快照。四个可编辑集合都支持此方法。它不会为每个 ID 创建对象代理。在当前事务继续添加对象不会改变已取出的 ID 列表。

```lua
local spell = data.abilities.AHhb
local level = spell.levels[1]
for _, m in ipairs(data.schema.abilities:fields(level)) do
    if m.type == "real" then
        local value = level[m.id]
        -- value 仍可能为 nil
    end
end
```

`schema:fields(row)` 接收当前事务内同一家族的定义或等级行。它按普通字段和等级字段的区别、技能专用代码以及字段 ID 长度过滤。返回值是描述副本，不能保证该对象已有值或所有字段都能写入。跨帧只保留 ID、描述副本和普通 Lua 值。完整示例见 [Studio](ui.md#用-studio-比较实例和公开类型)。

## 在对局中读写

[融合示例](../../examples/fusion)把步兵和火枪手合成新兵种，再让人族兵营可以训练它。配方与载图脚本使用同一套字段、引用和列表操作。后面这段代码适合写在 Session 的事件处理函数中。

```lua
local id = ctx.objects.edit(function(data)
    local rifle = data.units.hrif
    local ranger = rifle:clone()
    ranger.name = "Iron Ranger"
    ranger.life.max = rifle.life.max + data.units.hfoo.life.max
    data.units.hbar.trains:append(ranger)
    return ranger.id
end, function(status, rawcode)
    if status == "applied" then
        game.log("Ready to train " .. rawcode)
    end
end)

local hp = ctx.objects.read(function(data)
    return data.units[id].life.max
end)
```

`edit` 同步运行闭包，返回第一个结果。每次赋值立即改变本次编辑中的值。上例的 `read` 也能立即查到新类型。这时游戏可能仍不认识这个 ID。**等到完成回调收到 `applied` 才能用它创建单位、下训练订单或消耗融合材料。** 完成回调可省略，第二个参数就是编辑闭包的返回值。没有返回值时为 nil。

### 实例和公开定义

**从实例出发的定义写入只影响该实例。从 `data` 出发的写入修改公开类型。** 即使把一个实例当作集合的键，这条规则也不变。

| 实例 | 当前类型的四字符 ID | 公开物编行 |
|---|---|---|
| 单位 `u` | `u.type_id` | `data.units[u]` |
| 物品 `it` | `it.type_id` | `data.items[it]` |
| 技能 `spell` | `spell.type_id` | `data.abilities[spell]` |

在 Session 的游戏处理函数中，`data.units[u]` 和 `data.units[u.type_id]` 在同一次查询中返回同一行。集合按查询时的类型解析，变身后重新查询会拿到新类型。传入错误家族或过期实例会报错。找不到对应物编行时返回 `nil`。

```lua
local def = assert(spell.definition)
def.levels[1].mana_cost = 30

ctx.objects.edit(function(data)
    local row = assert(data.abilities[spell])
    assert(row.id == spell.type_id)
    row.levels[1].mana_cost = 100
    row.levels[1].cooldown = 8
end, function(status)
    if status ~= "applied" or not spell:is_valid() then return end
    -- 只固定了耗魔，冷却仍跟随公开定义
    assert(def.levels[1].mana_cost == 30)
    assert(def.levels[1].cooldown == 8)
    def.levels[1].mana_cost = nil  -- 重新继承，读回 100
end)
```

物编行用 `.id`，实例用 `.type_id`。旧脚本里的 `ability.id` 请改为 `ability.type_id`。`ability.class` 仍表示原生实现类。两个技能可以具有相同类型和不同覆盖，按实例保存 Lua 状态时用句柄本身作表键。

目前只有技能提供[实例定义视图](native.md#只改一个技能实例)。单位、物品可以作为集合查询键，尚未提供 `.definition`。定义与运行状态也分开，例如编辑冷却时长不会改变正在倒数的剩余时间。

### 原地转换单位

`unit.type_id` 是当前类型的四字节字符串。已有目标类型时，可以在事件处理函数中直接做进化。下面的步兵受了 50 点伤，转换后仍缺 50 点生命。

```lua
local function evolve(u)
    if u:is_valid() and u.type_id == "hfoo" then
        return u:change_type("hkni", {life = "deficit"})
    end
end
```

转换同步执行。相同 ID 直接成功，不会刷新物编。生命和魔法默认按比例调整，也可以分别指定策略，详见 [unit API](../api/lua-runtime.md#unit--单位)。目标必须已发布。新类型在完成回调中使用，先重新检查材料的存活、归属和类型，再转换宿主，成功后才消耗另一方。[融合示例](../../examples/fusion/main.lua)保留火枪手，兵营也能训练相同类型。发布和转换各自生效，后者失败不会撤回兵营配方。

**同一 Session 内，单位仍是原来的 Lua 表键。** 转换后重新查询组件和技能。原技能可能仍在，也可能已被替换或移除。用 `ability:is_attached()` 检查挂载情况。读档会创建新 Session，需要重新找到单位。示例使用整数状态记录解锁，动态定义随物编快照恢复。

临时变身可以记录原类型，在效果结束时按条件切回。下面的函数只适合本次 Session 内由 Mod 自己管理的单次效果。

```lua
local function transform(u, form)
    local original = u.type_id
    if not u:change_type(form, {abilities = "keep"}) then return end
    return function()
        if u:is_valid() and u.type_id == form then
            return u:change_type(original, {abilities = "keep"})
        end
    end
end
```

- `abilities = "keep"` 跳过普通技能列表的更新。默认的 `"update"` 可能移除临时技能，更换背包还可能导致物品离开单位。切换英雄类型时，原英雄的成长状态和可学技能可能保留。框架拒绝英雄与非英雄互转。
- 成功表示原实例已是目标类型。装备、光环等效果可能需要后续游戏更新才稳定。切回原类型也不会恢复此前的物品、技能或命令。多个效果重叠时，Mod 还需自行判定是否应当切回。
- **反复转换建议每个形态派生一次，保持其定义不变。** 游戏可能按新旧定义的差额更新实例。如果旧类型的最大生命已从 900 改为 1166，旧单位仍有 900 上限，转换到另一个 1166 类型时差额为零，它可能仍只有 900。用 `:clone()` 分配新 ID 即可，不必为每次变身创建类型。

### 事务和生命周期

- `read` 在 factory 或活动处理函数中可用。同一时刻只能打开一个视图。不能嵌套调用 `read` 和 `edit`，也不能通过只读视图赋值、派生或复制。
- `edit` 在创建、恢复、事件、定时器、帧和完成回调中可用。不要在 factory 或结束阶段写入。闭包报错时丢弃该次修改，按通常的脚本错误处理。JASS 操作、Lua 变量和游戏状态不在回滚范围内。
- 只在闭包内操作 data、单位、技能、物品和列表。跨回调保存 ID 或普通 Lua 值，下一次重新查询。已结束的视图不能再读取或修改物编字段。
- 同一 World 的各个包按实际调用顺序看到前面已成功求值的修改。下一个安全更新点一次发布这一批最终值。后写者可以改写同一字段，完成状态属于整批。完成回调中发起的编辑进入下一批。
- 当前规则集可能限制可构建的类型。比如混乱之治下可以枚举到血法师 `Hblm`，但从它派生单位会导致整批运行期编辑被拒绝。技能的限制可能到挂载时才生效，发布成功后仍要检查 `u:add_ability(id)` 的返回值。
- `rejected` 表示整批未切换原生源，下一次读取仍是原来发布的值。`fault` 表示原生发布中途失败，本局停止访问物编，需要重开。Session 结束即丢弃尚未送达的回调。
- 编辑改变类型定义。已有实例是否变化取决于游戏。不要依赖自动迁移或完整的跨对象刷新。

有一批相关字段要修改时，尽量在一次 `edit` 中完成。拆成多次仍会合并发布，但每次都要创建视图并校验草稿。需要独立的错误回滚边界时再拆分。见 [Session 基准](../../tests/benchmarks/session/README.md)。

### 动态类型

`unit:clone()` 复制当前有效定义，`unit:derive()` 使用游戏基础原型。技能和物品也支持这两种操作。省略参数时自动分配四字符 ID，使用家族前缀，英雄有独立前缀，避开已知单位、技能、物品、地图、Profile 和待提交的 ID。显式 ID 仍然可用。分配结果取决于地图和执行顺序，不要硬编码自动生成的值。

类型成功发布后，本局内不能注销、复用或换父。发布会阻塞游戏线程，[单字段修改也可能有明显停顿](../../tests/benchmarks/publication/README.md)，旧源保留到本局结束。把已知内容放在 Data Stage，运行期尽量合批，避免按帧改写。

### 存读档（实验性）

保存时只记录已成功发布的物编结果。要立即保存融合后的世界，请等到收到 `applied`，再把返回的 ID 记进持久化状态并保存。尚未提交的编辑、完成回调和 Lua 局部变量不会恢复。读档时框架会在 Session factory、`on_restore` 和读档事件之前恢复定义，不要再运行一次融合配方。读回更早的存档后，后来分配的 ID 可能再次分给其他类型。

- **兼容性**　保持同一客户端、地图、插件、包内容、版本和加载顺序，并保留独立备份。若识别到不兼容的快照，框架会跳过 Session 启动，游戏仍可能继续读档。
- **容量**　所有包共享 1 MiB 的逻辑快照预算，按压缩前的变更行和协议头计算，超出时整批返回 `rejected`。Lua 物编模型另有独立的编辑量限制。
- **长提示**　请缩短单个字段的文本。[1.24e 批量发布长提示时曾崩溃](https://github.com/seven-mile/ScriptHookWar3/issues/14)，即使总量在预算内，也不能保证游戏能处理每个字段。

[设计手册](../design/publication.md#session-物编快照)说明了恢复时机和失败处理。

## 混合前置条件

单位和科技的每个等级都可以同时要求建筑和科技。用当前物编视图里的定义作引用，数量对单位表示所需个数，对科技表示所需等级，省略时为 1。

```lua
local knight = data.units.hkni
knight.requirements = {
    {target = data.units.hhou, amount = 2},
    {target = data.upgrades.Rhme, amount = 2},
}
local nextLevel = data.upgrades.Rhar.levels[2]
nextLevel.requirements = knight.requirements
nextLevel.requirements:remove(data.units.hhou)
nextLevel.requirements:append{target = data.units.hbar}
```

赋值复制当前列表。与普通引用列表一样，按 1 起始索引读取，`remove` 删除所有匹配目标。条目是值副本，直接修改副本不会写回。用空表清除条件。无法唯一解析成单位或科技的目标保留四字节 ID，也能按 ID 移除。

底层仍是单位的 `ureq/urqa` 和科技等级的 `greq/grqc`。数量不足时沿用最后一项，结构化写入时展开为一一对应的两列。读取不会改写原始串。实际接单由游戏决定，例如失去前置建筑不保证取消已排队的研究。

## 玩家的科技进度

在 Session 里，`player.upgrades.Rhme` 代表这个玩家的人族近战武器研究。研究开始前就能访问它，同一 Session 中同一玩家和 rawcode 得到同一对象，可以用作 Lua 表键。未知科技返回 nil。读档后从玩家和 rawcode 重新取得视图。

`tech.pending_count` 读取玩家对该科技的预留数量。排队即预留，无须等到研究开始。取消事件回调内可能仍看到旧计数，移除研究建筑也可能延后释放预留。它不能告诉你哪座建筑正在研究，也不能表示进度百分比。

在支持降级的版本，把等级降到零再升回来也不保证采用新发布的效果。攻击骰数实验中，同一个玩家恢复了原有加成，首次学习的另一名玩家才获得新的加成。

例如从抽奖池选一项尚能研究的科技，直接奖励一级。让调用方决定随机数来源和没有可用选项时的补偿。

```lua
local function reward(player, roll)
    local choices = {}
    for _, id in ipairs({"Rhme", "Rhar", "Rhri"}) do
        local tech = player.upgrades[id]
        if tech and (tech.max_allowed == -1 or tech.level < tech.max_allowed) then
            choices[#choices + 1] = tech
        end
    end
    if #choices == 0 then return nil end
    local tech = choices[1 + roll % #choices]
    if tech:add_level(1) then return tech.type_id end
end
```

- `level` 是只读的已完成等级。`add_level(n)` 请求增加非负等级，`set_level(n)` 请求达到指定非负等级。操作立即生效，不模拟扣费、排队或耗时。返回值表示是否完全达成，失败后应读回实际等级。1.20e、1.24e、1.27a 不支持降低等级。即使可以降级，也不要通过反复降升来刷新旧效果。
- `max_allowed` 是原生玩家上限，允许写入 -1 或非负整数。设成 0 不撤销已生效的贡献，也不保证中止已经开始的研究。物编等级总数仍然有效。
- 在物编事务内，`data.upgrades[tech]` 与 `data.upgrades[tech.type_id]` 指向同一个公开定义。修改它不会自动重算玩家历史。新科技要等到发布回调报告 applied 才能通过玩家查询。实例操作不会随物编事务回滚，见[龙血科技](../../examples/dragonblood/main.lua)。
