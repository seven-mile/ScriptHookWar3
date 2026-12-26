# 客户端能力矩阵

范围为普通单机 JASS 地图、有匹配的插件宿主、使用同一套包进行新局和原地读档。以下六个目标共用一个 Lua 编程模型。

| 客户端 | ASI | 已测地图 | 资源入口 | 攻击与防御 |
|---|---|---|---|---|
| 1.20e | x86 | Booty Bay | Storm.dll | 组件 |
| 1.24e | x86 | Booty Bay | Storm.dll | 组件 |
| 1.27a | x86 | Booty Bay | Storm.dll | 组件 |
| 1.29.2 | x86 | Plunder Isle LV | EXE 内归档读取 | 组件 |
| 1.31.1 | x86 | Plunder Isle LV | CASC 文件读取 | 组件 |
| 1.31.1 | x64 | Plunder Isle LV | CASC 文件读取 | 组件 |

## 六版共同提供

- 清单、包依赖、私有模块、声明资源和三轮 Data Stage。
- 读写基础与地图自定义的物编类型，载图时或通过 [Session 物编事务](objects.md#在对局中读写) 派生新类型。地图规则和基础数值可以不同。
- 在 Data Stage 或对局中编辑[物品和商店](objects.md#自定义装备)，可独立派生装备技能。
- 每包独立 Lua Session、具名动作、早期读档事件、整数状态回滚、模拟时间计时器。
- `jass.signature`、`jass.call`、`jass.code`。可用 native 取决于客户端。
- [技能状态](native.md#技能等级耗魔与冷却)支持普通技能升降级、法术耗魔与时长读取、当前冷却启动与结束。六端可用物编定义定制参数。
- [本地选择](selection.md) 的地面物品、单位焦点、选集和 Tab 子组快照。
- 通过 `unit.type_id` 读取当前类型，用 `unit:change_type()` 原地转换到已发布的类型，限英雄之间或非英雄之间。
- [实例战斗组件](native.md#修改实例的战斗属性)支持两把武器的面板、冷却与射程，原生伤害、骰数、攻速及护甲增量，护甲类型与无敌标志。

[动态物编存读档](objects.md#存读档实验性)为实验能力。请保留独立备份。

## 未纳入本版

Inspector、完整 Lua 热替换和原生 Lua 地图支持均不在正式接口内。Ctrl+F7、Ctrl+F8 和 objects.reload 不再有作用。修改磁盘上的包后重新载图。需要在当前局调整单个单位时，参考[实例接口](native.md)。

通过同一套样例不意味着存档可跨版本迁移。1.31 两种位宽都需要已有宿主。参见[安装说明](../../readme.md)和[回归步骤](../../tests/README.md)。
