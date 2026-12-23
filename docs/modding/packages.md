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

## 修改与诊断

宿主启动时决定是否安装物编加载入口。首次添加包后重启游戏。已经启用包的客户端会在下一次地图初始化时重新读取清单、模块和数据。开发时优先开新局，避免旧存档引用已删除的动作或类型。

包必须有 mod.toml。散放在 mods 根目录的 Lua 文件不会执行。语法错误可能使整个包计划被拒绝；Session factory 执行失败会跳过该包及依赖它的后续 Session，已经应用的物编不会撤销。请同时查看 [Session 的生命周期](session.md)。
