# API 参考

[Mod 作者指南](../modding/README.md)

这里只放可以从源码机械生成并校验的参考资料，不放教程、编程模型或约束说明——那些留在 [modding 指南](../modding/README.md)里，并从这里反向链接回去。

## 现有内容

- [运行时全局、ctx 和实例成员](lua-runtime.md) 从 `src/lua/lua_mods.cpp` 的注册语句、句柄成员表和 [组件查询](../../src/lua/components.h) 中提取。
- [物编 API](lua-runtime.md#物编-api) 从 `src/lua/object_data.cpp` 和 `src/lua/object_model.inc` 的内嵌 Lua 提取固定集合、方法和字段别名。游戏提供的动态字段请使用 [schema 查询](../modding/objects.md)。

## 修改方法

1. 在 [lua-runtime.json](lua-runtime.json) 维护签名和说明。
2. 运行 `python tools/gen-api-reference.py` 重新生成参考页。
3. 提交前运行 `python tools/gen-api-reference.py --check`，检查固定名称和生成结果是否同步。
