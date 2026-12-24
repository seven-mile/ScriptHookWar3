# 物编发布基准

比较同一份派生单位定义在完整地图初始化和 Session 发布后的可用性，测量首次发布和后续小改动。测试不保存游戏。[融合存档回归](../../README.md#融合存档)单独验证读档。

## 运行

从仓库根目录使用开发者 PowerShell。测试目标只给所选翻译单元加计时包装，正常构建不加载它。给每个版本和架构保留独立的中间目录和输出目录。

~~~powershell
$arch = "x86"  # 或 x64
$driver = (Resolve-Path tests/benchmarks/publication/timing.targets).Path
msbuild ScriptHookWar3.sln /p:Configuration=Release /p:Platform=$arch "/p:ForceImportAfterCppTargets=$driver" "/p:IntDir=$PWD/obj-perf-$arch/" "/p:OutDir=$PWD/bin-perf-$arch/"
python tests/benchmarks/publication/generate.py artifacts/initial-512 initial 512
python tests/benchmarks/publication/generate.py artifacts/runtime-512 runtime 512
~~~

1. 使用独立客户端和上面生成的测试 ASI。每局只装一份新生成的包。使用[同一张单机地图](../../README.md#六客户端回归)，各自设置新的绝对路径 SHW3_SESSION_LOG。比较两个提交时保持客户端、架构、地图和行数一致。
2. initial 在 Data Stage 建立全部类型，由游戏完整初始化。runtime 从空编辑集开始，每个定时回调写入至多 256 行，同帧一次发布。两组都检查每块首尾的逻辑提示，实际创建首尾单位并验证 ID 和名称。没有验证提示渲染。
3. 等到 forge complete。runtime 在首次验证后只改第一条提示，每轮等到上一批生效，共三轮。运行 `python tests/benchmarks/publication/summary.py INITIAL_LOG RUNTIME_LOG` 检查结果并汇总。可传入多份日志，每个进程单独输出一行。

可选行数为 1、512、4096。前两档每条提示 192 字节，最后一档为 230 或 231 字节。4096 档的逻辑快照为 1,045,226 字节，在 1.24e 上首次发布可能阻塞 9～12 秒。请勿用超长文本替代多行数据，见 [#14](https://github.com/seven-mile/ScriptHookWar3/issues/14)。

## 如何读数

`flush` 行的 bytes 是编码后的字符数，其余列为微秒。汇总脚本换算为毫秒。encode 包括提取变更行、序列化和压缩编码，reserve 和 assign 分别为预留槽与写回名称。commit 包含准备、校验、发布和交换，records 是其中的 publishRecords，包含切换源和原生重建。total 从进入 flushObjects 到本批返回，不含 Lua 求值、草稿复制和完成回调。

## #13 基线

首次只测一次，后续取三轮各列中位数。提交其余部分按每轮 commit 减 records 后取中位数。各列中位数不能直接相加。样本用于识别开销来源，跨机器比较请重新测基线。

| 客户端 | 派生单位 | 首次总计 | 后续编码 | 记录发布 | 提交其余部分 | 后续总计 |
|---|---:|---:|---:|---:|---:|---:|
| 1.20e | 512 | 951 | 2.98 | 50.0 | 125.8 | 178.6 |
| 1.24e | 512 | 911 | 2.76 | 46.5 | 118.2 | 167.5 |
| 1.27a | 512 | 1388 | 2.92 | 56.7 | 167.4 | 225.5 |
| 1.29 | 512 | 1031 | 2.79 | 55.9 | 119.0 | 178.1 |
| 1.31 x86 | 512 | 1103 | 2.93 | 48.1 | 120.5 | 176.1 |
| 1.31 x64 | 512 | 962 | 2.55 | 42.7 | 158.7 | 203.9 |
| 1.24e | 1 | 273 | 0.058 | 56.3 | 165.6 | 218.5 |
| 1.31 x64 | 1 | 180 | 0.028 | 33.5 | 144.5 | 177.3 |
| 1.24e | 4096 | 12113 | 39.5 | 584.0 | 213.8 | 838.8 |

1.29 的 initial 首次超时，添加阶段日志和非空状态描述后重跑通过，原因未定。4096 行的另一次 1.24e 独立运行首次为 9049 ms，后续为 539 ms。对照时应保留原始日志和多次运行结果。
