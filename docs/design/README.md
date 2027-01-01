# ScriptHookWar3 设计手册

写 Lua 包从[作者教程](../modding/README.md)开始。维护框架时可以沿一次载图和一次读档阅读下面四个边界。

| 边界 | 负责 | 入口 |
|---|---|---|
| [启动环境](startup.md) | 匹配运行宿主并保持启动派发与生命周期 | [Runtime Adapter](../../src/host/runtime_adapter.cpp) · [版本表](../../src/host/builds.inc) |
| [Classic Adapter](classic.md) · [版本适配](porting.md) | 匹配客户端、校验原生入口、调用游戏 | [启动](../../src/host/dllmain.cpp) · [描述符](../../src/engine/classic/builds.inc) |
| [包与资源](packages.md) | 发现、排序、模块权限、声明文件 | [计划器](../../src/packages/plan.cpp) |
| [物编](objects.md) | 读取有效源、执行三阶段脚本、生成地图输入 | [逻辑模型](../../src/lua/object_model.inc) · [加载器](../../src/engine/classic/objects/loader.cpp) |
| [Session 与存档](runtime.md) | 绑定回调、恢复状态、调度和清理 | [生命周期](../../src/engine/classic/session.cpp) · [Mod 分发](../../src/runtime/mod.cpp) |

## 源码导航

项目头文件的包含路径以 `src/` 为根，例如 `#include "runtime/mod.h"`。MSBuild 和离线测试使用同一套路径。[pch.h](../../src/pch.h) 只包含 Windows 和标准库。需要游戏句柄的代码可单独包含 [handles.h](../../src/engine/classic/jass/handles.h)。

- [engine/classic/](../../src/engine/classic) 持有构建描述、原生入口和内存布局。接入新客户端从 [build.h](../../src/engine/classic/build.h) 和 [builds.inc](../../src/engine/classic/builds.inc) 开始。
- [engine/classic/jass/](../../src/engine/classic/jass) 负责 VM、原生调用和回调槽。[runtime/](../../src/runtime) 负责 Mod 状态、动作身份和分发。跟踪一次读档时，从 [callback.cpp](../../src/engine/classic/jass/callback.cpp) 进入 [mod.cpp](../../src/runtime/mod.cpp)。
- [engine/classic/objects/](../../src/engine/classic/objects) 接入地图加载和游戏文件系统。[objects/](../../src/objects) 处理源索引、字段和地图格式。改地图解析时机看前者，改字段编码看后者。
- [ui/](../../src/ui) 管理输入和帧生命周期。[Lua 控件绑定](../../src/lua/ui_binding.cpp) 在 Session 更新中生成界面，在[图形入口](../../src/engine/classic/ui.cpp)消费已生成的绘制数据。图形绑定集中在各版 GameBuild.graphics。
- [packages/](../../src/packages) 计算包计划。[lua/](../../src/lua) 执行脚本，向作者提供 Data Stage 和 Session API。

这些目录共享一个 ASI 目标。引擎入口可直接调用脚本分发器，Lua 绑定也可调用引擎操作。新增客户端特例应留在 Adapter 内。

## 一次运行

1. 宿主在首次载图前加载匹配位宽的 ASI。Adapter 选定一份构建描述，验证并安装钩子。首次启动时没有包就跳过物编入口。
2. 游戏选定规则集并进入地图物编加载。加载器按[对象家族](../../src/objects/database.h)收集基础行、Profile 和战役与关卡合并后的物编文件，冻结包计划，执行数据阶段，再把结果交给游戏解析。
3. 每个含 main.lua 的包在本次 Session 拥有独立 Lua VM。普通启动由游戏更新驱动。读档时，已保存的 action 可能先于首次更新抵达。
4. Session 用 [物编事务](publication.md) 修改 World 逻辑定义。更新入口在分发帧回调前发布待处理的编辑。
5. 游戏重置时清掉本轮回调、脚本环境、包计划和资源挂载。原地读档也会重建这些对象。

## 所有权

| 对象 | 持有者 | 有效期 |
|---|---|---|
| 原始地图、源索引、包计划、声明资源 | 当前 World | 至重置或地图层清理 |
| 每个数据入口的 Lua 值和 require 缓存 | 该次调用的 VM | 至文件执行结束 |
| 游戏单位、订单、原生定时器 | 游戏 | 按引擎生命周期和存档规则 |
| Session 闭包、玩家包装、临时定时器 | 单包 VM | 至 Session 结束 |
| 已发布的 Session 物编变更 | 游戏 Code Table 中的快照 | 读档时在 Session factory 前恢复 |
| 整数状态、具名回调身份 | 游戏保存的对象和框架协议 | 随读档回滚 |

**未交给游戏的候选对象可以有严格的私有生命周期。对象一旦发布给游戏，就要考虑游戏在整个 World 中持有其引用的可能。** 首次载图由游戏装配原生记录。运行时发布过的源视图保留至 World 结束。

[背包与装备来源](inventory.md)说明物品授予、能力身份与后续组件研究。

## 里程碑边界

本版只支持[已验证客户端](../modding/clients.md)上的单机 JASS 地图。生产目标不编译 Inspector、内存追踪或旧菜单。[Session 物编快照](publication.md#session-物编快照)处于实验阶段。尚未支持 Lua 热替换或跨版本存档迁移。

[六客户端回归与离线测试](../../tests/README.md)是新增正式能力的验收入口。

## 本地界面接入

Session 启动时从已经运行的 Mod 检查是否存在 `on_ui` 回调，作者无需额外声明能力。首次需要界面时，Adapter 在独立事务中尝试挂接一个游戏 Gx 入口。入口缺失、指令不匹配或安装失败只停用本进程的界面能力。成功挂接后入口保留到进程结束，窗口消息和图形资源则在 Session 结束时释放。未使用界面的进程不安装图形钩子。

每个客户端的 [graphics](../../src/engine/classic/builds.inc) 记录入口 RVA、设备指针相对 Gx 对象的字节偏移、调用约定对应的函数形状、渲染后端和一段入口指令。安装前检查目标位于当前映像的可执行页，并逐字节匹配这段前缀。这个检查用于发现错版或前置改写，无法证明完整 ABI 正确。

- EndScene 和 Submit 表示两个 Gx 回调形状。Submit 额外转发一个标志参数。两条路径都在游戏结束场景前绘制。只挂接当前客户端的 Gx 方法，不修改进程中的全部 Direct3D 设备。
- D3D8 和 D3D9 决定如何访问真实图形设备。两端共享绘制数据和裁剪逻辑，各自编译对应 SDK 接口。Dear ImGui 负责控件、布局和生成绘制列表，游戏的呈现时机、设备归属与输入仲裁仍由宿主决定。
- 新图形后端需要验证提交边界、设备对象和线程归属。当前实现要求 Session、窗口和绘制使用同一线程。如果新客户端把呈现独立到其他线程，需要单独传递输入和绘制数据，不能直接跨线程借用当前帧。
