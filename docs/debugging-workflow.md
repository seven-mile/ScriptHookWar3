# 实跑与动态调试工作流

本目录工作流只用于用户提供的离线游戏安装。`tools/debug_game.ps1` 负责建实验
目录、记录二进制 hash、拒绝双插件/已有调试器，并用 x86 CDB 记录 second-chance
access violation。它不替代具体地图的自测脚本，也不会把 UI 截图当成功判据。

## 启动

仓库根目录执行：

```powershell
.\tools\debug_game.ps1 -Version 120
.\tools\debug_game.ps1 -Version 124 -Map 'D:\path\to\Shw3SelfTest.w3x'
```

- `120` 和 `124` 当前只有一个有效 `.asi`，可以开始建立动态基线。
- `127` 没有部署插件，也没有确认 loader，脚本会主动拒绝启动。需确认加载链后再
  部署，不要照搬 `1.24e` 硬编码偏移。
- 默认用 CDB `-o` 追踪 launcher 派生子进程。`War3.exe` 已是最终游戏进程时，可加
  `-NoChildren`，缩小调试范围。
- 每次输出 `artifacts\<version>-<timestamp>\launch.json`、`cdb.log` 和发生 AV 时的
  `av.dmp`。该文件夹属于本地分析产物，不提交到 Git。
- `SupportsShouldProcess` 可用 `-WhatIf` 检查参数和 manifest 路径，不会启动游戏。

## Computer Use 和验证分工

1. 启动上述脚本，先检查 `cdb.log` 中插件、Game.dll、War3.exe 的实际路径和基址。
2. 若 `-loadfile` 可直达地图，Computer Use 只负责必要的游戏确认操作；否则由它
   完成单人游戏、地图选择。后续回归应嵌入可重复的地图自测命令。
3. 读取日志确认 `match_enter`、`native_resolve`、`callback_invoke`，只有这些机器可读
   事件才能证明进入相应路径。插件 load 事件只代表 DLL 已载入。
4. 退出、读档和重开由 harness 控制，最后相对 launch manifest 归档 dump。
5. CDB 待机时可用 `Ctrl+Break` / `.breakin` 中断；不必关闭全部终端。`qd` 干净
   detach。异常发生时先保存 dump，不无解释地 `gn` 继续。

若需要 IDA 的辅助，请提供本机 `ida.exe` / `idat.exe` 路径，或从经典版本的 IDB 导
出函数、名称与 XREF。仓库已准备的大 IDB 应与以上 hash 绑定利用。

## 建议的第一轮断点

- 插件初始化和脚本入口：用自身 PDB 的源码断点，验证调用的线程与 loader 状态。
- `GetCurrentVM`、`GetCurrentCodeTable`、`GetNativeFuncNode`：dump 返回前的上下文，
  再用于游戏数据断点；不要先假设 1.27 的结构。
- `HookNativeIsUnitType`：记录 callback ID、generation、原 native 参数，验证魔法值
  不会与普通 `IsUnitType` 参数碰撞。
- `RegisterGameEndEvent` 的 dispatch：记录事件顺序和重入，迁移到 queue 后由主线程
  安全点生成状态变化，不在 Storm allocator 内销毁 SDK 资源。

数据断点注意 x86 的 `ba` 尺寸/对齐限制，动态实验保存 `module+offset` 和映像 hash。
如果某地址只能在进程中证明一次，还不足以纳入跨版本 manifest。

## 异常与回归的交付格式

每轮至少记录：

```json
{
  "generation": 3,
  "event": "match_leave",
  "reason": "return_to_menu",
  "thread_id": 1234,
  "callbacks": 0,
  "callback_code": 0,
  "groups": 0,
  "dialogs": 0,
  "triggers": 0,
  "hotkeys": 1,
  "hooks": 2,
  "private_bytes": 0,
  "process_handles": 0
}
```

字段将在 runtime registry 实现后成为实际输出；上述只是 harness 接口草案。预期有一次
warm-up，之后连续 50–100 局不应有模组对象单调增长。崩溃 issue 带 `launch.json`、
`cdb.log`、`av.dmp`、最后 100 条结构化事件和复现地图；不要只给 `Game.dll+offset`。
