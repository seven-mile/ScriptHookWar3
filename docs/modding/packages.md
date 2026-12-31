# 组合独立开发的包

[教程首页](README.md) · [完整示例](../../examples/packages)

## 清单与身份

下面是一份清单示意。每个声明的文件和必选包都必须存在。

```toml
id = "armory"
version = "1.1.0"
after = ["portraits"]
before = ["hardcore"]

[requires]
frontier = ">=1.0.0"

[optional]
weather = "*"

[modules]
rules = "rules.lua"

[assets]
crest = "icons/crest.tga"
```

- 包 ID 和资源、模块别名使用 1–48 个小写英文字母、数字、下划线或短横线。安装目录可以改名。不要随意更改已经进入存档的包 ID。
- 版本使用三段数字。依赖支持精确版本、`>=1.2.3` 和 `*`。同一 ID 只能装一份。框架不替作者下载或选择版本。
- requires 表示必需。optional 缺失时允许继续，已安装时必须满足版本。两者都让提供方先运行，也允许访问提供方声明的资源。
- before 和 after 是顺序提示。目标未安装时忽略。它们不提供资源访问权。没有依赖关系的就绪包按 ID 升序运行。循环、重复 ID 和未知清单键会拒绝整份计划。
- 清单大小上限 64 KiB，单份脚本或模块上限 256 KiB。每包最多 128 个模块。模块文件名使用 ASCII，放在包的 lua 目录内。不要使用符号链接。

## 让数据阶段配合

[frontier](../../examples/packages/frontier) 在 data.lua 从步兵派生 600 HP 的守卫，设置基础攻击 20，并追加到兵营列表。[armory](../../examples/packages/armory) 声明依赖 frontier，在 updates.lua 加 100 HP 和 5 点攻击，再克隆一个额外增加 100 HP 的老兵。[balance](../../examples/packages/balance) 在 final.lua 遍历单位，把符合条件的 600–800 HP 人族非建筑单位生命值翻倍。它不需要知道两个新单位的 ID。

| 执行完的阶段 | 守卫 HP | 老兵 HP |
| --- | ---: | ---: |
| data.lua | 600 | 尚未定义 |
| updates.lua | 700 | 800 |
| final.lua | 1400 | 1600 |

每一轮先执行全部包的同名入口，再进入下一轮。依赖方的 data.lua 看不到提供方未来的 updates.lua。对同一字段，后一次写入生效。需要保留前人的调整时，先读现值再修改。希望支持可选包时使用 `if mods.weather then ... end`。mods 的值是版本字符串。mod.id、mod.version 和 mod.stage 表示当前执行身份。

每次执行一个数据入口都会创建独立的 Lua 环境。不要用全局变量把数据从一个阶段传入另一个阶段。阶段之间可查询物编，常量可放进模块。入口有四百万条 Lua 指令预算。数据阶段没有玩家、JASS、文件 IO 或随机数生成器。

## 私有模块和资源

在上面的清单中，`require("rules")` 会执行 lua/rules.lua。在同一个 VM 中重复调用使用缓存。模块可返回表或函数，未返回值时得到 true。模块循环会报错。另一个包不能用 require 进入你的目录。数据阶段和 Session 各自加载模块，模块变量不会随存档保存。

```lua
local guard = data.units.hZ71
guard.uico = assets.path("crest")
local providerIcon = assets.path("crest", "frontier")
```

资源声明相对于本包 assets 目录，支持子目录。文件名使用 ASCII 字母、数字、点、短横线、下划线，子目录用正斜杠分隔。文件必须存在且非空，不能用绝对路径或向上跳转。每份资源最多 16 MiB，总量最多 64 MiB，最多挂载 4096 项。资源路径形如 `SHW3\armory\crest.tga`，取决于包 ID、别名和扩展名。模型内部的贴图路径需要作者自己匹配。

## 把 JASS 源文件编进单机地图

在自己的离线 JASS 地图中使用。清单只声明普通资产。将两个文件放入包内的 `assets/`，按下例命名。

```toml
id = "clock"
version = "1.0.0"

[assets]
state = "state.j"
actions = "init.j"
```

在包根目录写 `compile.lua`。它在游戏编译地图脚本时执行，能使用 `require`、`mod` 和 `mods`。此时物编和游戏世界可能还没加载，不能访问 `data`、`ctx` 或 `jass.vm`。

```lua
if compiler.lookup("ClockTick") or compiler.lookup("ClockSeconds") then return nil end

return {
    sources = {assets.read("state"), assets.read("actions")},
    init = "ClockStart",
}
```

`assets.read(alias[, owner])` 读取本包或声明过依赖的包的资产字节。返回的 sources 也可以包含 Lua 生成的 JASS 文本。文件按返回顺序加入同一次原生编译。每次编译都在独立 Lua VM 中求值，可能发生多轮，使用相同输入时应返回相同结果。没有运行期 Lua 逻辑的包可省略 main.lua。

`state.j` 先声明包使用的变量。

```jass
globals
    integer ClockSeconds = 0
endglobals
```

`init.j` 再定义触发动作和初始化入口。

```jass
function ClockTick takes nothing returns nothing
    set ClockSeconds = ClockSeconds + 1
endfunction

function ClockStart takes nothing returns nothing
    local trigger t = CreateTrigger()
    call TriggerRegisterTimerEvent(t, 1.0, true)
    call TriggerAddAction(t, function ClockTick)
    set t = null
endfunction
```

地图程序会先编译 common.j、Blizzard.j 和地图脚本，再按包顺序、每包 sources 的顺序编译这些文件。源文件共享同一套符号，后面的文件可以使用前面的声明。给包的全局变量和函数加独有前缀，避免与地图、游戏库或其它包重名。保留地图自己的 main 和 config。Lua 可以用 `jass.vm.globals.ClockSeconds.value` 读回当前值。

- `compiler.lookup(name)` 区分大小写，返回本轮原生全局声明的快照 `{name, kind}` 或 nil。kind 为 function、native、type、global 或 constant。数组也属于 global。查询能看到游戏库、地图和前面已编入的包。函数内部的同名局部变量和单纯引用不算声明。这里不检查签名。
- 返回 nil 会跳过本包的 JASS 和配套 Session。依赖该包的脚本也会跳过，独立包继续。物编与资产仍按原规则加载。before 和 after 只提示顺序。若要依赖其他包的声明，请写 requires。
- sources 是连续数组，包含 1 至 128 段 UTF-8 文本，每段最多 256 KiB，可带 BOM。所有包本轮合编文本合计最多 64 MiB。日志中的 `SHW3\clock\2.j` 对应第二段。旧版试验清单的 `[jass]` 请迁移到 `[assets]` 和 compile.lua。
- 框架自动检查 init 名称是否已占用，拒绝 main 和 config。其它潜在冲突由包自己查询。不会自动解析源码、检查同包重名或试编。交给原生编译器的声明无法撤回，即使稍后发现入口缺失或签名错误、跳过该包的 Session。
- init 可省略。指定时填写本包声明的无参数、无返回值的函数名。新局的 Session 首次创建包时，先调用这个入口，再运行同包 Lua 的 on_create。Lua 工厂在此之前构建，不能依赖入口的副作用。不要在入口等待或挂起。
- 读档时用现有包状态标记识别已初始化的包，恢复游戏保存的 JASS 状态和触发器，不重复调用 init。请使用同一份地图、包和加载顺序读档。没有运行中替换脚本或旧档迁移机制。
- 原生编译发生在 Lua Session 之前，可能执行多轮。先在地图工具中检查语法并备份存档。符号冲突和语法错误可能导致整张地图加载失败，原生编译器也可能因损坏输入崩溃。Lua 包失败不会撤销已经编译的 JASS。仅使用可信脚本，不适用于原生 Lua 地图或联机对局。

## 修改与诊断

宿主启动时决定是否安装物编加载入口。首次添加包后重启游戏。已经启用包的客户端会在下一次地图初始化时重新读取清单、模块和数据。开发时优先开新局，避免旧存档引用已删除的动作或类型。

包必须有 mod.toml。散放在 mods 根目录的 Lua 文件不会执行。语法错误可能使整个包计划被拒绝；Session factory 执行失败会跳过该包及依赖它的后续 Session，已经应用的物编不会撤销。请同时查看 [Session 的生命周期](session.md)。

### 为什么读档后新装的 JASS 包没有生效？

从战役菜单新开章节或正常切到下一章时，游戏会编译新地图的脚本。读档时，游戏可以直接恢复保存时的 VM，跳过源码编译。即使资产已加载、独立的 Lua 包仍能运行，旧档也不会凭空获得新装的 JASS 函数。需要在安装包后新开章节并另存，原档可以保留。

设置环境变量 `SHW3_SESSION_LOG` 指向可写的日志文件，按每局分别检查。

- `JASS compiled <id>` 表示当前 VM 有本轮合编的标记。初始化函数在新建 Session 时才会执行。
- `JASS restoring saved code table` 表示游戏正在恢复代码表。`JASS restored <id>` 表示框架凭存档中的包标记接纳该包，不重新执行初始化函数。
- `JASS unavailable <id>` 表示两种凭据都没有。若此前有 `JASS skipped`，检查对应编译轮次里包主动跳过、依赖缺失或入口错误的原因。若从旧档恢复，先确认保存时是否已经装有该包。

这些日志用于判断脚本来源。验证初始化结果时，还要检查包自身的状态或事件。
