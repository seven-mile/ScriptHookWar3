# 验收

## x64 Session 对照

把 [session-native](clients/session-native) 目录放到 ASI 旁的 mods，在 1.31.1 和 3.0.1 上分别用同一份 x64 Release 启动 Plunder Isle LV 新局。设置环境变量 `SHW3_SESSION_LOG` 指向各自的空日志路径。进入地图后检查 `native OK`、`anonymous OK`、`symbols OK`、`named OK 1`，并观察 `session clock` 每五秒增长。持续到 `named OK 80`，覆盖 160 秒模拟时间。具名动作每次都核对原生触发次数。可并行加载 counter 检查多包回调。强制结束进程时不能据此验证退出清理。

## 自动验证

[CI](../.github/workflows/ci.yml) 在 PR 和主线提交上分别构建 x86、x64 Release，运行离线测试，并在 x64 任务检查 API 参考是否同步。工作流固定 vcpkg 版本，缓存编译好的依赖包。每个架构的产物只含 ASI，保留 7 天。游戏客户端、宿主和地图均不参与 CI。原生 ABI 和存读档仍需在本地实跑验证。

## 离线测试

使用匹配目标位宽的 Visual Studio Developer PowerShell，在仓库根目录运行。TripletDir 直接包含 include 和 lib。脚本为每轮创建独立临时目录，开启 C++ 断言，失败时抛错。

```powershell
./tests/unit/run.ps1 -TripletDir ./vcpkg_installed/x86-windows-static/x86-windows-static
```

换用 x64 工具环境和对应目录再执行一次。离线用例检查基础表与地图继承、[增量反查与候选丢弃](unit/references.cpp)、字段类型与连续读写、包排序与跨阶段组合。包括循环依赖、无效模块和数据脚本报错等拒绝路径。[Lua 语法检查](unit/syntax.cpp) 用插件同版本的 Lua 编译 examples 和 tests 下的脚本，不执行脚本。用例使用临时文件，不需要游戏。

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

在上述普通单机地图上把 audit 换成 [selection-check](clients/selection)，保留三份示例包。使用默认热键，关闭自定义快捷键，按提示操作，避免额外改变选集。脚本会研究防御、给火枪手添加技能、创建并移除单位。请使用一次性对局。

1. 看到 `H ready` 后按 H。当前高亮三名步兵，坚守命令 851993 应送达全部六个单位。
2. 看到 `D ready` 后按 D。防御命令 852055 应送达步兵和火枪手（12456），跳过牧师（3）。缺少预期命令时脚本会等待，请检查窗口焦点和热键。
3. 每见一次 `tab ready` 就按一次 Tab，共三次。核对金色高亮和日志。步兵、火枪手、牧师、步兵的组大小依次为 3、2、1、3。脚本检查各组互斥且覆盖整个选集、当前组和焦点一致、Tab 顺序与组数组相符且平铺首项稳定。
4. 脚本随后验证三名圣骑士各占一组、移除步兵组代表后的幸存者和空选。
5. 看到 `item ready` 后点击镜头中央的攻击之爪。脚本移动它，检查另一件同型号物品坐标不变，再让英雄拾取，核对背包句柄和焦点清空。等待 `selection complete`。开场另有 40 次创建删除测试，日志报告重复的数值 ID 数量（1.20e 无 GetHandleId），每个新实例必须得到独立的 Lua 表键。

独立的反例测试请把 [selection-editor.lua](clients/selection-editor.lua) 作为 selection-check 的 main.lua，同时安装 [Selection Inspector](../examples/selection)。在 `item ready` 后点击中央物品，在 `chat ready` 后输入 `-move 350 -600`。确认实际位置变化和移除后焦点清空。1.20e 在 `deleted focus cleared` 结束。其他版本刻意在 ID 复用后用旧 userdata 读取位置，预期当前测试 Mod 报 `stale agent handle`。在一次性对局中运行。

## Agent 身份

在普通单机地图同时安装 [agent-driver](clients/agent-driver) 和 [agent-observer](clients/agent-observer)。前者创建三种目标，发出攻击、拾取和采木命令。后者使用独立 VM，在目标事件中先取 widget，再取具体类型，核对类型、rawequal 与表键。等待 `driver complete` 和 `observer complete`。支持哈希表时额外检查 SaveAgentHandle 和窄类型先到的顺序。

可同时安装 [agent-stale](clients/agent-stale) 跑负例。它销毁单位组，再分配定时器。提供 GetHandleId 的客户端应打印 `group to timer` 和复用的数值 ID，1.20e 打印 `deleted group`。随后仅此测试 Mod 应报 `stale agent handle`。使用一次性对局。

## Session 融合

使用普通 Release ASI 和上述六端地图。将 [fusion](../examples/fusion) 复制到独立测试目录的 mods 下。把副本中的 main.lua 移到 lua/demo.lua，在 mod.toml 的 [modules] 表末尾加入 `demo = "demo.lua"`。把 [fusion.lua](clients/fusion.lua) 复制为副本的 main.lua。

每端等待 `fusion complete`。脚本选中两个单位，用触发器执行示例中的具名动作，无需键入聊天命令。第二次编辑在同帧对融合生命值连续执行乘二、加一，便于检查第一次的完成回调是否看见整批结果。回调随后发起一次故意缩减技能等级的非法发布，预期出现一次 `publication rejected`。确认回滚后从原有兵营训练新单位。六端日志按前述顺序传给 `python tests/clients/check-fusion.py LOG120 LOG124 LOG127 LOG129 LOG131x86 LOG131x64`。

## 规则集与发布预检

将 [ruleset](clients/ruleset) 作为唯一测试包。早期三版用 Booty Bay 和 `-window -loadfile`，按需另加 `-classic` 或 `-expansion`。后续三端分别用 Booty Bay 与 Plunder Isle。确认日志实际覆盖 `rules world RoC` 和 `rules world TFT`，不要从地图后缀推断。结束后恢复原先的游戏版本偏好。

RoC 下混合发布应为 `rejected`，仍有避难权杖源行时物品事务也应为 `rejected`。TFT 下两笔均应为 `applied`。两种模式都应继续看到 `rules follow-up applied` 和 `rules complete`。脚本验证失败后没有遗留新行，后续能复用 ID、创建单位和物品，并将符咒定义的发布与实例挂载分开验证。

## 发布行定位

将 [publication-rows.lua](clients/publication-rows.lua) 安装为独立单机包的 main.lua，mod.toml 设置 id 和 version。创建八座祭坛类型，修改两个目标并更换其中一个寻路纹理，插入排序靠前的类型，再混合修改原生和派生单位。创建实例核对 ID、生命上限，等待 `rows complete`。脚本不验证实际寻路格。

## 黄金英雄运行期发布

只在独立单机目录安装 [golden](clients/golden) 一个包。每次开局前确保 `Save\shw3-six.w3z` 槽位空闲，保留原有存档。测试会写入该槽位。

在开发者 PowerShell 中构建专用 ASI，1.31 x64 替换平台。使用独立输出和中间目录，确认构建包含 fixture.cpp。不要分发测试 ASI。

```powershell
$arch = "x86"
$driver = (Resolve-Path tests/clients/driver/publication.targets).Path
msbuild ScriptHookWar3.sln /p:Configuration=Release /p:Platform=$arch "/p:ForceImportAfterCppTargets=$driver" "/p:IntDir=$PWD/obj-proof-$arch/" "/p:OutDir=$PWD/bin-proof-$arch/"
```

[驱动](clients/driver/fixture.cpp)只在专用构建中包装 Mod 发现函数。测试包在状态字段 1 写入 2、1、-1，依次请求首次注册、提升、撤销提升。下一帧进入 Lua 前，驱动从开局包计划重新求值。三次都启用 data.lua 的注册内容，只有提升时启用 updates.lua 的加强内容。

每端使用同一张图顺序开三局，分别设置独立的 `SHW3_SESSION_LOG`。1.20e、1.24e、1.27a 用 Booty Bay，其余三个客户端用 Plunder Isle LV。每次等到 `golden complete`，退出进程并移走本轮生成的存档。

1. LIVE 使用原样测试包和专用 ASI。开局没有编辑。提前查询英雄和技能的名称，创建祭坛，发布五个新类型并更新两条已有记录。经过 10×、100×、撤销后读回注册前存档，跳过名称查询，再次发布。
2. BASE 使用普通 ASI。在测试副本的 data.lua 和 main.lua 首行前分别插入 `local register = true` 和 `local control = true`，完整加载 10×。控制局不发发布请求。
3. BOOST 保留 BASE 的两项设置，再在 updates.lua 首行前插入 `local boost = true`，使用普通 ASI 完整加载 100×。

执行 `python tests/clients/check-publication.py LIVE BASE BOOST`。检查两种完整加载和运行期结果中的山丘之王训练命令、黄金英雄招募、武器参数、二级三围、名称及 1500 距离的实际收服结果。远处未收服时还需在近处成功。首次招募另检查新建筑训练出的单位和自定义技能。读档后检查冷发布的新英雄攻击骰数和技能名称。

详见[发布契约和验证边界](../docs/design/publication.md)。

## 战役与关卡物编

使用上面的专用构建，只安装 [campaign 包](clients/campaign)。检查新建单位实际读取到的属性、名称、章节切换及读档结果。

1. 运行 `python tests/clients/campaign-inputs.py OUT`，将生成的六个文件放入干净的小地图副本，保留游戏其他成员。六端使用相同的 Booty Bay 副本。两套 WTS 用相同编号，战役生命 611，关卡攻击 71。检查 `python tests/clients/check-campaign.py LOG`。三轮各创建六种单位。另可在生成和检查时同时加 --disjoint，让关卡只覆盖射程，核对从战役继承的耗魔。
2. 真实战役另用本地自定义战役副本。运行生成器两次，分别加 `--literal` 和 `--literal --second`。外层放第一组 war3campaign 文件，两章各放对应的 war3map 文件，保留既有 WTS。测试用 Demo03.w3m、Demo04.w3m，移除对战地图的 MeleeInitVictoryDefeat 自动胜负判定。用 [chapters.lua](clients/chapters.lua) 替换包副本的 main.lua。确保测试 Profile 的该战役没有同名 shw3-six.w3z。
3. 1.27a 从自定义战役菜单进入第一章。ChangeLevel 自动切到第二章并存档。第一次攻击 71 → 99 → 71，第二次 72 → 99 → 72。此环境下 SaveGameExists 成功但直接 LoadGame 返回章节菜单。将 `Profile1/CustomSaves/<战役名>/Save/shw3-six.w3z` 原样复制到 `Profile1` 下未占用的文件名，从单人装载菜单选择副本。等 chapter complete 后用 `python tests/clients/check-campaign.py LOG --chapters both` 校验。重启客户端从同一菜单读同一副本，用 `--chapters cold` 校验新日志。两次恢复都须再次完成 72 → 99 → 72。只验证开局存档，未测试保存已发布的临时修改。

## 原地类型转换

融合测试还检查发布前转换返回 `unknown_type`，发布后选中的单位仍可命中原火枪手的 Lua 表键。

另建只含 [change-type.lua](clients/change-type.lua) 的单机测试包，文件名为 main.lua，清单只需 id 和 version。把 TEST_SAVE 换成每端独立且未使用的存档名。脚本占用实验单位的自定义值 6717，仅在隔离地图上运行。

- 首次进入应依次出现 `policies passed`、`diverged 13`、`object restore`、`restored 12`、`change_type complete`。验证生命和魔法 4×4 组合、普通技能的保留与移除、两个动态类型反复切换、已研究科技和装备加成。第 12 轮存档，切到另一形态后原地读档，再切到 18 轮并卸下装备。
- 退出游戏后原样重开测试地图，已有存档时脚本自动加载。预期从 `object restore` 开始再次通过后续检查。不要复用其他版本的存档。

## 融合存档

使用上面的六端测试地图和空闲的 `Save\shw3-forge.w3z`，只安装 [object-save](clients/object-save) 为 mods/forge。将[融合配方](../examples/fusion/lua/recipe.lua)复制为 mods/forge/lua/recipe.lua。不要覆盖已有存档。使用新的 SHW3_SESSION_LOG 路径。

1. 启动地图。包创建 z000 和 Q000，将新单位加入兵营，生成一个无敌实例。故意缩减 AHhb 等级，确认整批被拒绝后存档。之后改成 2402 并派生 z001，验证后读回原档。
2. 检查日志中 `object restore` 早于 `forge restore` 和 `forge early`。早期事件、后续更新和移除旧单位后从兵营新训练的单位都要出现 `forge template 1501` 和 `max 1501.0 skill 1`。最后必须出现 `forge next z001` 和 `forge complete`。
3. 保留存档退出，换日志重启客户端并加载同一地图。包发现存档后打印 `forge cold` 并直接读档，不先执行融合。复核第 2 步，再归档本轮存档。这里检验的是跨进程读档，未覆盖手动装载菜单或动态战役存档。

## 物编发布性能

[Session 性能审计](benchmarks/session/README.md)单独测量空帧、Lua 调度、对象读取和同帧事务。

[初始化与运行时发布基准](benchmarks/publication/README.md)单独构建计时插件，比较首次批量发布和后续单字段修改。基准不读写存档。功能验收仍使用上面的融合存档测试。

## 物品与商店

使用普通 Release 插件，把 [equipment](../examples/equipment) 复制到 mods/equipment，并把 [equipment.lua](clients/equipment.lua) 复制为该包的 main.lua。在上述六端的普通地图开新局，每端只安装此包。日志依次出现 war3map.w3q、war3map.w3a、war3map.w3u、war3map.w3t。检查购买 Dragon Fang 扣除 317 金，力量 22 → 39 → 22 → 39，最后出现 equipment complete。无买家时脚本会拾取商店掉落的物品。检查攻击加成的定义值 37 和技能随装备增减，未测实际攻击结算。此例仅检查载图路径。

### 运行期装备与存档

保留同一份 equipment 包，把 [equipment-save.lua](clients/equipment-save.lua) 复制为测试副本的 main.lua。使用独立测试 Profile，确保 `Save\shw3-forge.w3z` 未被占用。与融合测试共用该文件名。两次启动使用不同的 SHW3_SESSION_LOG 路径。

1. 新局先查询尚不存在的 I000，再动态复制物品和技能，加入商店。第一次购买输出 `forge bought Dragon Fang I 317 17`，让圣骑士带着装备存档。修改同一 ID 的名称、价格和技能，再次购买应输出 `forge bought Dragon Fang II 619 33`，随后自动读档。
2. 保留该存档，退出进程并重新启动同一地图。应出现 `forge cold` 并自动读档。
3. 两份日志中均须先有 `object restore`，然后 `forge early`、`forge item I000 Dragon Fang I`，再进入恢复局的 `start`。检查 `forge retained 17` 和 `forge bought Dragon Fang I 317 17`，分别验证原背包和新购买。脚本最后只改技能，检查新装备提供 25 力量，成功才输出 `forge complete`。结束后移走测试存档。

价格与力量是实际扣款和英雄属性差值。商店在发布后新建。此实验不要求已有库存、已装备实例或已打开的面板在发布瞬间更新。

## 实例视图与读档

用一次性玩家档案和空闲的 `Save\shw3-ia.w3z` 槽，同时安装上面的三份 Agent 用例、[Selection Inspector](../examples/selection)、[movement-stale](clients/movement-stale) 和 [movement-restore](clients/movement-restore)。用六客户端回归的普通地图启动。保存前确认没有同名存档，重复实验前将上次测试存档移出。

- driver 与 observer 应完成。检查不同 VM 各自的 widget 继承、成员查询、焦点与移动视图表键。选中英雄时示例显示生命和速度。
- 两个负例应各自停止。movement-stale 先验证死亡单位仍有效，移除后从原视图读取时报 `stale agent handle for component`。agent-stale 的预期错误见上文。
- movement-restore 自动将基础速度设为 313 并存档，改为 251 后原地加载。检查 `movement session ended` 和 `movement restored`。新 VM 的 on_restore 重新查找单位，已保存的加载事件检查基础速度回滚和视图身份。存档时两层禁用中一层同时隐藏，存档后先恢复两层。读档时重新枚举能力、验证 owner 和计数，再按模式分别恢复。看到成功标记后退出，避免其他用例重复执行。

## 战斗组件

1. 六端分别使用上述普通单机地图。复制 [combat 包](../examples/combat) 到空 mods，以 [combat.lua](clients/combat.lua) 替换该副本的 main.lua，另将 [combat-data.lua](clients/combat-data.lua) 放为 final.lua。保留清单与 lua/squad.lua。两份脚本直接使用示例的检查与晋升函数。
2. 等待日志出现 `combat before`、`combat elite`、`combat impact 300` 和 `combat complete`，检查没有 Lua 错误。用例选中圣骑士，检查护甲类型、无敌开关、焦点身份和武器启用位，装备攻击爪后晋升，再卸下爪子。对第一槽追加骰子和伤害，改冷却和射程，核对第二槽及伤害上下界。
3. 对零甲步兵发出一次攻击命令，每次命中时都要求相距 300，伤害与固定面板值一致。用游戏计时器核对连续命中间隔与 interval，容差 2 毫秒。至少记录三次命中。
4. 手动试玩时直接安装未替换的示例包，选单位观察面板，输入 `-elite`，用 Tab 切换到其他子组检查作用范围。

## 移动组件

六端使用上述单机地图。在空 mods 下创建 movement 包，mod.toml 写入两行 `id = "movement"` 和 `version = "1.0.0"`。将 [movement.lua](clients/movement.lua) 和 [movement-data.lua](clients/movement-data.lua) 分别复制为 main.lua 和 final.lua。等待 `movement complete` 并检查没有 Lua 错误。

- 步兵的物编上下限设为 190 和 370，分别用低倍率和高倍率触发。圣骑士保留地图默认限制，检查 150 和 400 两端。
- 对圣骑士叠加 0.125、两双速度之靴、耐久光环和敌方减速术。每步核对基础值、固定加成、合计倍率和有效速度，容差 0.002。减速期间改基础值，移除施法者、光环来源和增益后卸鞋，再撤销 0.125，最终回到 320。

## 技能实例定义

单独安装 [ability-definition.lua](clients/ability-definition.lua) 为测试包 main.lua，替换 TEST_SAVE，使用未占用的存档名和单位自定义值 9311 至 9313。第一次启动完成存档和原地读档，第二次用新客户端加载该档。两轮均应出现 `definition early` 和 `definition complete`，只有第一次出现 `definition equipment`。

测试检查单位、物品、技能的 `type_id`，并验证用实例和字符串查询得到同一公开行。测试使用同一个动态水元素技能，显式固定两个实例的耗魔并保留第三个公开对照。检查批量编辑内回读、撤销单字段、实际施法、公开传播、技能升级和移除重建。相同 ID 的两件攻击之爪持有不同定义，读档后检查实际加成没有被强制刷新。断言通过不意味着所有技能会在定义改变时刷新。

## 法术实例状态

把 [ability-state.lua](clients/ability-state.lua) 单独作为测试包的 main.lua，清单只需 id 和 version。替换 TEST_SAVE 为独立且未占用的单机存档名。脚本使用实验单位的自定义值 861 和 862。

- 两名圣骑士共用动态水元素技能。脚本检查实际耗魔与施法倒计时、升降级、重启与结束计时、保留技能变成大法师、重新发布两个等级的参数。六端均应打印 `spell second 82`。
- 存档后清除计时并升级，原地读档。依次检查 `spell diverged`、`spell restored`、`spell complete`。脚本检查加载事件中的读数、短冷却自然到期、卸载后拒写。原样再开一局会直接加载已有存档，跳过存档前的步骤。

## 普通技能挂载与永久性

单独安装 [ability-edit.lua](clients/ability-edit.lua) 为测试包的 main.lua，清单只需 id 和 version。把 TEST_SAVE 换成每端独立且空闲的存档名。只在隔离单机地图运行，脚本占用一个单位的自定义值 6718。

1. 等待 `ability edit attached` 和 `ability edit summoned`。脚本分别发布空字段的暴风雪副本和零耗魔的水元素技能，检查发布时序、重复挂载、同类不同 ID 的移除、永久计数和单位转换，再实际下令召唤。
2. 存档后显式移除永久技能并转换，出现 `ability edit diverged`。原地读档时应见 `object restore`、`ability edit restored 1` 和 `ability edit complete`。检查计数撤销、重新挂载、旧引用拒写和 keep 策略。
3. 保持包和存档名不变，另起进程会直接加载，复验第二步的恢复部分。

## 能力实例与缴械

六端使用上述单机地图。把 [abilities 包](../examples/abilities) 复制到空 mods，以 [abilities.lua](clients/abilities.lua) 替换副本的 main.lua，保留清单和 lua/inspector.lua。运行时不要手动切换选择。

1. 等待 `inspector` 输出，核对选中步兵的 Aihn / AInv、Aatk 和 Amov。脚本检查枚举、按 ID 查询、按类查询和组件取得的实例共享表键。
2. 两把攻击之爪产生两个 AIt6。取下其中一把后，旧快照仍有两项，只有一项保持挂载。反复替换 AHbz，旧实例不得解除新实例上的禁用。
3. 日志应依次出现 `ability depth` 的 0、1、2、1、0 和 `ability complete`。五次攻击命令均被接受，只有首尾两个阶段要求观察到来自该单位的正伤害，其余三段必须为零次。
4. 手动试玩时安装原样的示例包，选择存活步兵，成对输入 `-disarm` 和 `-rearm`。每次显示最新的能力与计数。

再用 [visibility.lua](clients/visibility.lua) 替换 main.lua 重开一局。脚本只选中步兵一次，交错叠加和撤销隐藏与禁用，检查计数不足时拒绝操作。六端日志应依次出现以下结果。最后两列为移动和举盾命令的返回值。

```text
sample base 0 0 true true
sample hidden 0 1 false false
sample disabled 1 0 false false
sample clear 0 0 true true
visibility complete
```

同时观察命令面板的按钮消失、变灰和恢复。最后脚本只隐藏第二个 AIt6，检查第一个实例不受影响、两把攻击之爪合计仍加 12 点攻击。

## 本地界面

CI 中的 [UI 离线测试](unit/ui.cpp) 使用两个 Lua VM 和共享的 Dear ImGui 上下文，验证同名窗口、重复行、按钮、复选框、数字拖动、输入归属和错误恢复，不创建设备。[Studio 测试](unit/studio.lua) 通过合成输入和实际 Lua 物编桥验证实例即时编辑、公开类型草稿、提交前冲突以及物品编辑。它不会发布到真实游戏。

[双 VM 测试](unit/ui.cpp) 覆盖同名 Modal 仲裁、抢占期间的快捷键归属和错误释放。搜索框通过实际物编桥检查中文、大小写和字面标点。[控制台测试](unit/console.lua) 从 Studio 的 main.lua 进入，验证草稿补全、执行时机、错误不重试、指令预算、表格式化和 Session 重建。下方真实设备测试还用窗口消息验证组合键、输入归属、历史草稿和控制台消失后的输入恢复。

实机验收使用 [Studio 操作步骤](../docs/modding/ui.md#用-studio-比较实例和公开类型)，比较已有单位和新训练单位。另选地面物品、不能移动的建筑和死亡单位检查可用控件。选择技能 AHhb 的第一级，与基础行对照。拖动后先放弃，再应用并验证回读。

将 [ui-scale](clients/ui-scale) 和 Studio 同时装入普通单机地图。检查中文按钮和新增字形，点击按钮确认计数只增加一次。等待日志出现 `scale check complete`，这表示 UI 跑了 90 帧且自定义单位名经 JASS 原样返回。可以在插件同名 ini 文件中设置 `[UI]` 下的 `Scale=125` 后重开地图对照。文字可读性和鼠标位置仍需人工核对。

[真实设备测试](unit/ui_device.cpp) 单独在有图形驱动的 Windows 桌面运行。使用对应架构的 Developer PowerShell 设置 $deps 为上文的 TripletDir，在仓库根目录执行。窗口隐藏，不改变桌面显示模式。

```powershell
cl.exe /nologo /std:c++20 /EHsc /utf-8 /MT /UNDEBUG "/I$deps/include" /Isrc tests/unit/ui_device.cpp src/ui/d3d9.cpp src/ui/host.cpp src/ui/frame.cpp src/lua/ui_binding.cpp /link "/LIBPATH:$deps/lib" imgui.lib lua-c++.lib d3d9.lib user32.lib
./ui_device.exe

# 仅 x86，另测 D3D8。两个版本的 SDK 头不能放进同一编译单元。
cl.exe /nologo /std:c++20 /EHsc /utf-8 /MT /UNDEBUG /DTEST_D3D8 "/I$deps/include" /Isrc tests/unit/ui_device.cpp src/ui/d3d8.cpp src/ui/host.cpp src/ui/frame.cpp src/lua/ui_binding.cpp /Fe:ui_device8.exe /link "/LIBPATH:$deps/lib" imgui.lib lua-c++.lib user32.lib
./ui_device8.exe
```

x86 验证 D3D8 和 D3D9，x64 验证 D3D9。对同一设备执行三次 Reset，切换后备缓冲宽度，检查前景光标、裁剪内外像素、非默认视口、世界和观察及投影变换、引用释放。两个后端的用例还在 UI 分发中请求结束，验证延迟清理。

游戏中用 [ui](clients/ui) 和 [ui-peer](clients/ui-peer) 两个测试包，普通单机窗口模式。1.20e 至 1.27a 从另一张地图开始，确保 Maps 目录有 (2)BootyBay.w3m。后续客户端从 Plunder Isle 开始，确保有 (2)EchoIsles.w3x 或 (2)BootyBay.w3m。两个包自动切图，每轮应看到一次预期异常、on_ui disabled for ui-error、peer still updating 和 ui complete。第二次 ui complete 后退出。需要验证手动交互时，换用[双包示例](../docs/modding/ui.md)，测试鼠标跨面板拖动、取消和重新获得焦点。不要在日常包目录中保留会反复换图的测试包。

## Selection Appearance Inspector

加载 [appearance](../examples/appearance)，选择步兵并输入 `-gold`，再用 `-look` 检查 1.5 倍、基础颜色 #FFC440 和 alpha 220。对地面物品重复，同类的另一件物品应保持原样。

六端自动对照使用普通地图的 hfoo 和两件 phea。每步同时记录基础值、实际值、缩放、模型路径。实际颜色来自 Sprite，不能当作屏幕取样。

1. 先把两种类型的 RGB 都发布为 #3367B3，再创建实例。分别给两件药水写 alpha 171、222。将药水类型红通道改为 83，发布完成后两件基础色都应为 #5367B3。
2. 步兵及第一件药水换成骑士模型，设 1.75 倍、#894D2B、alpha 171。把镜头移到药水位置，对比移入视野前后的实际颜色。给步兵添加 Agho，实际 alpha 应为 127，基础值仍为 171。
3. 保存后把单位和第一件药水的基础 alpha 分别写为 17、16。原地读档后两者都应恢复到 171，模型路径仍指向骑士。第二件应为 #5367B3、222，仍用宝箱模型。冷启动加载同一存档重复检查。
4. 单独验证删除后的视图。保留药水的 appearance，移除物品并等待释放，访问旧视图应报错。新建同类药水应使用类型颜色。

### 姿态与动画

在普通单机地图中将 [appearance.lua](clients/appearance.lua) 作为独立测试包的 main.lua。记录步兵、塔、圣骑士和地面物品的 Sprite 位置、欧拉角、基础倍率和实际倍率。验证换模型后同一动画视图重新枚举，按索引或名称播放、追加、拒绝未知序列，移动时固定再恢复跟随，普通攻击扣血、圣光恢复生命。成功标记为 `appearance complete`。自动化验证内部状态，不检查屏幕像素或动画完整播放。

### 挂点和特效

在普通单机地图把 [attachments.lua](clients/attachments.lua) 作为独立测试包的 main.lua。会写入并原地读取 `Save\SHW3Attachments.w3z`，请使用空闲槽位。覆盖右手、无效标签、物品换模、地面和嵌套特效、移除目标、步兵换模型再转火枪手、显式重挂。成功标记为 `attachments complete`。

脚本在读档后重新定位火枪手，验证新挂载。跨读档的旧特效身份和骨骼运动须另按[移植指南](../docs/design/porting.md#挂点和原生特效)观察，脚本不持久化 Lua 句柄。

## 生命与魔法

复制 [急救示例](../examples/first-aid) 为独立测试包，用 [vitals.lua](clients/vitals.lua) 替换 main.lua，保留模块声明和 lua/aid.lua。可同时安装 [选择检查器](../examples/vitals)。用上述普通单机地图和空闲存档槽，默认会写入并原地读取 `Save\SHW3Vitals.w3z`，重复运行时换新槽位。

检查生命和魔法三种上限策略、零魔法扩容、无敌、死亡后计时、到期前后复活、速率稳定、两次急救叠加。保存时按百分之一点记录当前值，加载事件中核对回滚，之后分两次检查到期。日志应依次出现 `vitals begin`、`vitals immediate rate`、`vitals restored` 和 `vitals complete`。聊天命令可另在单机局手动验证。

## 英雄培养

复制 [英雄示例](../examples/heroes)，用 [heroes.lua](clients/heroes.lua) 替换 main.lua，保留模块和清单。在上述普通单机地图使用空闲的 `Save\SHW3Heroes.w3z` 槽。脚本依赖这些地图的默认英雄平衡常数和等级表。

覆盖步兵、三种主属性、生命魔法策略、升级事件、已学技能降级、技能点、装备加成与本体修改。带圆环保存五级英雄，摘装备并转生，再原地读档。加载事件内核对属性和派生值，随后摘装备、转生并觉醒。日志依次出现 `heroes prepared`、`heroes restored`、`heroes complete`。

## Inventory 与装备来源

复制 [背包示例](../examples/inventory)，用 [inventory.lua](clients/inventory.lua) 替换 main.lua，把 [inventory-data.lua](clients/inventory-data.lua) 复制为 data.lua，保留 lua/inspect.lua 和模块清单。使用空闲的 Ieq1 和 `Save\SHW3Inventory.w3z`，在上述普通单机地图启动。脚本会保存并原地读档。确认地面出现三条未挂载的 AIt6，选中圣骑士和读档后各打印一次 Inventory 1/6，最后出现 `inv complete`。另可直接安装未替换的示例并输入 `-gear` 检查地面物品和单位。

## 可升级信使

复制 [courier](../examples/courier) 整个目录，用 [courier.lua](clients/courier.lua) 替换 main.lua。使用新单机地图和未占用的 `Save\SHW3Courier.w3z`。六端对照地图为前三版 Booty Bay、后三版 Plunder Isle。脚本复用示例的命令处理，核对已有种族背包、单个信使加格、旧实例失效、运输时无加成、升降级和卸载。动态背包第二级从四格私有扩到五格，装五件攻击之爪。公开更新到六格并关闭使用，私有容量仍为五，未覆盖的权限跟随公开值。保存后降级，加成从 30 变为 12。原地读档早期检查五件、加成 30 和权限。清除私有覆盖后扩到六格，第五件身份不变，第六件新装备不产生加成。再验证降级时保留格的授予身份，最后卸载清零。日志须依次出现 `courier transport ok`、`courier published`、`courier restored` 和 `courier complete`。测试后移走该存档。

## 装备词缀和强化

复制 [affixes](../examples/affixes) 包，用 [affixes.lua](clients/affixes.lua) 替换 main.lua，复制 [inventory-data.lua](clients/inventory-data.lua) 为 data.lua。每个客户端使用独立空闲的 `Save\SHW3Affixes.w3z` 文件名。先启动单机地图，完成后退出进程，再以同一配置启动一次以验证冷读档。用后移走测试存档。

- 首局须依次出现 `affix transfer`、`affix rolled`、`affix restored`、`affix complete`。冷读档须直接恢复，不能重新掷点。两局均不能有工厂查询未命中或保留定义失败的诊断。
- 首次穿戴三条 AIt6 的贡献为 19 + 31 + 43，强化第二条后转交得到 96。另一对同型号物品先用相同词缀，再单独改变一件装备的未来授予值和当前技能值。读档分别验证两份覆盖、当前加成、地面三槽、重新装备和重置。
- 最后检查头环 +7 力量、治疗药水实际恢复 617 且物品被消耗、友军护甲因光环增加 9。

### 授予身份与物品声明

沿用上述包和 data.lua，将入口改为 [grants.lua](clients/grants.lua)，使用空闲的 `Save\SHW3Grants.w3z`。新局原地读档、重启进程冷读档都应出现 `grants complete`。

- 在创建旧物品后、首次穿戴前，将 Ieq1 从三条 AIt6 改成一条 AIt9。旧装备仍提供 19 + 6 + 6，新装备提供 9。存读档后改回三条，重穿两件装备的加成均保持不变。
- 有 BlzItemRemoveAbility 的客户端另测末项填洞。旧 Lua 表键、字段视图、技能反查和 +51 词缀都跟随末项。删除另一项后立即添加同类型，不查询中间状态，旧视图必须失效。重穿、读档后总贡献均为 51 + 6。

### 动态宝石

沿用 affixes 包，用 [sockets.lua](clients/sockets.lua) 替换 main.lua。使用空闲的 `Save\SHW3Sockets.w3z`，先原地读档，再重启游戏冷读档。首局检查 `gem permissions`、`gem forge`，两局均须出现 `gem restore`、`gem complete`。断言覆盖禁用背包显式授予、重复 ID 单独强化、末项补位、主动技能冷却、地面和穿戴两种恢复、换人及十二轮增删。

## JASS 脚本目录

在本地单机 JASS 测试地图中合并 [fixture.j](clients/jass-vm/fixture.j) 的全局声明和三个函数，并按文件头的四行说明在 main 中初始化数组。安装 [jass-vm](clients/jass-vm) 测试包，开新局检查日志。无需键盘或鼠标操作。

- `JASS globals pass` 后是全局变量数。脚本校验缺失名称、负数、数组越界和四种标量，借助地图自身的 VMResearchObserve 更新变量及扩容数组，再用原视图读回。
- `JASS functions pass` 后是函数和参数总数。脚本遍历目录，逐项比较按名查询，检查无参函数、带参函数、返回类型以及 unit 和 player 的类型归并。修改参数快照后再查，结果应保持不变。
- 计数包括游戏自带的脚本库，不同客户端和地图的结果可以不同。测试不需要写入物编或存档。

独立负例包 [jass-vm-invalid](clients/jass-vm-invalid) 每次只测试一种错误。修改 main.lua 中的 case，在同一张地图上重新开局。write、element、signature 尝试写只读视图，应产生 Lua 索引错误。index 用小数作数组下标，应提示需要整数。teardown 要正常退出对局，在 on_end 读取先前保存的视图时应提示 Session 已失效。各项应记录 `JASS invalid` 和对应错误，不应到达 `unexpected success`。

## 科技发布与读档

复制 [dragonblood](../examples/dragonblood)，用 [upgrade-save.lua](clients/upgrade-save.lua) 替换副本中的 main.lua。仅启用此包，使用普通单机对战地图和未使用的存档名。重复启动会直接加载该存档。六端每次新跑使用独立名字。

确认日志先后出现 `dragon runes 4`、`dragon new 11 11`、`dragon update 11 14 Elder Dragon`、`dragon early` 和 `dragon complete`。检查已有单位与新单位的武器骰数，确认修改效果后先前研究的玩家和新研究玩家保留不同收益。早期读档回调检查名字、作用列表、玩家等级，之后第三位玩家首次研究应获得存档时的加成。冷读以 `dragon cold` 开始，随后执行相同的恢复断言。

### 玩家科技视图

使用上面的龙血科技存档夹具。核对同玩家表键、跨玩家隔离、0 上限拒绝、运行时首次发布前后可见性以及恢复早期的定义反查。前三端日志应有 `dragon downgrade false`，1.29.2 和两种 1.31.1 应为 true。均须经过 early 并到达 complete。

## 包内 JASS 源文件

在上一节的单机测试地图上安装 [jass-library](clients/jass-library) 和 [jass-source](clients/jass-source) 两个包。库 ID 排在驱动包之后，但 requires 要求库先执行。库没有 main.lua，由 compile.lua 按返回顺序提供状态和动作文件，读取原地图变量并调用原地图函数。驱动包的 JASS 初始化读取库的启动计数，其 Lua on_create 再检查该结果。

- 在地图最后一个函数开头加局部声明 `local integer FixtureStart = 0`。库仍应成功，驱动应能查询到库的函数和全局变量。再去掉局部变量，在地图声明同名的空函数 FixtureStart。库应在提交源码前跳过，驱动因依赖缺失跳过。独立包应能读到地图函数，但看不到 FixtureStarts 和 FixtureTick。
- 恢复正常地图和两个测试包。新局进入 Session 后只应出现一次 `JASS init pass`，然后出现 `JASS timer pass`。
- 另测读档时保持地图、包和版本不变。等计时器运行后存档，再原地读档。预期出现 `JASS restore pass` 和新的 `JASS timer pass`。库的启动计数仍为 1，计时器在恢复的事件计数基础上继续增加。读档未必重新调用编译器。
- 单独测试存读档也可使用常规地图。移除库 compile.lua 里对 VMResearchSum 的前置要求，将库的 FixtureInitial 改为常量 19088743，计时动作改用加法。驱动的 start.j 开头声明整数全局 FixtureResult，入口将其赋值为 FixtureStarts + 71，并在 Lua 校验 FixtureResult 代替 udg_VMResult。这样不依赖自建地图中的额外符号。

### 自定义战役的 JASS 恢复对照

[jass-chapter](clients/jass-chapter) 自带初始化计数器，无需修改地图。用同一客户端和同一章节对照。

1. 未安装测试包时新开章节，另存为 A。安装测试包，重启客户端后从战役菜单重新开章，检查 `JASS compiled jass-chapter` 和 `chapter JASS create`。若有可独立运行的章节地图，也从地图直接启动对照。
2. 正常切到下一章。新 VM 应再次出现 create，计数为 1。另存为 B，原地读档，再重启读 B。两次都应出现 `chapter JASS restore`，计数仍为 1。
3. 保持安装，读 A。若原生直接恢复旧代码表，应出现 `JASS restoring saved code table` 和 `JASS unavailable jass-chapter`，该局不应出现测试包的 create 或 restore。再读 B，确认能恢复。
