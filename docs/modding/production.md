# 建筑的生产队列

[队列参考](../api/lua-runtime.md#queue--生产队列) · [Production Inspector](../../examples/ui/production/main.lua) · [融合兵种量产](../../examples/fusion)

在普通单机人族地图同时加载两个示例。选兵营，在训练步兵和火枪手时查看队列。融合解锁后输入 `-batch`，再取消中间一个 Iron Ranger。切到祭坛，试试查看复活中的英雄。

## 谁能生产、谁在排队、谁预留了科技

- 物编 `data.units.hbar.trains` 和 `researches` 描述兵营能接什么订单。
- `barracks.queue` 是这一个建筑的生产组件。没有该组件时为 nil。有组件也可能因为资源、人口或前置条件而拒单。
- 玩家科技状态跨建筑汇总。要找哪座建筑占了某项研究，需要看各自的队列。

训练、研究和英雄复活共享队列。这里不包括移动等连续命令、商店库存或建筑自身升阶。下单仍使用游戏命令。下面假定已经在物编事务的回调中确认了 `applied`，且 id 为返回的四字节兵种 ID。

```lua
local q = barracks.queue
if q and q.count < q.capacity then
    local raw = string.unpack(">I4", id)
    local accepted = jass.call("IssueImmediateOrderById", barracks, raw)
    if accepted then game.log("Order accepted") end
end
```

接受订单到完成生产之间，游戏还可能暂停、取消或等待出口。进度只描述队首当前一轮计时。完成与否要看实际游戏事件。

## 读快照，按当前位置取消

```lua
local q = altar.queue
if not q then return end
for i, e in ipairs(q.entries) do
    if e.kind == "revive" and e.hero == targetHero then
        q:cancel(i)
        break
    end
end
```

每次读取 `entries` 都复制一份普通 Lua 数组。第 1 项是队首，后面是等待者。编辑 Lua 表不影响游戏。训练看 `type_id`，研究还给出目标 `level`。同类英雄可以同时复活，用 `hero` 比较实例。它仍是正常单位引用，英雄被移除后遵循一般失效规则。

位置会压紧，连续两单相同兵种也没有可供脚本追踪的订单身份。跨帧保留行号可能撤掉另一单。点击时重新读取，取消后停止遍历或取新快照。读档后从本次 Session 的建筑重新读取，别把行号和旧句柄写进持久状态。

`q:cancel(i)` 立即调用游戏，退款、预留和后续开工事件由游戏处理。返回 true 只表示已发起这次原生取消。回调可以在调用返回前运行，此时读到的可能是中间状态。同一队列的嵌套 `cancel` 返回 false，另一座建筑可以取消。即使 A 取消触发 B 取消，B 的回调也不能再取消 A。这条保护只覆盖该接口的调用栈，不拦截地图脚本或原生下单。若要清理多项，每次调用后重新核对宿主和目标。
