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

## 本地选择和命令

在上述普通单机地图上把 audit 换成 [selection-check](clients/selection)，保留三份示例包。使用默认热键，关闭自定义快捷键，测试期间不要手动改变选集。脚本会研究防御、给火枪手添加技能、创建并移除单位。请使用一次性对局。

1. 看到 `H ready` 后按 H。当前高亮三名步兵，坚守命令 851993 应送达全部六个单位。
2. 看到 `D ready` 后按 D。防御命令 852055 应送达步兵和火枪手（12456），跳过牧师（3）。缺少预期命令时脚本会等待，请检查窗口焦点和热键。
3. 每见一次 `tab ready` 就按一次 Tab，共三次。核对金色高亮和日志。步兵、火枪手、牧师、步兵的组大小依次为 3、2、1、3。脚本检查各组互斥且覆盖整个选集、当前组和焦点一致、Tab 顺序与组数组相符且平铺首项稳定。
4. 脚本随后验证三名圣骑士各占一组、移除步兵组代表后的幸存者和空选。等待 `selection complete`。

## World Source 专项

只在一次性单机测试目录运行。两个包均替换 audit，保留三份示例包，不要同时装。每个用例启动新进程，地图、日志、存档槽和清理步骤同上。正常构建不会执行测试驱动。

使用独立的中间目录和输出目录编译测试 ASI。以下命令使用开发者 PowerShell，1.31 x64 把 x86 换成 x64。该宏仅供这里使用，切勿分发测试 ASI。

```powershell
$prior = $env:CL
try {
    $env:CL = "$prior /DSHW3_TEST_SOURCE"
    msbuild ScriptHookWar3.sln /p:Configuration=Release /p:Platform=x86 /p:IntDir="$PWD/obj-proof-x86/" /p:OutDir="$PWD/bin-proof-x86/"
} finally { $env:CL = $prior }
```

1. 六端使用 [world-source](clients/world-source)。开局攻击 6，保存后测试驱动第 2、10、11 帧选入 600、777、600，第 7 和 14 帧从当前源重建。确认第一个 World 中旧单位和新单位分别为 6 和 600，原地读档后两者均为 6。中间的 777 只用于替换压力，未在该帧创建单位。
2. 两个 1.31 使用 [world-gold](clients/world-gold)，固定上述 Plunder Isle LV 和出生点。先用普通 ASI 跑基线，再在测试副本 final.lua 末尾追加 `objects.ability("Argl"):set("Rtn1",0,"int",1,1)`，普通 ASI 重新开局获得完整加载对照。还原该 Lua 文件，换为测试 ASI 重跑。检查矿量下降，避免把未采矿当成禁止交金。
3. 各次等待 `source complete`。测试版在识别到 source-test 包后才执行原生缓存逐出。它只为这些场景设计，不用于验证正常退出、任意地图或活动实例迁移。

```powershell
python tests/clients/check-world-source.py attack LOG120 LOG124 LOG127 LOG129 LOG131x86 LOG131x64
python tests/clients/check-world-source.py baseline BASE86 BASE64
python tests/clients/check-world-source.py full FULL86 FULL64
python tests/clients/check-world-source.py gold LIVE86 LIVE64
```

## 黄金英雄运行期发布

在独立的单机测试目录使用上面的构建命令，将宏换为 `/DSHW3_TEST_PUBLICATION`，使用全新的中间及输出目录。1.31 x64 使用 x64 平台。只安装 [golden](clients/golden) 一个包。每次开局前确保 `Save\shw3-six.w3z` 槽位空闲，保留原有存档。测试会写入该槽位。

1. 1.20e、1.24e、1.27a 用 Booty Bay，其余三个客户端用 Plunder Isle LV。保留包内 `local boost = false`，等待 `golden complete`，保存日志 LIVE。驱动在 Lua 返回后的帧处理请求，依次运行 10×、100×、撤销，再加载开局存档。
2. 退出进程，移走测试存档。在测试副本的 updates.lua 首行改为 `local boost = true`。同一客户端重新启动同图，直接按 100× 完整加载。此时驱动不接受发布请求。保存日志 FULL。
3. 每端执行 `python tests/clients/check-publication.py LIVE FULL`。比较山丘之王训练命令、黄金英雄招募、武器参数、二级三围、两种名称及 1500 距离的实际收服结果。远处未收服时还需在近处成功。读档后另检查新英雄攻击骰数和技能名称。

详见[发布契约和验证边界](../docs/design/publication.md)。

## 战役与关卡物编

同时定义 SHW3_TEST_PUBLICATION 和 SHW3_TEST_CAMPAIGN。只使用 [campaign 包](clients/campaign)，保留测试驱动识别的 golden 名称和 updates.lua 首行。每次发布前后把游戏持有的两份 File 复制到空 File，序列化副本并逐行比对对象、父类型、字段、类型、等级、列和值。直接写出游戏活表会改动 dirty 标志。只有 1.27a 额外查询圣光术三个等级的显式耗魔。

1. 运行 `python tests/clients/campaign-inputs.py OUT`，将生成的六个文件放入干净的小地图副本，保留游戏其他成员。六端使用相同的 Booty Bay 副本。两套 WTS 用相同编号，战役生命 611，关卡攻击 71。检查 `python tests/clients/check-campaign.py LOG`。三次创建六种单位，四次完整比较七行。另可在生成和检查时同时加 --disjoint，让关卡只覆盖射程，保留三层战役耗魔。
2. 真实战役另用本地自定义战役副本。运行生成器两次，分别加 `--literal` 和 `--literal --second`。外层放第一组 war3campaign 文件，两章各放对应的 war3map 文件，保留既有 WTS。测试用 Demo03.w3m、Demo04.w3m，移除对战地图的 MeleeInitVictoryDefeat 自动胜负判定。用 [chapters.lua](clients/chapters.lua) 替换包副本的 main.lua。确保测试 Profile 的该战役没有同名 shw3-six.w3z。
3. 1.27a 从自定义战役菜单进入第一章。ChangeLevel 自动切到第二章并存档。第一次攻击 71 → 99 → 71，第二次 72 → 99 → 72。此环境下 SaveGameExists 成功但直接 LoadGame 返回章节菜单。将 `Profile1/CustomSaves/<战役名>/Save/shw3-six.w3z` 原样复制到 `Profile1` 下未占用的文件名，从单人装载菜单选择副本。等 chapter complete 后用 `python tests/clients/check-campaign.py LOG --chapters both` 校验。重启客户端从同一菜单读同一副本，用 `--chapters cold` 校验新日志。两次恢复都须再次完成 72 → 99 → 72。只验证开局存档，未测试保存已发布的临时修改。
