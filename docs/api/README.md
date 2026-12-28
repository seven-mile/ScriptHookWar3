# API 参考

[Mod 作者指南](../modding/README.md)

这里只放可以从源码机械生成并校验的参考资料，不放教程、编程模型或约束说明——那些留在 [modding 指南](../modding/README.md)里，并从这里反向链接回去。

## 现有内容

- [运行时全局、ctx 和实例成员](lua-runtime.md) 从 `src/lua/lua_mods.cpp` 的注册语句、句柄成员表和 [组件查询](../../src/lua/components.h) 中提取。
- [物编 API](lua-runtime.md#物编-api) 从 `src/lua/object_data.cpp` 和 `src/lua/object_model.inc` 的内嵌 Lua 提取固定集合、方法和字段别名。游戏提供的动态字段请使用 [schema 查询](../modding/objects.md)。

## LuaLS 补全

将 [luals](luals) 目录加入 Mod 工作区的 `.luarc.json`，路径按本机位置调整。

```json
{
  "workspace.library": ["../ScriptHookWar3/docs/api/luals"]
}
```

[shw3.lua](luals/shw3.lua) 只给编辑器读取。不要把它打进 Mod 或在游戏中执行。给 Session 工厂参数加上类型后就能从 `ctx` 找到物编和计时器入口。

```lua
---@param ctx shw3.ctx
return function(ctx)
    ctx.session.every(1, function()
        local unit = selection.units()[1]
        if not unit or not unit:is_valid() then return end
        local inventory = unit.inventory
        local item = inventory and inventory[1]
        if item then game.log(item.type_id) end
    end)
    return {schema = 1}
end
```

补全包含 Data Stage 和 Session 两个环境。全局 `data`、`objects` 只在 Data Stage 使用。Session 通过 `ctx.objects.read/edit` 回调参数访问 `shw3.data`。返回类型不保证当前阶段允许调用，也不保证字段可写。

固定别名可补全到 `data.units.hfoo.life.max` 中的 `life.max`。实际 rawcode、具体技能的 Data 列和地图新增字段取决于当前数据源，通用标注不会枚举它们。用 `pairs(data.units)` 查询实际 ID，用 [schema 查询](../modding/objects.md) 读取字段描述。需要更精确的提示时，可在工作区的独立标注文件中加入经过验证的类型，例如为当前地图的圣光等级视图补充字段。

```lua
---@class MyHolyLightLevel: shw3.AbilityLevel
---@field Hhb1 number?
```

在使用处用 `---@type MyHolyLightLevel` 标注保存圣光等级视图的局部变量。不要把该字段加入所有技能共享的 `shw3.AbilityLevel`。

### 给当前地图补全 rawcode

例如已核对当前地图有步兵和圣骑士，可以在编辑器库中单独放入以下文件。保留集合继承，以便继续用变量或实例索引。只声明确定存在的 ID。

```lua
---@meta
---@class MapUnits: shw3.units
---@field hfoo shw3.UnitDefinition # 步兵
---@field Hpal shw3.UnitDefinition # 圣骑士

---@class MapData: shw3.data
---@field units MapUnits
```

在 data.lua 中局部标注，或对 Session 物编回调中的参数做同样处理。在 `content.units.` 后可以看到这两个候选。换地图时应切换对应的标注库，`@cast` 本身不会检查游戏数据。

```lua
local content = data
---@cast content MapData
local footman = content.units.hfoo
```

## 修改方法

1. 在 [lua-runtime.json](lua-runtime.json) 维护签名和说明。参数用 `name: type`，可选参数用 `name?: type`，多参数用逗号加空格分隔。回调和策略名放在 `types.aliases`，继承关系和补充字段分别放在 `types.bases` 与 `types.fields`。
2. 运行 `python tools/gen-api-reference.py` 重新生成参考页和 LuaLS 标注。
3. 提交前运行 `python tools/gen-api-reference.py --check`，检查固定名称和生成结果是否同步。
