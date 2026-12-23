# JASS 与实例 API

[作者首页](README.md) · [生命周期](session.md)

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

`jass.signature("Player")` 返回 `(I)Hplayer;`。缺失时返回 nil。调用时按签名检查参数数量与类型。整数为有符号 32 位，实数转成单精度，布尔量使用 true 或 false，字符串不能有内嵌零。句柄保留类型，空对象使用 nil。不能用裸整数伪造单位。签名检查不会验证对象是否已被游戏删除。

## 操作场上的单位

`jass.call` 返回的 unit 句柄直接支持属性访问。也可以用 `war3.selected_unit()` 取得本地玩家唯一选中的单位。空选和多选都返回 nil。选择是本地状态，只在单机使用。游戏处理选择变化需要时间，刚执行 SelectUnit 后请等更新再查询。

```lua
-- 在 on_frame 或 Session 计时器里调用。多次运行得到相同的基础值。
local u = war3.selected_unit()
if u and u.resolved then
    local a = u.attacks[1]
    a.base_damage = 50
    a.cooldown = 1.75
    game.log(tostring(a.base_damage))
end
```

| 属性 | 访问 | 含义 |
|---|---|---|
| `resolved` | 读 | 此刻 GetUnitTypeId 返回非零。死亡、移除及回收是不同的时刻 |
| `type_id` | 读 | 当前类型的整数 rawcode |
| `life` / `max_life` | 读写 / 读 | 当前与最大生命。写入非负有限值，游戏处理上限和死亡，写零可杀死单位 |
| `move_speed` / `default_move_speed` | 读写 / 读 | 当前与默认移速。接受 0–522，地图规则和修正会影响实际速度 |
| `attacks[1]` / `attacks[2]` | 读 | 主、副武器槽位的实时视图。槽位存在不代表攻击已启用或目标合法 |
| `a.base_damage` / `a.cooldown` | 读写 | 基础伤害为 0–1000000 的整数，基础攻击间隔为 0.1–3600 秒 |
| `a.dice` / `a.sides` | 读 | 伤害骰子的数量和面数 |

每次读写武器属性都会重新查询实例。修改 `a.base_damage` 会立即写入，替换临时数组中的元素只会改变那个 Lua 表。没有可访问的攻击组件时，访问其字段会报错。未知字段、只读字段写入、参数越界也会使脚本报错。

单位由游戏管理。RemoveUnit 后请立即丢弃你持有的句柄和武器视图。即使 `resolved` 暂时为 true，也不要再使用它们。查询不到类型时，除 `resolved` 外的属性访问会报错。句柄不能作为持久化身份，读档后应在新 Session 重新取得。实例写入是否随存档恢复由游戏决定。

可运行的 [field-medic](../../examples/field-medic) 每秒给单选的己方受伤单位恢复 25 点生命。将整个目录复制到 mods 即可。它使用模拟时间，暂停时停止治疗。

## 兼容的主武器快照接口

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
