# ScriptHookWar3 架构审计与演进路线

审计日期：2026-12-19。目标平台是离线、单机研究环境中的 x86 Warcraft III
`1.20e / 1.24e / 1.27`；`2.x` 暂不在范围内。

这份文档是下一轮重构的实施基线，不是“三个版本已经支持”的声明。当前工作仍以
研究、风险排查和工作流设计为主，没有进行 50 局回归，也没有进地图验证 F7 菜单。

## 结论

现有项目是有价值的 JASS 桥接原型，不需要推倒重来：

- `CallFn` 已提供类型化 native 调用入口，具备发展为 SDK 核心的基础。
- 动态运行时 native 查找、JASS bytecode callback、菜单封装等方向可以保留。
- YDWE 提供了很有价值的 native 注册序列、IAT 观察点和 VM 访问线索。

当前的主要问题不是 API 不够多，而是修改游戏内存缺少可回滚边界，游戏对象缺少
明确所有权，局状态和 callback 生命周期没有被完整建模。在这些问题解决前，继续
针对 `1.27` 添加 RVA 只会扩大故障面。

第一轮应以“可诊断、可失败关闭、可逆安装、资源可计量”为目标。第二个里程碑才是
扩大版本覆盖，最后扩展 SDK 功能。

## 审计证据与环境

以下通过文件系统和构建命令验证。SHA256 用于绑定已研究的具体二进制，不再仅靠
文件版本字符串判断兼容性。

| 游戏目录 | Game.dll 文件版本 | Game.dll SHA256 | 可用分析资料 |
| --- | --- | --- | --- |
| `D:\Local\General\Warcraft III Classic` | `1.20.4.6074` | `6B5B406861A56449C604C15CF0971DF7D6D26F679EFF7AA69A34946C7D91764B` | `game.idb`、`war3.idb`、`Storm.idb` |
| `D:\Local\General\Warcraft III Frozen Throne` | `1.24.4.6387` | `C7C958174BDE30961A41FA91827E78A800E473EFDD8D1DE8D6C94ABF0B0024BF` | `Game.idb` |
| `D:\Local\General\Warcraft III 1.27` | `1.27.0.52240` | `1A4D41EB650F9C0D3E260F6C3D53592C2418C0C66CFF76D6CCB7E1341C7AB80E` | 暂以二进制、字符串和动态观测交叉分析 |

- 两套旧版的 IDB 分别约 142 MB 和 191 MB，属于重要已有逆向资产，应先于重复
  手工反汇编利用。本机没有从 `PATH` 找到 IDA 可执行文件，需提供安装路径，或在
  IDA 中导出函数、交叉引用和重命名信息。
- `1.27` 目录混有 `1.29.2` 启动器、平台/崩溃报告组件和若干已修改启动器。不能
  只因为 `Game.dll` 是 `1.27` 就复制旧 loader。先记录最终 `War3.exe`、loader 来源
  和实际进程模块列表，再动态验证签名。
- 当前 `Debug|x86` 基线构建成功，0 warning / 0 error。解决方案将 `Debug|x86`
  映射到项目的 `Debug|Win32`，MSBuild 应传 `Platform=x86`。
- `ScriptHookWar3.vcxproj` 同时有 `.asi` 与 `.mix` 输出配置，但两种 loader 不应在
  一个进程中同时加载同一模组。Classic 和 Frozen Throne 中遗留的生效 `.mix` 已
  改名为 `ScriptHookWar3.mix.shw3-duplicate`；另一个早期保留副本为
  `ScriptHookWar3.mix.shw3-baseline`。没有删除旧文件，也没有向 `1.27` 部署。
- `script.cpp` 中用户已有的 `VK_F6` 到 `VK_F7` 修改保持原样。

基线构建命令：

```powershell
& 'C:\Program Files\Microsoft Visual Studio\18\Insiders\MSBuild\Current\Bin\amd64\MSBuild.exe' ScriptHookWar3.sln /m /p:Configuration=Debug /p:Platform=x86
```

## 现有风险清单

标记含义：**静态**是代码可直接确定的缺陷；**推断**是从对象关系和调用路径推导，
需要动态验证；**验证**是必须用断点/地图实验确认的运行时假设。

### P0：先处理可能导致崩溃或永久改写的问题

| 位置 | 证据与风险 | 修复方向 |
| --- | --- | --- |
| `war3/jass_string.h:15`、`war3/jass_string.h:70`、`war3/func_call.h:69` | **推断**：缓存仍保留 fake JASS string，但每次 `CallFn` 末尾都会销毁它并擦除缓存。相同 key 命中时可能取到已释放的 `ptr1/ptr2`；`ptr1` 本身还在形式上保存调用字符串地址。重复文本调用应列为 UAF 高风险，而非仅做缓存泄漏优化。 | 每次调用创建作用域限定的 fake string，RAII 保持完整链路到 native 返回后销毁。返回值复制到宿主字符串后立即释放，不返回 game interned string 或临时地址。先以 `DisplayTimedText`、重复 `GetPlayerName` 实验验证具体协议。 |
| `war3/func_callback.cpp:96` | **静态**：`new size_t[]` 后用 `delete` 释放，语法/行为不匹配；一次路径所分配的 bytecode 在所有 once handler 被消费时释放，而非严格本局结束。 | 立即改为配套数组 RAII；随后把 callback code 纳入局级注册表，禁止当前执行的 code 被同步释放。 |
| `war3/func_callback.cpp:14` | **静态**：未知 ID 经 `operator[]` 构造空 `std::function` 后调用，会抛 `std::bad_function_call`。异常不能跨越游戏 x86 调用帧扩散。 | `find` + magic + generation 验证；未知/旧 generation 仅记录并返回。游戏 ABI 边界必须总体捕获异常并转为结构化错误，不能让 C++ 异常穿过 native frame。 |
| `dllmain.cpp:108`、`memory_helper.h:85` | **静态**：按版本直接覆写 call，再在后一字节写 `ret`；不保留全部原始指令、不验证预期机器码、无恢复，也不能安全处理并发执行该地址的其他线程。 | resolver 返回地址和 expected bytes；局部 patch 具备原子安装/回滚，使用指令解码，必要时 trampoline。恢复后 `FlushInstructionCache`。 |
| `dllmain.cpp:89`、`dllmain.cpp:147` | **静态**：主 exe 和 `Game.dll` 整映像长期 `PAGE_EXECUTE_READWRITE`，扩大任意后续写坏内存的影响面；原保护属性没有恢复。 | 禁止全模块 RWX。每个 patch 临时申请最小范围写权限，完成后恢复；代码保持 RX，不保留 RWX。 |
| `war3/func_callback.cpp:37` | **静态**：`1.24e` 永久将 `jne` 改为 `jmp`，无原字节保存和卸载。安装次数标记为成功不代表版本校验成功。 | 不从 SDK callback 顺便修改 VM 可用性逻辑；作为独立可选 resolver，安全安装并能逆序卸载。 |

### P1：先定义所有权和状态，再补新封装

| 位置 | 证据与风险 | 修复方向 |
| --- | --- | --- |
| `war3/game_end_event.cpp:39`、`war3/game_end_event.cpp:71` | **静态**：对全局 `TlsGetValue` 与 Storm `#401` 做 Detours，而 YDWE 是按版本选择目标模块的 IAT 替换。每个进程分配都进入新过滤路径。忽略 Detour 返回码，并在缺失导出时 `exit(-1)` 结束游戏。 | 收敛为目标 IAT 或更直接的 VM 生命周期观察点；hook 失败隔离本插件，不杀宿主。所有 attach/detach 用事务错误处理。 |
| `war3/game_end_event.cpp:29` | **验证**：Storm `Jass.cpp:667/668`、两次 TLS、`Agile.cpp:90` 的组合只是间接观测信号，不天然等价于“开始/结束/读档”。中途重入、主菜单、连续读档和漏信号状态未定义。handler 遍历与 once 消费也没有重入防护。 | 观测信号与 SDK 状态机分开；在 tick 的主线程安全点提交 transition，禁止在分配器 hook 内销毁 trigger、dialog 或执行脚本。记录来源、时间、generation 和异常跳变。 |
| `war3/func_callback.cpp:66` | **验证**：局末直接清空全部 callback 且 ID 从 0 再用，仍引用旧 `code` 的游戏 trigger 可能命中新 callback 或空地址；目前 `DeleteJassCallback` 没有一套完整使用中的销毁协议。 | 单调递增 ID 不在局间回绕；先标记 invalid，再让游戏引用无法调用到宿主，最后按确证的 game ownership 释放。清理正在回调的项要 deferred reclamation。 |
| `war3/wrapper/JassPlayer.cpp:105`、`war3/wrapper/JassUnitGroup.cpp:10` | **静态**：`GetAllUnits/GetSelectedUnits` 每次 `CreateGroup`，但 `JassUnitGroup` 析构不调用已有的 `DestroyGroup`；示例反复调用 `GetSelectedUnits()`，没有把 handle 还回去。 | owning `UniqueGroup`（move-only）和 borrowed group view 分开。提供更多 `WithGroup` 范围式 API，保证析构只在正确 game thread/phase 调 native。 |
| `war3/wrapper/JassDialog.cpp:15`、`war3/wrapper/ScriptMenu.cpp:87`、`script.cpp:316` | **静态**：dialog clear/rebuild 已注销 trigger/code 的代码被注释，导致反复新建；`VirtualMenu` 销毁 dialog 时其子资源未集中管理；`uninitMenus` 遗漏删除 `pPlayersMenu`。玩家菜单的 player handle 跨局持久性问题需要验证。 | dialog 成为组合资源 owner，清理子 trigger、action registration 和 callback；菜单项状态与每局 dialog 实例分离，菜单只缓存描述，不缓存失效 handle。完整覆盖 `Clear/Rebuild/Display` 压测。 |
| `dllmain.cpp:47`、`dllmain.cpp:156` | **静态**：版本信息 buffer 在多个成功/失败返回路径均不释放，线程 HANDLE 未关闭；`DllMain` 内启动会访问大量 Win32/CRT/游戏 API 的线程，loader-lock 生命周期没有完整管理。 | 容器化资源，close thread handle，以最小 loader 通知和显式 bootstrap 代替复杂 `DllMain` 工作；卸载先停止产生任务，再等待主线程 quiescent，最后逆序拆 hook。 |
| `war3/jass_vm.cpp:33`、`war3/jass_string.h:52` | **验证**：`0x2884/2888`、`0x2854/2858`、`0x2870/2874` 不是“除 1.20 外通用”的已证实规律。`1.27` 的 native 表和 VM 布局不能直接复用。 | 每个 VM 字段使用访问指令、引用上下文、对象生命周期和运行时比对交叉确认；绝不猜 `+4`。 |

目前没有托管 heap leak checker 的接入口，fact 证据可优先保证 new/delete 配套、group/
dialog/trigger/code 计数、线程 HANDLE 和 Detours 生命周期的正确，再量化游戏自身缓存
从每局回落行为是否需要处理。

## 推荐分层

保持现有 x86、C++20、少量源文件的工程结构，不必为了架构名义先引入 C++ module
或大型脚本引擎。按依赖方向逐步抽模块：

```text
sdk          IScript、版本无关类型、RAII handle、事件订阅 token
  |
runtime      主线程 scheduler、Tick、match generation、异常隔离
  |            |
jass         native 表/签名、marshalling、callback 与 game-resource 注册表
  |            |
game         每版 VM adapter 与兼容策略
  \            /
platform     PE、hash、签名扫描、局部 patch、hook 事务、日志、dump
  |
core         bootstrap、配置、进程内单实例、关闭状态机
```

### 建议核心契约

- `BuildIdentity`：exe/Game.dll 路径、文件版本、SHA256、PE TimeDateStamp、SizeOfImage、
  入口模块和 loader 身份。任何崩溃报告都包含这些信息。
- `FeatureResolver`：每项功能用字符串/导出入口/指令访问关系作为 anchor，以相对地址
  计算目标。要求预期指令、目标在合法模块 section 内、签名匹配数唯一；不满足即
  fail closed，不写任何内存。
- `VersionProfile`：明确声明 `tested hash`、`untested compatible`、`unsupported`。
  允许新 build 经离线扫描验证后进入候选，不能静默假设兼容。
- `HookManager`：每项拥有 RAII token，保存原指令或原 IAT 地址，只修改必要字节；安装
  失败回滚已完成的步骤，卸载逆序执行并 flush instruction cache。游戏主线程可能仍在
  运行 hook stub 时不 free trampoline。
- `GameThreadScheduler`：脚本 native 调用、hook 安装/拆除和资源销毁只在确证的 game
  thread 安全点执行。worker 只负责观察模块、收集日志，不直接 `CallFn`。
- `MatchScope`：`Booted / Menu / Loading / InMatch / LeavingMatch / Unloading`。
  每次 InMatch 分配单调 `generation`；handle/callback/subscription 均属于某一代。
  主菜单 `Tick` 可继续执行宿主，但不能自动恢复局内 native 调用。
- `IScript`：`OnStart(host)`、`OnMatchEnter(ctx)`、`OnTick(ctx)`、
  `OnMatchLeave(reason)`、`OnStop()`；所有 SDK 注册返回 scoped token，脚本销毁
  自动注销。SDK 版本、编译 ABI 和 ownership 明确。

## 生命周期协议

局结束不是简单地遍历 vector 并 delete。建议以下单向顺序：

1. 观测原始事件入队，冻结新一局的 enter，记录原因和 game thread id。
2. 主线程安全点将状态改为 `LeavingMatch`，停止派生新 callback 和新 game resource。
3. 失效本局订阅、hotkey 和 callback dispatch（先阻止调用进入脚本）。
4. 在回调可能重入时采用 defer queue；回调嵌套计数归零后再释放 code。
5. 执行脚本 `OnMatchLeave`，每个脚本有独立异常隔离和耗时记录。
6. 按依赖逆序销毁 dialog/button trigger/group 等拥有的 JASS 资源；释放 fake
   string/bytecode 内存，恢复早已失效的 native-table redirection。
7. 输出 generation 结束计数，再接受 Menu 或下一次 Loading。

读档要单独归类：同一进程返回游戏不等于全新开局，游戏世界回滚也不能等同于模组
对象已经释放。需要逐项测试保存、重复读档、从局内直接换图、回主菜单和退出游戏。

卸载 DLL 时安全条件更严格：没有正在运行的 callback trampoline、没有 worker 持有
模块代码、已完成 stop dispatch，且可以恢复原 hook。若不满足这些条件，应保持“已
禁用但不卸载代码”的安全状态，不能强行 FreeLibrary 留下空回调地址。是否允许真正
卸载必须由协议验证决定，不承诺无条件可卸载。

## native 与版本定位策略

### 可直接借鉴 YDWE 的部分

[`func_value.cpp`](https://github.com/actboy168/YDWE/blob/master/Development/Core/ydwar3/warcraft3/jass/func_value.cpp)
从 `Deg2Rad` 的 native 登记代码开始，识别一串：

```asm
push signature
mov  edx, native_name
mov  ecx, native_function
call bind_native
```

然后提取名称、参数/返回类型签名、函数地址，无需逐 native 配置 RVA。
[`war3_searcher.cpp`](https://github.com/actboy168/YDWE/blob/master/Development/Core/ydwar3/warcraft3/war3_searcher.cpp)
还演示了从 `"config"`、`"EnableSelect"` 等字符串及其调用关系定位 VM 和 GameUI。

本地 `1.27 Game.dll` 仍能看到 `Deg2Rad`、`Rad2Deg`、`Sin` 等连续保留的名称/签名，
所以优先实现**离线只读 discovery + dump candidates** 是有价值的第一步。但 `1.27`
寄存器/指令形式尚未验证，不能把旧版按 21 字节结构强解析当作新版的已实现功能。
要用 IDA/反汇编确认入口，再用测试 native 的结果验证调用约定。

[`nf_register.cpp`](https://github.com/actboy168/YDWE/blob/master/Development/Core/ydwar3/warcraft3/jass/nf_register.cpp)
是按版本选择 `Game.dll` 或 `War3.exe` 的 IAT 观察方式，不能直接扩展为全局拦截。
参考它“游戏状态变化后重新 hook native table”的思路，但我们用显式状态机和安全点
清理，而不是在分配器回调里任意做销毁。

[`TinkerWorX/warcraftIII`](https://github.com/TinkerWorX/warcraftIII) 有旧引擎类布局
资料及 IDA 的 native / Storm import 映射脚本。类布局属于辅助假设，必须与具体 hash
及动态 RTTI/vtable 访问关系交叉验证，不直接扩大为项目中的固定结构偏移表。

### 每个新地址都需要的证据

- 来源 anchor：native 注册名、源文件字符串、export、异常处理元数据或已验证 call site。
- 静态检查：函数边界、字节模式、相对跳转目标、section 权限、引用次数。
- 动态检查：模块基址和映像 hash、访问断点/线程 id、至少一个已知 native 的行为。
- 可回滚：赋值的旧值保存、局部 patch 安装结果、卸载恢复验证。
- 文档：`docs/version-support.md` 后续为每 build 记录候选和已测试证据。差异无法证实时
  只提供诊断，不提供功能开关。

## 符号与 IDB 策略

本次没有找到可以核验来源、且与上述 `Game.dll` hash 匹配的官方公开 `Game.pdb`，
本地也没有找到实际 PDB。二进制内含 `Game.pdb` 字符串、build 源路径，只说明当年
存在符号文件，**不是可下载符号的证据**。不建议下载匿名“带符号 Warcraft III”包；
既难证明兼容，也混淆被修改启动器和 Game.dll 的来源。

优先用已有 IDB 和调试器：

1. 确认 IDA 安装路径，或导出 `idat -A -Sexport_symbols.py Game.dll` 的等价结果。
2. 保存函数 RVA、名称、字符串 XREF、调用图、关键反汇编文本和 IDB hash。
3. 用本插件现有的 `GenerateDebugInformation=true` 输出自身 PDB，WinDbg 同时能显示宿主模块与模组栈；宿主无符号则添加
   人工符号/模块偏移，不把猜测当符号。
4. 新 build 先 hash 比较再复用 IDB；绝不根据 PDB 路径或文件版本在调试器中盲目
   load mismatched symbols。

## 动态验证与高效 Computer Use 工作流

Computer Use 用于真正的 UI 输入（例如打开测试地图、截图确认对话框），它不是游戏
状态事实来源。事实来源是模组 JSONL 日志、CDB 断点、dump、模块清单和资源计数。
本轮仅有插件被 loader 加载的日志，没有进地图成功或 F7 功能证据。

### 一次性准备

- 对每个版本保留不动原始备份，测试目录与在线/正式游玩目录分开，禁用不相关插件。
- 每游戏只保留一个 loader、一个 `ScriptHookWar3.asi`；启动时写 loader、文件路径、
  文件 hash、模块 base、单实例自检测试结果。
- 提供 `-loadfile <最小测绘图路径> -window` 作为开发入口；测试地图中由一个特殊
  player chat 或指定初始 trigger 调用测试 harness。UI 识别不应成为循环的必需条件。
- 在 mods 下加 `selftest.dll` 或现有 `script.cpp` 的可选自测模式：约定检测字符串、
  建图/回主菜单、保存/读档脚本；测试完成写 exit code 和 JSONL 摘要。这样 Computer
  Use 至多负责一次登录器操作，而 50 局测试完全由程序驱动。
- 为 IDA 反汇编导出、插件 PDB、build manifest、日志、dump 固定留档目录。游戏目录
  外统一放在仓库的 `artifacts/`，加入忽略规则。
- 本机已找到 x86 `cdb.exe`、WinDbg、`gflags.exe`、`adplus.exe`，无需先安装另一套
  调试器。有成套可复用工具前不堆多个 GUI。

### 每次动态实验的最小闭环

1. 构建并复制指定的单一 `.asi`，确认无旧游戏进程且日志中没有第二份插件。
2. CDB 启游戏，首次停在 `ScriptHookWar3.asi` 的 load 事件，核对 `lm m ScriptHookWar3`、`lm m Game`
   和 hash；安装 selftest 的源行断点。
3. `g` 让游戏进入地图；必要时 Computer Use 执行最小鼠标/键盘动作，但以自测日志
   `match_enter` 为准，不以“屏幕似乎正常”为准。
4. 数据断点分别确认 native table 节点、VM 指针、code 相对地址和 string table 的访问
   线程与生命周期。每次用已知行为的小 native 验证，不先启动完整 trainer。
5. `LeavingMatch` 前后记录对象数和资源计数，执行退出/重开/读档 scenario。出现 AV
   时保留 x86 second-chance dump、栈、寄存器、最后 100 条结构化日志。
6. 退出 debugger 和游戏，完成 dump 索引与 resolver manifest 更新；下一轮不叠加
   debugger，不依靠残留游戏进程。

推荐以规范 CDB second-chance AV 配置起步，不用会改变异常状态或含糊 `gu` 的实验
表达式让异常消失：

```text
sxe ld:ScriptHookWar3.asi
sxe -c ".dump /ma C:\dumps\shw3-av.dmp; .ecxr; kv; r; lm; qd" av
g
```

实际套用前创建可写的 dump 路径；ASLR 下记录 module + offset 而不是裸 VA。断点命令
不应长期抑制同源异常，dump 和进程退出也应由启动 harness 控制。

### 回归门槛

| 场景 | 每轮采集与判定 |
| --- | --- |
| 启动 -> 地图 -> 主菜单 -> 新地图 × 50（再扩至 100） | generation、tick 次数、private bytes、handle count、活 hook、callback、code、group、dialog、trigger、hotkey；冷却后回到基线，无单调增长。 |
| 同一字符串调用 × 1000、callback → dialog clear/rebuild × 1000 | 无 stale/UAF，计数不增长，未知/旧 generation callback 被拒绝且不进入脚本。 |
| 保存/读档、连续读档、局内换图、异常 mid-tick | 不产生 orphan subscription；每个 scope 恰好 stop 一次，异常有日志且不跨游戏帧。 |
| loader 误加载两份、未知 build、resolver 多匹配 | 第二实例 fail closed、不写内存、不弹 exit；提供明确诊断和退出/禁用路径。 |
| 禁用与可卸载实验 | 先不再有回调/任务，再恢复原字节/IAT，再比较 `lm` 与资源计数；不可安全卸载时留在 disabled 状态。 |

Private bytes 可受地图/游戏缓存影响，需要冷却和 warm-up 基线，不能仅以数值唯一
定论；对象计数、new/delete 配对、callback ID 和句柄是更直接的回归判据。调试版本
可额外加 allocation tracking 和独立 minidump handler，但不要吞掉游戏原本的异常。

## 分阶段实施

### M0：建立可验证基线（当前）

- 构建通过、版本/hash/IDB 已记录、双 `.asi/.mix` 加载风险已隔离。
- 把本轮静态发现转为 issue，标明动态验证条件。
- 提供 IDA 或 IDB 导出路径，准备测试地图和 CDB 片段。

### M1：宿主安全骨架 + 最关键内存正确性

- Win32 RAII、结构化日志、自身 PDB、minidump、单实例与双加载拒绝。
- resolver/hash manifest、局部内存修改和可逆 hook manager。
- 修正字符串 scope、callback 查找/异常边界、数组释放。
- 在不声称完整生命周期支持前先去掉无条件 RWX 和永久裸 patch。

### M2：game-thread scheduler、FSM 与资源 scope

- 将现有“局末”观测适配成状态事件，状态迁移仅在主线程安全点生效。
- callback registry/generation/deferred reclamation，trigger/dialog/code 关联清理。
- group、trigger、dialog、hotkey、订阅 RAII；菜单从持久 game handle 改为描述。
- 两个旧版先回归，再研究更直接的生命周期观察点。

### M3：扩展 1.27 与自动回归

- 离线 native discovery；实现并动态验证 VM adapter、IAT 和 tick anchor。
- 三个 build 的 manifest、预期 resolver 输出、城市地图自测及 50–100 局 soak。
- 以 mystery offset 最小化为验收，不强行补齐当前不了解的字段。

### M4：稳定 SDK 与生态

- `IScript`、独立脚本 DLL、能力声明、配置和崩溃隔离。
- 明确同步 native 是否可重入、handle borrowing/owning、线程约束、插件兼容策略。
- 支持更广泛 native 和事件，不在基础合同未验证前优先追求功能数量。

第一阶段可直接从 `M1` 开始，和 `1.27` 的**只读** native discovery 并行，但不要把
未经动态验证的新 offset 写回旧 runtime。
