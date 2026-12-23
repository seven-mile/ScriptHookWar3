# 验收

## 离线测试

使用匹配目标位宽的 Visual Studio Developer PowerShell，在仓库根目录运行。TripletDir 直接包含 include 和 lib。脚本为每轮创建独立临时目录，开启 C++ 断言，失败时抛错。

```powershell
./tests/unit/run.ps1 -TripletDir ./vcpkg_installed/x86-windows-static/x86-windows-static
```

换用 x64 工具环境和对应目录再执行一次。三个程序检查基础表与地图继承、字段类型与连续读写、包排序与跨阶段组合。包括循环依赖、无效模块和数据脚本报错等拒绝路径。用例使用临时文件，不需要游戏。

## 六客户端回归

使用独立单机副本、空闲的 `Save\shw3-six.w3z` 槽和可丢弃的玩家档案。测试会主动保存和读档。勿在日常游玩目录直接覆盖现有包。宿主及游戏不随仓库分发。

1. 安装对应架构的 Release ASI。将 [examples/packages](../examples/packages) 的三个子目录和 [audit](clients/audit) 目录分别复制到同一空 mods 下。四个目录各自直接包含 mod.toml。
2. 为每局设置新的绝对路径 SHW3_SESSION_LOG。按[矩阵](../docs/modding/clients.md)使用 TFT 普通 JASS 地图。早期三版使用 `-window -loadfile "Maps\(2)BootyBay.w3m"`。1.29 使用 `-window -nowfpause -loadfile "Maps\FrozenThrone\(2)PlunderIsle_LV.w3x"`。1.31 从游戏根目录运行对应客户端，使用 `-windowmode windowed -graphicsapi Direct3D9 -nowfpause` 和同一 Plunder Isle 载图参数。
3. 每次只启动一个客户端，等待 six complete。正常退出后归档日志与本轮生成的存档，再进行下一次。经典客户端可在 Save/Profile1/Save 找到该文件。新版检查用户档案的 Save 目录。
4. 依序核对六份日志。默认要求最终 end。仅当自动测试在完成后终止客户端时加 `--gameplay-only`，该模式仍要求原地读档产生的第一次 end。

```powershell
python tests/clients/check-six.py LOG120 LOG124 LOG127 LOG129 LOG131x86 LOG131x64
```

检查器要求前四个客户端在模块加载时安装，两个 1.31.1 客户端延迟到消息循环安装，且都在首次物编读取前完成。检查器锁定上述地图和规则集的 Profile 条数与解析长度。包顺序为 frontier、armory、balance、audit。每轮都要读回声明资源，创建的两种单位分别有 1400 和 1600 生命，基础攻击 25。脚本会操作本地选择，请勿手动切换。新局与原地读档后分别创建、选中并查询一只新步兵，检查四个选择接口，不要求游戏恢复 UI 选择。观察器还会写入 37 和 1.75 秒并重新读取。游戏从具名动作保存 42，在第一帧推进到 77，原地读档后必须在更新前由 on_restore 和 loaded 动作先后观察到 42。

这组验收不覆盖跨客户端存档、冷启动读档、资源像素效果、正常进程退出以外的资源回收，也不验证每种地图规则。

## Tab 焦点

在上述普通单机地图上把 audit 换成 [selection-check](clients/selection)，保留三份示例包。测试会修改选择并移除一个测试单位。观察日志，每见一次 `tab ready` 就在游戏窗口按一次 Tab，共三次。不要点击其他单位。

1. 空选和单选通过后，脚本混选步兵、火枪手、牧师。每次 Tab 后记录 `focus` 和 `head` 的 rawcode。核对大头像和金色高亮框与 focus 对应。步兵为 68666f6f，火枪手为 68726966，牧师为 686d7072。
2. 三次切换应遍历三类并回到初始类型。数组首项和成员集合保持不变。脚本同时检查 count、contains 和句柄与 JASS 的互操作。
3. 等待脚本清空、选中两只同类型单位、移除当前主选并再次清空。成功标记为 `selection complete`。若没有收到 Tab，测试会等待。
