# Session 性能审计

在新进程中测量 180 个活动帧。前 10 帧不计入常驻样本，计时数据在最后一帧统一输出。所有计时包装都由测试目标加入，普通插件不包含探针。

## 复测

在仓库根目录的开发者 PowerShell 中执行。对照其他提交时把同一份测试目录放到对应工作树，各自使用独立输出目录。

~~~powershell
$driver = (Resolve-Path tests/benchmarks/session/timing.targets).Path
msbuild ScriptHookWar3.sln /p:Configuration=Release /p:Platform=x64 "/p:ForceImportAfterCppTargets=$driver" "/p:IntDir=$PWD/obj-session-x64/" "/p:OutDir=$PWD/bin-session-x64/"
python tests/benchmarks/session/generate.py artifacts/session-512 512
~~~

使用独立单机客户端和同一张普通地图。每次设置新的 SHW3_SESSION_LOG 路径。空载组保持 mods 目录为空。其他组只安装生成的包，分别指定 1、512、4000 行。等待 `audit complete` 后退出，每个进程只开一局。运行 `python tests/benchmarks/session/summary.py LOG1 LOG2` 检查计数并输出微秒中位数。

- dispatch 包括框架帧分发、计时器和 Lua 回调。它不含引擎原始 Update、启动、日志输出和下一次 flush。
- access 是该帧所有物编事务入口的总耗时。model 含 Lua 模型、用户闭包及写后校验。outer 按帧取两者差值，包含草稿复制、销毁与包装开销。next_flush 为下一帧处理整批草稿的耗时，单独列出。
- Data Stage 从步兵派生指定行数的单位。读写测试重复操作第一行，写回相同值，以隔离 Lua 成本。batch 在一次编辑里写六次，six 分六次编辑。fusion 调用[真实配方](../../../examples/fusion/lua/recipe.lua)，提交后创建并检查 Iron Ranger。首次字段读取和融合各只有一个样本。
- 计时器分辨率、Lua GC 和机器负载都会影响微秒样本。各列分别取中位数，不能直接相加。

## 结果

1.31 x64，Plunder Isle LV，主线 `97f5b62` → 本次修改。下表是 access，单位 µs。每个规模每版各一局。

| 开局编辑行 | 重复读取生命上限 | 单次编辑 | 一次写六次 | 六次独立编辑 | 融合配方 |
|---|---:|---:|---:|---:|---:|
| 1 | 588 → 34 | 553 → 32 | 594 → 40 | 2775 → 109 | 660 → 124 |
| 512 | 551 → 34 | 652 → 97 | 683 → 110 | 3438 → 322 | 1298 → 234 |
| 4000 | 830 → 35 | 1281 → 618 | 1283 → 615 | 7750 → 2151 | 1499 → 1066 |

空载组测得主线 Frame 中位数低于计时分辨率，空 flush 约 0.2 µs。加载一个 Mod 后，计时器等待和轻量帧回调约 7–9 µs，每帧再查询玩家 ID 约 15–17 µs。这里包括 Mod 的工作。

512 行新版空读约 21 µs，只取单位代理和 ID 约 26 µs。首次读字段仍需约 636 µs 构造该族目录，之后复用。4000 行六次独立编辑的 outer 从 2808 降至 275 µs，剩余开销主要在 model。每次编辑仍校验整个草稿。字段目录会随 VM 存活，占用额外常驻内存，本轮未量化峰值。

融合触发的 next_flush 在 1、512、4000 行时分别约为 80 → 90、94 → 98、514 → 467 ms。原生发布路径没有改动，单次样本只用来说明量级。普通编辑的 next_flush 仍包含快照编码，即使没有有效物编变更。另见[发布基准](../publication/README.md)。
