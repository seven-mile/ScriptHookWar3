# 客户端能力矩阵

范围为普通单机 JASS 地图、有匹配的插件宿主、使用同一套包进行新局和原地读档。以下六个目标共用一个 Lua 编程模型。

| 客户端 | ASI | 已测地图 | 资源入口 | 武器后端 |
|---|---|---|---|---|
| 1.20e | x86 | Booty Bay | Storm.dll | 组件 |
| 1.24e | x86 | Booty Bay | Storm.dll | 组件 |
| 1.27a | x86 | Booty Bay | Storm.dll | 组件 |
| 1.29.2 | x86 | Plunder Isle LV | EXE 内归档读取 | Blz |
| 1.31.1 | x86 | Plunder Isle LV | CASC 文件读取 | Blz |
| 1.31.1 | x64 | Plunder Isle LV | CASC 文件读取 | Blz |

## 六版共同提供

- 清单、包依赖、私有模块、声明资源和三轮 Data Stage。
- 读写地图自定义及基础单位、技能，载图时派生新类型。地图规则和基础数值可以不同。
- 每包独立 Lua Session、具名动作、早期读档事件、整数状态回滚、模拟时间计时器。
- `jass.signature`、`jass.call`、`jass.code`。可用 native 取决于客户端。
- [单选与单位属性](native.md)。生命、移动速度、主副武器的基础伤害与攻击间隔读写。最大生命、默认移速与伤害骰子只读。
- 仅前三版的 `war3.weapon1` 快照额外提供 bonus_damage 和 attack_speed_multiplier，使用前检查是否为 nil。

## 未纳入本版

运行中的物编重载、类型内存覆盖、Inspector、完整 Lua 热替换和原生 Lua 地图支持均不在正式接口内。Ctrl+F7、Ctrl+F8 和 objects.reload 不再有作用。修改单位模板后重新载图。需要在当前局调整单个单位时，参考[实例接口](native.md)。

通过同一套样例不意味着存档可跨版本迁移。1.31 两种位宽都需要已有宿主。参见[安装说明](../../readme.md)和[回归步骤](../../tests/README.md)。
