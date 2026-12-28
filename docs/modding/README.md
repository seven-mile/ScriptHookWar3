# 用 Lua 写第一个 ScriptHookWar3 Mod

[本地即时界面](ui.md) · [生产队列](production.md) · [六客户端功能对照](clients.md) · [Lua 运行时 API 参考](../api/lua-runtime.md) · [物编 API](../api/lua-runtime.md#物编-api)

使用[矩阵](clients.md)中列出的任一客户端和普通单机 JASS 地图。只运行可信包，准备独立的测试存档。构建及 ASI 安装见[项目首页](../../readme.md)。

## 十分钟做一个骑士强化包

在插件旁创建以下目录。包目录的名字可自行选择。把代码保存为无 BOM 的 UTF-8 文本。

```text
ScriptHookWar3.asi
mods/
  my-knights/
    mod.toml
    data.lua
```

在 mod.toml 里给包取一个稳定的 ID。

```toml
id = "knights"
version = "1.0.0"
```

把以下内容放进 data.lua。

```lua
local knight = data.units.hkni
local hp = knight.life.max
knight.life.max = hp * 2
knight.life.max = knight.life.max + 1
assert(knight.hp == 2 * hp + 1)
```

启动游戏，在普通人族单机地图上训练骑士。如果当前基础生命为 835，新上限应为 1671。将乘数改为 3，再开一局，应得到 2506。改动从本次地图的输入重新计算，不会在上一次结果上继续乘三。

如果骑士数值没有变化，先检查包目录是否多套了一层，在日志中查找 `installed`、`package knights 1.0.0` 和 `parsed units`。遇到 `rejected` 时先处理第一条错误。地图脚本也可能在创建后改写生命。

## 什么时候需要另一份文件

| 你的需求 | 建议入口 |
| --- | --- |
| 新单位、技能、物品、初始属性 | data.lua |
| 修改别的包创建的内容 | updates.lua |
| 对最终候选集合做统一调整 | final.lua |
| 响应游戏事件、使用玩家、管理存档状态 | main.lua |
| 复用代码和常量 | 在清单声明 lua 目录下的模块 |
| 引用图标、模型、其他资源 | 在清单声明 assets 目录下的文件 |

每个入口都可省略。纯数据包完全可以没有 main.lua。

## 第二个练习

把 [examples/packages](../../examples/packages) 下的三个子目录分别放到 mods 里，保持每份 mod.toml 位于 mods 的下一级。重新启动游戏。人族兵营训练列表会增加两个类型。默认守卫为 1400 HP，老兵为 1600 HP。请在标准单机地图使用，示例假定 hZ71 和 hZ72 空闲。地图已有科技限制、命令卡位置、碰撞等规则仍然有效。

想检查装备来源、制作随机词缀或强化单件装备，试试[背包和词缀](inventory.md)。想做英雄觉醒或转生，试试[英雄培养](heroes.md)。想查看选中单位的生命、魔法或编写急救效果，试试[生命与魔法](vitals.md)。想查看和移动选中的单位或地面物品，试试[选择示例](../../examples/selection)。想在对局中创建新兵种，试试[融合示例](../../examples/fusion)。

接下来按顺序阅读 [包与依赖](packages.md)、[物编对象](objects.md)、[Session 与存档](session.md)。再看 [本地选择与 Tab 焦点](selection.md) 和 [JASS 与实例 API](native.md)。固定接口的签名和说明见 [API 参考](../api/README.md)。底层实现的约束另见[设计手册](../design/README.md)。
