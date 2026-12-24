# Session、持久状态和回调

[设计首页](README.md) · [Lua 写法](../modding/session.md)

## 为什么有两个启动入口

[更新钩子](../../src/engine/classic/session.cpp)转发原生更新，确认存在可用脚本 VM，再执行字符串转换探针。首次通过后启动各包，此后逐帧分发。读档时游戏可能在这一步之前分发 EVENT_GAME_LOADED。等到首次帧才登记脚本会丢掉该事件。

[回调桥](../../src/engine/classic/jass/callback.cpp)负责原生 code 槽和名称之间的往返。[分发器](../../src/runtime/mod.cpp)将槽恢复与脚本执行分开。[物编快照](publication.md#session-物编快照)在回调表读入时直接恢复。ObserveSlot 只暂存状态和动作身份。RestoredAction 返回的闭包在实际调用时才 Prepare，按当前计划建立 Lua 环境，应用暂存的槽，再解析包和动作名。普通启动同样经过 Prepare。已启动的包不会重复启动。

以回归包为例，存档时整数为 42，随后第一帧修改为 77。原地读档后应按以下顺序发生。

1. 旧 Session 清理，地图重新求值。
2. 恢复槽标识与存档里的状态句柄。创建新的 Session VM，重新执行 factory。
3. 先调用该包的 on_restore，再执行 loaded 动作，两者都看到 42。
4. 更新探针通过，普通启动补齐尚未启动的包。第一帧再写入 77。

这个顺序约束只针对当前动作所属包。其他包是否已经进入 on_restore 由引擎分发时机决定。Starting 状态允许同步触发的动作重入，避免重新初始化同一包。

## 状态与身份

- marker 将包 ID 与游戏持有的状态句柄关联。动作槽引用包 ID 和动作名。地址、Lua 函数对象、引用编号都不能作为跨读档身份。
- [状态后端](../../src/engine/classic/state_store.cpp)在支持的客户端使用 Hashtable，较老版本使用 GameCache。只随游戏存档保存，不主动写出战役 GameCache。读取前核对标记、schema 和包 ID。
- 观察到已保存动作但缺少有效状态、marker 冲突或 schema 不匹配时，该包不能假装首次创建。缺失动作也不能绑定到另一个同序号的 Lua 函数。
- Session 临时计时器使用模拟时间，闭包随 VM 释放。需要被游戏保存的行为使用原生事件和具名动作。物编快照只包含相对开局发生变化的已发布行。存档不包含包文件或任意 Lua 堆。

## 结束边界

原生重置可能多次出现，不能把每次 reset 都算成一个已开始的 Session。清除回调表和待恢复身份，按逆序结束已经运行的包，释放本轮引用。on_end 只做脚本清理。游戏已撤销的 VM、单位和临时 code 不得跨界使用。测试用日志中的 end 只对应实际活跃过的普通更新周期。

[集成验收](../../tests/clients/check-six.py)同时核对事件顺序和次数。强制退出只验证到最后一条玩法断言，不能证明客户端退出时的析构行为。
