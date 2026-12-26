# 单位和物品的实例表现

把 [Selection Appearance Inspector](../../examples/appearance) 复制到 mods 目录。单机选择单位或地面物品，输入 `-gold` 染色并放大，输入 `-look` 重新查看。可以把两件相同的药水放在一起，只对其中一件操作。

```lua
local obj = selection.focus()
local a = obj and obj.appearance
if a then
    a.model = [[units\human\Knight\Knight.mdl]]
    a.scale = 1.75
    a.color = {r = 137, g = 77, b = 43}
    a.alpha = 171
end
```

这些写入同步作用于当前实例。物品换成骑士模型后仍是物品，所属类型、能力和碰撞不变。需要修改整个类型时，在物编事务里访问 `data.items[obj]` 或 `data.units[obj]`。

## 该读哪一个值

- `color` 和 `alpha` 是基础 RGB 和不透明度。颜色表是副本，改完要整表写回。0 全透明，255 完全不透明。
- `effective_color` 和 `effective_alpha` 是当前 Sprite 的值。它们可能随本地视野和状态变化，也可能要等游戏下一次刷新才变化。不要用它们驱动同步玩法。屏幕像素还受模型材质和光照影响。
- `model` 返回引擎记录的模型路径，可能以 .mdl 或 .mdx 结尾。只使用已知存在且适合目标的资源。读到路径不能证明模型已成功渲染。换模型可能重置缩放和动画，建议先设模型。
- `scale` 是当前视觉缩放。游戏重建表现时可以改写它。视图跟随所属 Agent，每次访问重新定位 Sprite。没有 Sprite 时取视图得到 nil，原视图在所有者失效或 Sprite 缺失时访问会报错。

## 谁负责恢复

单位的基础 RGBA 交给游戏。原生 SetUnitVertexColor、变身或其他 Mod 都可以改写它。实测基础 alpha 为 171 时，幽灵能力 Agho 可让当前 alpha 变成 127，移除后可能停在 255，隐藏再显示才恢复 171。

物品默认取类型颜色。写 alpha 只覆盖 alpha，后续类型染色仍可传播。写 color 固定该实例的 RGB，写入和当前值相同的颜色也算覆盖。覆盖随物品身份存档，物品消亡后不传给复用槽位的新对象。每次写入需要保存物编快照，受共享预算限制，失败时报错，建议用于装备定制等低频场景。

模型、缩放与单位颜色沿用游戏自身存档行为，框架不会逐帧重放。六端地面物品与步兵换骑士模型后均通过原地读档对照。背包、死亡、形态切换等后续游戏行为仍由引擎决定。

[字段参考](../api/lua-runtime.md)

## 拍一个定格镜头

在示例里选中可移动单位，输入 `-pose`，再命令它走开。模型会留在原处，实际单位仍可以移动、战斗。输入 `-follow` 恢复跟随。选取与下达命令可能受视觉错位影响，做过场时建议保留原来的单位引用。

```lua
local a = unit.appearance
local pos = a.position
pos.z = pos.z + 80
a.position = pos
a.rotation = {yaw = 75, pitch = 25, roll = -45}

-- 过场结束时，在同一实例上执行
a:follow()
```

- `position` 是 Sprite 的世界坐标。它包含模型原点与地形的影响，可能与 GetUnitX/Y 不同。只想移动单位或物品，请使用对应的游戏命令或 SetUnitPosition / SetItemPosition。
- `rotation` 使用度数。yaw 绕 Z 轴，正 pitch 抬头，roll 绕模型前向轴。写入范围分别为 ±360、±90、±360。读回角度会归一化，垂直时选择 roll 为零的等价姿态。
- 两个 getter 返回独立副本。移动单位写哪一项，哪一项就停止原生跟随。即使把原值写回，也会固定对应通道。另一个通道保持原样。遇到未知的更新回调会拒绝覆盖。
- `follow()` 为有移动组件的单位恢复位置和旋转跟随，下一次游戏更新才可见。重复调用可以成功。静态建筑和物品没有同一套跟随机制，返回 false。需要恢复静态模型时先保存原姿态。地面物品位置可能在下一帧就被覆盖，SetItemPosition 还会重新贴地并调整旋转。

## 播放模型序列

```lua
local anim = obj.appearance.animation
for _, seq in ipairs(anim:sequences()) do
    game.log(string.format("%d %s %.2fs", seq.index, seq.name, seq.duration))
end
if anim:play("attack") then
    anim:queue("stand")
end
```

示例的 `-play` 执行同样的请求。按名字先匹配完整名称，忽略 ASCII 大小写，再取首个带编号的变体，例如 Attack - 1 或 Attack -1。不会把 Attack Defend 当成 Attack。也可以传模型的零基序列索引。Lua 列表从 1 开始，要播放某一行请传它的 `index`。模型变化后请重新枚举。

这两条指令只安排表现。播放攻击动画不会发出攻击命令。移动、攻击、施法都可能打断队列，循环动画也可能让下一段一直等待。返回 true 表示已提交请求，不能用序列时长推算伤害或施法的生效时刻。需要请求待机时用 `play("stand")`，模型没有匹配项时返回 false。

`anim.rate` 对单位使用 SetUnitTimeScale 的基础倍率，对物品直写当前速率。`anim.effective_rate` 读取当前 Sprite 倍率。步兵基础值设为 0.625 的六端对照中，行走时读到约 1.286，攻击阶段读到 0.625 和 1.0。该属性不能替代移速、攻击间隔或技能冷却。

在 1.24e 和 1.31 x64 的原地读档实验中，单位基础倍率和物品倍率都恢复为 0.625，固定姿态重新按世界状态生成。框架不保存姿态、播放进度或队列。

## 挂点与特效

给步兵右手挂一枚标记。像 `hand,right` 这样的标签由游戏解析，动画、走动和视觉姿态变化时，挂点随模型骨骼一起运动。无需每帧同步坐标。

```lua
local J = jass.call
local marker = [[Abilities\Spells\Other\TalkToMe\TalkToMe.mdl]]
local fx = u.appearance:attach("hand,right", marker)
if fx then
    u.appearance.model = [[units\human\Knight\Knight.mdl]]
    if not fx:reattach() then
        J("DestroyEffect", fx)
        fx = nil
    end
end
```

- `attach` 直接查询当前表现对象，不追加物编里的附加挂点属性。标签用英文逗号分隔，允许 1 到 10 段 ASCII 字母或数字，统一转小写。每段只取前四字节，所以同前缀的名字可能指向同一个挂点。要检查菜单选项可用性，调用 `appearance:has_attachment(point)`。直接创建时只需判断返回值。
- 模型有动画不保证对象能解析挂点。实测地面药水换成骑士模型后，仍可能没有 `overhead`。挂点缺失时返回 `nil`。挂载成功也不保证资源存在或在当前视野可见。
- `fx.target` 按原始目标的 Agent 身份查询。换模型或 `change_type` 后目标可以没变，旧挂点编号却已经失效。需要继续跟随时主动调用 `fx:reattach()`。缺少目标或挂点时返回 `false`，由调用方决定保留还是销毁。
- 游戏存档记录挂载关系，读档时重新解析标签。Lua Session 会重建，普通局部变量里的句柄不会随之恢复。不要无条件在读档回调里再创建一份。
- 移除目标可能留下特效。用完时调用 `J("DestroyEffect", fx)`，之后停止使用该句柄。死亡动画期间 `fx:is_valid()` 可能仍为真。

地面特效和挂载特效也可以作为父对象。下面把标记挂到一个骑士特效上。多层关系建议从父到子重挂，从子到父销毁。

```lua
local knight = J("AddSpecialEffect", [[units\human\Knight\Knight.mdl]], 0, 0)
local sign = knight and knight:attach("overhead", marker)
-- 场景结束时
if sign then J("DestroyEffect", sign) end
if knight then J("DestroyEffect", knight) end
```
