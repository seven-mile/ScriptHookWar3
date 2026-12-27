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

## 只读地图脚本

在 JASS 地图的 Session 中，用原始名称查找全局变量，包括地图与库中的声明。下例适合放在 `on_create` 或 `on_restore` 中。Data Stage 和 `on_end` 没有可读的脚本环境。

```lua
local globals = jass.vm.globals
local score = globals.udg_Score
if score and score.type == "integer" and score.is_array then
    game.log(tostring(score.value[0]))
end
for name, var in pairs(globals) do
    if name:sub(1, 4) == "udg_" then
        game.log(name .. " " .. var.type)
    end
end
```

- 按名称精确查找，缺失返回 nil。描述符提供 `name`、`type`、`is_array` 和 `value`。保存描述符或数组视图后再次读取，看到的是当前值。保存标量只会得到当时的值。
- `type` 是标量或数组元素的粗类型。支持 integer、real、boolean、string。handle、code 或未知类型只能查元数据，不能拿到原始地址或整数句柄。
- 数组视图按 JASS 下标访问，从 0 开始。只接受 Lua 整数。负数、超出当前存储范围或未分配元素返回 nil。读取不会扩容，也不会模拟 JASS 的默认值。数组视图不提供长度或遍历。
- 目录和视图只读，不能写回地图。每次读档重新按名称获取，不保存跨 Session 引用。这里没有原生 Lua 地图的符号保证。

用 `jass.vm.functions` 查询已编译的 JASS 函数。目录同样支持 `pairs` 和名称索引，覆盖地图函数和脚本库。查询不分配 code 槽位。

```lua
local f = jass.vm.functions.main
if f and f.parameters then
    game.log(f.name .. "(" .. table.concat(f.parameters, ", ") .. ") -> " .. f.returns)
end
```

`parameters` 每次返回按声明顺序排列的 Lua 数组快照，从 1 开始。没有参数时得到空表。无返回值的 `returns` 是 `"nothing"`。参数或返回值中的 unit、player 等只能识别为 `"handle"`。若无法识别声明，保留名称，两个签名字段都为 nil。这里没有调用接口。查询游戏 native 的完整签名仍用 `jass.signature`。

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

## 从句柄读取实例

取得句柄后就能访问对应类型的成员。用 `kind` 判断具体类型，用 `is_a` 判断能否作为某个类型使用。例如单位、地面物品和可破坏物都有 `widget.current_life`。未知成员会报错，请先判断类型。

```lua
-- 放在 Session 计时器或动作中
local obj = selection.focus()
if not obj or not obj:is_valid() then return end
if obj:is_a("widget") then game.log(tostring(obj.current_life)) end
if obj.kind ~= "unit" then return end

local move = obj.movement
if move then
    assert(rawequal(move.unit, obj))
    assert(rawequal(move, obj.movement))
    game.log(string.format("基础 %.0f，当前 %.0f", move.base_speed, move.speed))
end
```

`move` 可以保存在闭包里。读取 `move.base_speed` 时取得该单位移动组件此刻的基础值，`move.speed` 则包含游戏计算的加成和限制。把任意一次读取结果赋给局部变量，得到的数字不会跟着变化。

生命值只读。实例字段在 on_create、on_restore、动作、逐帧和计时器等处理函数中访问。factory 可以取得玩家和检查类型，但不能读取实例字段。on_end 中只能检查类型，`is_valid()` 返回 false。

跨帧访问时先用 `obj:is_valid()` 确认 Agent 仍有效，再取 `obj.movement`。没有可用的移动组件时得到 nil。读取一个已经失去组件或所属单位的旧视图会报错。组件和句柄都只在当前 Session 使用，读档后重新查找单位并取得视图。完整示例见 [Selection Inspector](../../examples/selection/main.lua)。

## 枚举能力与缴械

```lua
local u = selection.focus()
if not u or u.kind ~= "unit" then return end

for _, a in ipairs(u:abilities()) do
    game.log(string.format("%s (%s)  %d / %d",
        a.type_id, a.class, a.disable_count, a.hide_count))
end
```

`u:ability("Aihn")` 取第一个精确匹配的实例。要找所有背包实现，用 `u:abilities_of_class("AInv")`。两把攻击之爪可以提供两个同 ID 的独立实例，`u:abilities("AIt6")` 会保留两者。不要依赖顺序。用能力对象作 Lua 表键，同一 VM 内的施法事件可通过 `jass.call("GetSpellAbility")` 取回同一键。

```lua
local attack = u.attack
if not attack then return end
local a = attack.ability
if not a:disable() then return end

-- 稍后在同一 Session 的处理函数中，对保存的 a 调用一次
a:enable()
```

`attack` 跟随单位的攻击槽。`a` 指向当时的能力，替换后不会自动指向新实例。卸载与失效可能发生在不同帧，检查挂载关系用 `a:is_attached()`。失效或卸载后调用禁用与恢复方法返回 false。

| 增加一层 | 撤销一层 | 影响的计数 |
| --- | --- | --- |
| `a:disable()` | `a:enable()` | 禁用 |
| `a:hide()` | `a:show()` | 隐藏 |
| `a:disable(true)` | `a:enable(true)` | 禁用和隐藏各一层 |

两个计数独立叠加。先隐藏再禁用，调用 `show()` 只撤销隐藏，能力仍被禁用。两种隐藏方式共用同一计数，`show()` 成功时可能还有其他隐藏层。若任一待减计数为零，`enable(true)` 返回 false，两个计数都不改。

隐藏会影响玩法。六端实测，单独隐藏步兵的移动或举盾能力也会阻止相应命令。隐藏一把攻击之爪的被动能力后，两把爪子的攻击加成仍然生效。禁用也不保证撤销已有加成。玩家权限等因素还会单独限制操作。

计数与游戏、其他 Mod 共享。只撤销自己成功添加的层，参数保持一致，不要循环减到零。读档会恢复计数，Lua 局部变量和句柄则随旧 Session 结束。跨读档玩法需要自行保存操作状态并确认目标身份，避免重复禁用或误恢复替换后的实例。

[Selection Ability Inspector](../../examples/abilities) 在单机选择单位时显示能力列表。对同一存活单位输入 `-disarm` 和 `-rearm` 练习成对操作。示例直接修改当前选中单位的计数，不记录谁添加了哪一层。

## 给现有单位添加技能

直接用已发布的四字节物编 ID。添加返回本次挂载的能力对象。若已经有同 ID 的技能，返回 nil。要使用现有能力，先查 `u:ability(id)`。移除时持有那个实例，避免旧回调误删后来重新添加的技能。

```lua
local spell = u:add_ability("AHbz")
if spell then
    assert(spell == u:ability("AHbz"))
    assert(spell:remove())
end
```

也可以在对局中派生一个零耗魔的召唤技能。下例在发布完成后挂到原有步兵上，并让它随单位变成火枪手。

```lua
ctx.objects.edit(function(data)
    local water = data.abilities.AHwe:clone()
    water.levels[1].mana_cost = 0
    return water.id
end, function(status, id)
    if status ~= "applied" or not u:is_valid() or u.type_id ~= "hfoo" then return end
    local spell = u:add_ability(id)
    if not spell or not spell:add_permanence() then return end
    local changed = u:change_type("hrif")
    if spell:is_attached() then
        spell:remove_permanence()
        if changed then jass.call("IssueImmediateOrder", u, "waterelemental") end
    end
end)
```

- 永久性按实例计数。增加两次、撤销一次还剩一层。只撤销自己增加的层数。降到零后，技能仍在，后续更新技能列表的转换可能移除它。`abilities = "keep"` 对整次转换跳过普通列表更新。显式 `spell:remove()` 也能移除带永久层的技能。
- 同一原生类可有多个物编 ID，游戏订单仍可能冲突。移除要求单位上只有一个该 ID 的实例。失效或脱离挂载后，三个修改方法都返回 false。存读档后通过新 Session 的单位和保存的物编 ID 重新查找技能，避免重复增加已经恢复的层数。

### 挂载条件

`add_ability` 适用于能独立挂载的单位技能。能从单位上查到某个能力，并不保证它可以独立安装。当前按操作区分以下边界。

- 物编标为物品技能的能力由装备管理。可以编辑已授予实例的定义，不能通过单位的添加或移除操作管理它。
- 攻击、移动、英雄和种族建造尚未验证能通过通用接口完整拆装，当前不开放独立挂载、卸载、调级或私有定义。
- [背包](inventory.md)可独立挂载，但一个单位只能有一个。已有背包时不能再装，哪怕它的容量为零。背包不开放永久性修改。非英雄使用某些物品可能导致旧客户端崩溃。

挂载成功后，使用技能仍受等级、魔法、科技、命令和目标限制。英雄的可学技能列表也不会自动改变。

## 技能等级、耗魔与冷却

`ability.level` 跟随当前实例。使用 `set_level` 让游戏逐级升级或降级，返回实际达到的等级。它和 `remove()` 都要求游戏能按物编 ID 唯一定位到该实例。英雄学点、可学技能列表仍由游戏的学习流程处理。

```lua
local a = u:ability("AHwe")
if a and a:set_level(2) == 2 then
    game.log(("耗魔 %d，冷却 %.1f 秒"):format(a.mana_cost, a.cooldown))
    if a.cooldown_remaining > 3 then
        a:start_cooldown(3)
    end
end
```

**一次施法涉及两个时间。** `cooldown` 是当前等级配置的时长。`cooldown_remaining` 是这个实例正在倒数的游戏秒数。只想让它马上可用，可以用 `a:end_cooldown()` 结束倒计时。魔法不足、禁用、其他命令限制仍会阻止施法。攻击组件使用 [weapon.cooldown](../api/lua-runtime.md#weapon--武器槽)，普通法术之外的能力可能没有这些字段。

### 修改下一次施法的参数

要修改所有使用同一 ID 的技能，用[物编事务](objects.md#在对局中读写)。下一次发布后，未覆盖的字段会跟随公开定义。

```lua
ctx.objects.edit(function(data)
    local row = data.abilities[spell].levels[spell.level]
    row.mana_cost, row.cooldown = 25, 8
end)
```

六端实测中，召唤水元素在施法后升降级，已有倒计时继续走。保留技能的变身和物编发布也没有重启它。读档恢复了存档时的等级与计时。其他技能可能有共享冷却、被动或特殊订单逻辑，面板读数无法保证施法成功。

### 只改一个技能实例

给一个英雄的水元素减耗，保留其他英雄的技能和后续全局冷却调整。这里的 `spell` 是已经挂载的技能句柄。

```lua
local def = assert(spell.definition)
local level = def.levels[spell.level]
level.mana_cost = math.max(0, level.mana_cost - 10)
game.log(tostring(level.mana_cost)) -- 立即读回新定义
```

这里固定的是算出的数值。即使写入值恰好等于当前公开值，也表示此字段以后独立取值。赋 `nil` 让这一级的耗魔重新继承当前公开值。调用 `def:reset()` 清除这个技能的全部覆盖，包含其他 Mod 写入的覆盖。

一次改几个参数时可以只构造一次。回调内通过传入的视图读写，后面的语句会读到前面的赋值。

```lua
def:edit(function(d)
    local one = d.levels[1]
    one.mana_cost = 30
    one.mana_cost = one.mana_cost + 1
    one.cooldown = 8
end)
```

回调正常结束时同步绑定。发生 Lua 错误时丢弃这批定义写入。直接调用的游戏操作不会随之撤销。请在公开物编的完成回调里编辑刚发布的技能，避免在 `ctx.objects.edit` 回调中混用两层写入。

- 复用物编别名和四字符字段 ID，如 `mana_cost` 与 `amcs`。写入范围为已有等级中可解析的 AbilityData 数值和布尔字段。不能改等级数、名称、图标、引用列表或创建类型。
- 背包支持私有定义，[缩容和权限修改](inventory.md)不会自动迁移物品。其余受限组件、无法解析的定义和已有原生私有副本返回 `nil`。避免与原生 Blz 实例参数写入混用。移除技能后旧视图失效，重新挂载同 ID 的新技能不会接手旧覆盖。
- **定义生效时间由游戏决定。** 改冷却时长不会重启倒计时。改攻击之爪的 `Iatt` 不会自动替换已生效的攻击加成。读档也不会强制刷新。要改正在运行的计时，用 `spell:start_cooldown` 或 `spell:end_cooldown`。
- 每次提交需要构造或复用原生记录并更新存档快照。适合升级、掉落或构筑选择时修改，避免逐帧更新。存档恢复覆盖后，重新获取技能句柄即可。

## 修改移速

```lua
local u = selection.primary()
local m = u and u.movement
if not m then return end
m.base_speed = 300
m:add_speed(0.125)
game.log(string.format("基础 %.0f 固定加成 %.0f 倍率 %.3f 有效 %.1f",
    m.base_speed, m.bonus_speed, m.speed_multiplier, m.speed))
```

普通移动时可以先算 `(base_speed + bonus_speed) * speed_multiplier`，再由游戏应用限制。以本仓库的单机用例为例，一双速度之靴加 60，两双仍加 60。上例穿鞋后算得 405，实际 `speed` 为 400。即使触顶，倍率仍是 1.125。需要有效读数时直接取 `speed`，它不表示寻路中的实际位移。

改变基础值会保留倍率。想撤销自己添加的 12.5 个百分点，可以在同一组件上调用一次 `m:add_speed(-0.125)`。它和游戏技能共用倍率，可能有浮点误差。框架不跟踪来源，也不会在效果到期时自动撤销。

## 修改实例的战斗属性

在单机游戏的动作或计时器中，给 Tab 高亮小队增加攻击和护甲。完整的 [Combat Inspector 与精英部队](../../examples/combat) 只处理自己还活着且有启用武器的单位。输入 `-elite` 晋升一次，重复输入会叠加。不要在多人同步逻辑里根据本地选集修改世界。

```lua
for _, u in ipairs(selection.subgroup()) do
    local a = u.attack
    if a and (a.weapons[1].enabled or a.weapons[2].enabled) then
        a:add_base_damage(10)
        a:add_bonus_damage(5)
        a:add_speed(0.25)
        u.defense:add_armor(3)
    end
end
```

攻击组件可能为空。存在时 `a.weapons` 固定有两个槽，包括未启用的槽。用 `w.enabled` 检查武器标志。组件上的整数增量作用于两槽，在单个武器上调用则只修改该槽。攻速倍率由两槽共享，`0.25` 表示加 25 个百分点。

```lua
local u = selection.focus()
if not u or u.kind ~= "unit" or not u.attack then return end
local w = u.attack.weapons[1]
local before = w.base_damage
w:add_base_damage(5)
w.cooldown = 1.75
w.range = 350
assert(w.base_damage == before + 5)
game.log(string.format("%d–%d  %.2fs", w.min_damage, w.max_damage, w.interval))
```

### 读数和写入

- `base_damage` 是当前实例的基础通道，可能已包含英雄主属性。`bonus_damage` 是装备、技能等贡献的额外通道。两者都只读。用增量参与游戏记账，例如攻击爪加 15，脚本再加 7，卸下爪子后仍有脚本的 7。
- `base_min`、`base_max` 计入骰子。`min_damage`、`max_damage` 还计入额外通道。伤害结算另受目标护甲等因素影响。读取 `defense.armor` 得到当前护甲合计。`invulnerable` 查询当前无敌标志。
- `cooldown` 与 `range` 可赋值。射程不改变索敌半径，间隔修改也不承诺重排已排定的攻击。`interval` 使用游戏为该武器计算的受限倍率。实际命中时间还受转向、移动、动画和弹道影响。
- 增量即时执行，不创建自动撤销的效果。想移除一笔贡献，需要记录并提交相反增量。跨变身、移除或读档不要假定原来的贡献仍在。实例修改不改变未来训练单位的物编定义。

### 迁移主武器脚本

旧的 `war3.weapon1(u)` 快照改为 `u.attack.weapons[1]` 实时视图。要跨操作保留旧读数，请先取出数字。旧冷却写入改为 `w.cooldown = seconds`。要把当前基础通道调整到目标值，可用 `w:add_base_damage(target - w.base_damage)`，之后游戏仍会继续叠加其他来源。完整字段和参数范围见[运行时参考](../api/lua-runtime.md#attack--攻击)。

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
