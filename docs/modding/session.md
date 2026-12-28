# 行为、计时器与存档

[教程首页](README.md) · [完整计数器](../../examples/counter/main.lua) · [API 参考](../api/lua-runtime.md)

## 写一个 main.lua

下面的包每隔一分钟推进一波，并在当前 Session 每五秒报告进度。把它放在带有独立 ID 的包内。它无需 data.lua。

```lua
return function(ctx)
    local player = ctx.game.player(0)
    ctx.session.every(5, function()
        game.log("player " .. player:id() .. " wave " .. state.wave)
    end)

    return {
        schema = 1,
        fields = { wave = 1 },
        on_create = function()
            state.wave = 0
            game.every(60, "advance")
        end,
        on_restore = function()
            game.log("restored wave " .. state.wave)
        end,
        actions = {
            advance = function()
                state.wave = state.wave + 1
            end,
        },
    }
end
```

main.lua 可以返回一个 Session factory。它在当前 Session 建立时运行一次，返回描述表。也可以直接返回描述表。factory 可捕获玩家等早期可用的对象，不能在这里读取持久化 state。上例在计时器闭包里同时使用捕获的玩家引用和已恢复的状态。

## 把工作放在正确的生命周期

| 入口 | 适合做什么 |
| --- | --- |
| factory | 准备闭包、局部缓存和 Session 计时器 |
| on_create | 本包首次加入 World 时初始化字段、注册需要保存的计时器和事件 |
| on_restore | 恢复已有状态后重建临时缓存 |
| actions | 处理游戏保存的具名动作 |
| on_frame | 在游戏线程进行短小的逐帧工作 |
| on_ui | 在普通帧之后绘制[本地即时界面](ui.md)，设备未就绪时可能跳过 |
| on_end | 清理脚本侧资源，不能再操作游戏世界 |

读档时引擎可能在第一帧前触发已保存的 action。对应包先执行 on_restore，再进入该 action。不要假设另一个包已跑过第一帧。on_create 也可能发生在首次向旧存档添加该包时。如果安装时事件已发生，不会补发。

## 两种时间

`ctx.session.every(seconds, function)` 接受闭包，使用游戏模拟时间。它随 Session 丢弃，读档后重新注册并从头计时。只用它时无需额外写空的 on_frame。

`game.every(seconds, "advance")` 创建游戏拥有的计时行为，名称必须出现在 actions 中。只在 on_create 注册。读档后由游戏恢复进度，再绑定当前动作实现。类似地，可以使用 `game.on_loaded("name")` 监听游戏载入。不要在 on_restore 重复注册。

## 状态与版本

schema 是正整数。fields 把名字映射到互不重复的正整数编号。state 中现有协议只支持有符号 32 位整数，未写字段读作零。保持编号和含义稳定。改名可以保留编号。不要复用已保存的编号表示另一种意义。schema 不兼容会使相应状态不可用。

保存第 3 波，继续推进到第 5 波，再读档，state.wave 应恢复为 3。Lua 局部变量、模块返回值和闭包会重新建立。游戏重新载入时读取当前磁盘上的数据包，存档不会带回一份旧代码。保留所需包、资源、类型 ID 和具名 action。清单版本检查只处理当前包之间的依赖，不能保证旧档兼容。

[Session 物编事务](objects.md#在对局中读写)使用独立的[物编快照](objects.md#存读档实验性)。保存分配到的 ID 即可，读档时不要重新创建该类型。

## 何时离开 SDK

Session 提供 `jass.signature(name)` 和 `jass.call(name, ...)`。可以检查 native 是否存在并按签名传参。仍需作者了解游戏阶段和调用上下文。签名正确并不保证引擎在任何时刻都允许该操作。不要从数据入口调用 JASS。详见 [JASS 与实例 API](native.md)。
