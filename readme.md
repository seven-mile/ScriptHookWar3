# ScriptHookWar3

在单机 Warcraft III 的普通 JASS 地图上运行本地 Lua Mod。包可以在载图时和对局中修改单位、技能和[自带技能的物品](examples/equipment)，进入游戏后用[实例外观](examples/appearance)、[生命与魔法](docs/modding/vitals.md)、[英雄培养](docs/modding/heroes.md)、[战斗组件](examples/combat)、[能力枚举与缴械](examples/abilities)和 JASS native 操作世界，并在读档时恢复具名动作和整数状态。无需改写原地图。

[写第一个 Mod](docs/modding/README.md) · [双包即时界面](docs/modding/ui.md) · [客户端能力](docs/modding/clients.md) · [框架设计](docs/design/README.md) · [验证方法](tests/README.md) · [离线 ABI 工具](tools/README.md)

## 许可

ScriptHookWar3 的原创代码采用 [MIT 许可证](LICENSE)。第三方代码保留各自的许可。分发 `ScriptHookWar3.asi` 时，请一并保留 `LICENSE`、[第三方声明](THIRD_PARTY_NOTICES.txt) 和 CI 压缩包中的 `licenses/` 目录。自行构建时，可从对应 triplet 的 `share/<包名>/copyright` 收集依赖许可。

## 构建

使用 Windows、Visual Studio 2022 或更新版本、MSVC C++ 工具、Windows SDK，以及已启用 MSBuild 集成的 vcpkg。项目默认 v143，其他工具集可传入对应的 PlatformToolset。依赖由 [vcpkg.json](vcpkg.json) 声明，两个目标均使用静态 triplet。Lua 绑定通过 [统一头文件](src/lua/api.h) 使用 vcpkg 的 `lua[cpp]` 和 `lua-c++.lib`，让脚本报错时 C++ 局部对象正常析构。

Win32 通过仓库的 [vcpkg 端口](ports/wine-d3d8/portfile.cmake) 取得 Wine 10.0 的三份未修改 D3D8 声明头和 [LGPL 2.1 授权文本](https://github.com/wine-mirror/wine/blob/b073859675060c9211fcbccfd90e4e87520dc2c2/COPYING.LIB)。安装后在 triplet 的 `share/wine-d3d8/copyright` 可查看许可。运行时使用游戏的 Direct3D 设备，无需安装 Wine。

在 Developer PowerShell 中运行

```powershell
msbuild ScriptHookWar3.sln /p:Configuration=Release /p:Platform=x86
msbuild ScriptHookWar3.sln /p:Configuration=Release /p:Platform=x64
```

| 产物 | 已验证客户端 |
|---|---|
| `Release/ScriptHookWar3.asi` | 1.20e、1.24e、1.27a、1.29.2、1.31.1 x86 |
| `x64/Release/ScriptHookWar3.asi` | 1.31.1 x64、3.0.1.24371 x64（仅 Session 子集） |

3.0.1.24371 x64 的启动环境由 [Host Adapter](src/host/host_adapter.cpp) 按
[版本表](src/host/builds.inc)匹配；启动工作队列采用该构建的完成策略，不启用可选后台任务。
主映像中按需物化的可执行页也由这层处理；普通读取、代码校验和现有 Hook 安装入口会在读取前取得真实明文，
插件无需逐页指定入口或自行解密。
同一个 Engine Adapter 支持该版本的 [Session、JASS native 与回调](docs/modding/clients.md#reforged)。

## 安装与确认

1. 使用独立的单机副本，备份存档。把对应位宽的一份 ASI 放进启动宿主的插件目录。早期版本要求 Game.dll 已经映射，1.29 在游戏主程序旁加载。插件识别引擎时不依赖 EXE 文件名，游戏和启动宿主可能另有命名要求。1.31 通过 [Ultimate ASI Loader](https://github.com/ThirteenAG/Ultimate-ASI-Loader) 的 `version.dll` 提前加载同一份 ASI；该 ASI 已带 `UAL_EARLY` 标记，不需要额外的 bootstrap ASI。项目不分发加载器或游戏文件。
2. 在 ASI 旁创建 `mods`，将 [counter](examples/counter) 整个目录复制进去。检查 `mods/counter/mod.toml` 和 `mods/counter/main.lua` 都存在。首次安装包后重启客户端。
3. 启动前可把环境变量 `SHW3_SESSION_LOG` 设为新日志文件的绝对路径，父目录需存在。进入普通单机地图，观察 counter 的输出。调试输出也可用 Windows 调试查看器读取。
4. 试试[平衡包](examples/balance)、[黄金英雄](examples/golden)或[三个协作包](examples/packages)。一次只安装一套示例，避免重复 ID。修改脚本后重新载图验证。

只运行可信来源的包。Lua VM 隔离不构成安全沙箱，错误的 native 调用可能使游戏退出。使用新测试档，读档时保留同一客户端、插件和包集合。包版本和状态 schema 不能自动迁移存档。

[融合示例](examples/fusion)演示运行时注册新兵种。[动态物编存读档](docs/modding/objects.md#存读档实验性)处于实验阶段，请保留备份。[Studio](docs/modding/ui.md#用-studio-比较实例和公开类型) 是可单独安装的 Lua Mod，可以在游戏中编辑选中实例及公开定义，按 Shift + ~ 打开 [Lua 控制台](docs/modding/ui.md#studio-控制台)。旧 C++ 菜单、散装 Lua 入口和完整热重载均不随本版提供。
