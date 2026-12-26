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
